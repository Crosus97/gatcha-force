/* Gatcha Force (patches/DolRecomp/GXRuntime/0003): paired single con SSE2, las dos mitades a la vez y siempre
 * en línea. Lo incluye cpu.h al final; las versiones de siempre (gxrt_ps_*, gxrt_psq_*_c) quedan para los
 * casos raros, fuera de línea.
 *
 * Por qué: gcc no metía en línea las funciones "static inline" del parche 0002 (una llamada por operación), y
 * el vídeo del opening no cabía en la Steam Deck (docs/RUNTIME-NATIVO.md, 17.27).
 *
 * Tiene que dar lo mismo bit a bit que las funciones originales, también en FPSCR: tools/fpcheck lo comprueba. */
#ifndef GATCHA_PS_SSE2_H
#define GATCHA_PS_SSE2_H

#include <emmintrin.h>

#if defined(_MSC_VER) && !defined(__clang__)
#define GXRT_LIKELY(x) (x)
#else
#define GXRT_LIKELY(x) __builtin_expect(!!(x), 1)
#endif

static GXRT_INLINE __m128d gxrt_ps_pair(const CPUState* cpu, u8 r) {
    return _mm_loadh_pd(_mm_load_sd(&cpu->fpr[r]), &cpu->ps1[r]);
}

static GXRT_INLINE void gxrt_ps_set(CPUState* cpu, u8 d, __m128d v) {
    _mm_storel_pd(&cpu->fpr[d], v);
    _mm_storeh_pd(&cpu->ps1[d], v);
}

/* ---- ps_add, ps_sub, ps_mul ----
 * El camino rápido solo vale si las dos mitades del resultado en f64 son cero o tienen módulo entre 2^-126 y el
 * infinito (sin incluirlo). Entonces:
 *  - ningún operando es infinito ni NaN (el resultado también lo sería): no hay avisos en FPSCR;
 *  - force_single() es la conversión normal a f32: su recorte con NI solo actúa por debajo de 2^-126;
 *  - la conversión redondea según MXCSR, igual que el (f32) del código de siempre.
 * En la multiplicación, además, C no puede ser denormal (force_25bit_c hace otra cosa). */
static GXRT_INLINE int gxrt_ps_plain(__m128d v) {
    const __m128d mag = _mm_andnot_pd(_mm_set1_pd(-0.0), v);
    const __m128d low = _mm_castsi128_pd(_mm_set1_epi64x(0x3810000000000000ll));
    const __m128d inf = _mm_castsi128_pd(_mm_set1_epi64x(0x7FF0000000000000ll));
    const __m128d in_range = _mm_and_pd(_mm_cmpge_pd(mag, low), _mm_cmplt_pd(mag, inf));
    return _mm_movemask_pd(_mm_or_pd(in_range, _mm_cmpeq_pd(mag, _mm_setzero_pd()))) == 3;
}

static GXRT_INLINE void gxrt_ps_finish(CPUState* cpu, u8 d, __m128d v) {
    const __m128 s = _mm_cvtpd_ps(v);
    gxrt_ps_set(cpu, d, _mm_cvtps_pd(s));
    gxrt_fprf_later(cpu, _mm_cvtss_f32(s)); /* nunca es NaN: gxrt_ps_plain() */
}

static GXRT_INLINE void gxrt_ps_add_sse2(CPUState* cpu, u8 d, u8 a, u8 b) {
    const __m128d v = _mm_add_pd(gxrt_ps_pair(cpu, a), gxrt_ps_pair(cpu, b));
    if (GXRT_LIKELY(gxrt_ps_plain(v)))
        gxrt_ps_finish(cpu, d, v);
    else
        gxrt_ps_add(cpu, d, a, b);
}

static GXRT_INLINE void gxrt_ps_sub_sse2(CPUState* cpu, u8 d, u8 a, u8 b) {
    const __m128d v = _mm_sub_pd(gxrt_ps_pair(cpu, a), gxrt_ps_pair(cpu, b));
    if (GXRT_LIKELY(gxrt_ps_plain(v)))
        gxrt_ps_finish(cpu, d, v);
    else
        gxrt_ps_sub(cpu, d, a, b);
}

static GXRT_INLINE void gxrt_ps_mul_sse2(CPUState* cpu, u8 d, u8 a, u8 c) {
    const __m128i ci = _mm_castpd_si128(gxrt_ps_pair(cpu, c));
    /* force_25bit_c() de un C que no es denormal */
    const __m128i rounded = _mm_add_epi64(_mm_and_si128(ci, _mm_set1_epi64x((long long)0xFFFFFFFFF8000000ull)),
                                          _mm_and_si128(ci, _mm_set1_epi64x(0x8000000ll)));
    const __m128d v = _mm_mul_pd(gxrt_ps_pair(cpu, a), _mm_castsi128_pd(rounded));
    if (GXRT_LIKELY(gxrt_ps_plain(v) && !gxrt_f64_denormal(cpu->fpr[c]) && !gxrt_f64_denormal(cpu->ps1[c])))
        gxrt_ps_finish(cpu, d, v);
    else
        gxrt_ps_mul(cpu, d, a, c);
}

/* ---- psq_l y psq_st, parejas de f32 (tipo 0) y de s16 (tipo 7), en la RAM ---- */
static GXRT_INLINE u8* gxrt_ram8(CPUState* cpu, u32 ea, u32 size) {
    const u32 offset = (ea & ~0x40000000u) - 0x80000000u;
    return GXRT_LIKELY(offset <= cpu->ram_size - size) ? cpu->ram + offset : NULL;
}

static GXRT_INLINE bool gxrt_psq_load(CPUState* cpu, u8 d, u32 ea, bool w, u8 gqr_index, bool indexed, u32 cia) {
    const u32 gqr = cpu->gqr[gqr_index & 7u];
    const u32 type = (gqr >> 16) & 7u;
    if (!w && (indexed || (cpu->hid2 & PPC_HID2_LSQE) != 0u)) {
        if (type == 0u) {
            const u8* p = gxrt_ram8(cpu, ea, 8);
            if (GXRT_LIKELY(p != NULL)) {
                u64 raw = read_be64(p);
                raw = raw << 32 | raw >> 32; /* la mitad 0, abajo */
                const __m128i x = _mm_cvtsi64_si128((long long)raw);
                const __m128i mag = _mm_and_si128(x, _mm_set1_epi32(0x7FFFFFFF));
                /* convert_to_double() es la conversión normal salvo en denormales, infinitos y NaN */
                const __m128i normal = _mm_and_si128(_mm_cmpgt_epi32(mag, _mm_set1_epi32(0x007FFFFF)),
                                                     _mm_cmplt_epi32(mag, _mm_set1_epi32(0x7F800000)));
                const __m128i ok = _mm_or_si128(normal, _mm_cmpeq_epi32(mag, _mm_setzero_si128()));
                if (GXRT_LIKELY((_mm_movemask_epi8(ok) & 0xFF) == 0xFF)) {
                    gxrt_ps_set(cpu, d, _mm_cvtps_pd(_mm_castsi128_ps(x)));
                    return true;
                }
            }
        } else if (type == 7u) {
            const u8* p = gxrt_ram8(cpu, ea, 4);
            if (GXRT_LIKELY(p != NULL)) {
                const u32 raw = read_be32(p);
                const s32 scale = sign_extend((gqr >> 24) & 0x3Fu, 6);
                const __m128i x = _mm_set_epi32(0, 0, (s32)(s16)raw, (s32)raw >> 16);
                /* exacto en f64 y representable en f32: ver gxrt_psq_lane_load() */
                gxrt_ps_set(cpu, d, _mm_mul_pd(_mm_cvtepi32_pd(x), _mm_set1_pd(f64_value((u64)(1023 - scale) << 52))));
                return true;
            }
        }
    }
    return gxrt_psq_load_c(cpu, d, ea, w, gqr_index, indexed, cia);
}

static GXRT_INLINE bool gxrt_psq_store(CPUState* cpu, u8 s, u32 ea, bool w, u8 gqr_index, bool indexed, u32 cia) {
    const u32 gqr = cpu->gqr[gqr_index & 7u];
    const u32 type = gqr & 7u;
    if (!w && !cpu->reserve_valid && (indexed || (cpu->hid2 & PPC_HID2_LSQE) != 0u)) {
        if (type == 0u) {
            u8* p = gxrt_ram8(cpu, ea, 8);
            if (GXRT_LIKELY(p != NULL)) {
                const __m128i x = _mm_castpd_si128(gxrt_ps_pair(cpu, s));
                /* convert_to_single_ftz(): los mismos bits si el exponente pasa de 896 o si es cero */
                const __m128i mag = _mm_and_si128(x, _mm_set1_epi64x(0x7FFFFFFFFFFFFFFFll));
                const __m128i big = _mm_cmpgt_epi32(mag, _mm_set1_epi32(0x380FFFFF));
                const __m128i zero = _mm_cmpeq_epi32(mag, _mm_setzero_si128());
                const int b = _mm_movemask_ps(_mm_castsi128_ps(big)), z = _mm_movemask_ps(_mm_castsi128_ps(zero));
                if (GXRT_LIKELY(((b >> 1 & 1) | ((z & 3) == 3)) && ((b >> 3 & 1) | (z >> 2 == 3)))) {
                    const __m128i r =
                        _mm_or_si128(_mm_and_si128(_mm_srli_epi64(x, 32), _mm_set1_epi64x(0xC0000000ll)),
                                     _mm_and_si128(_mm_srli_epi64(x, 29), _mm_set1_epi64x(0x3FFFFFFFll)));
                    /* mitad 0 en los 32 bits altos */
                    write_be64(p, (u64)_mm_cvtsi128_si64(_mm_shuffle_epi32(r, _MM_SHUFFLE(3, 1, 0, 2))));
                    return true;
                }
            }
        } else if (type == 7u) {
            u8* p = gxrt_ram8(cpu, ea, 4);
            if (GXRT_LIKELY(p != NULL)) {
                const s32 scale = sign_extend((gqr >> 8) & 0x3Fu, 6);
                const __m128 conv = _mm_mul_ps(_mm_cvtpd_ps(gxrt_ps_pair(cpu, s)),
                                               _mm_set1_ps(f32_value((u32)(127 + scale) << 23)));
                if (GXRT_LIKELY((_mm_movemask_ps(_mm_cmpunord_ps(conv, conv)) & 3) == 0)) {
                    const __m128 lim = _mm_min_ps(_mm_max_ps(conv, _mm_set1_ps(-32768.0f)), _mm_set1_ps(32767.0f));
                    const __m128i v = _mm_cvttps_epi32(lim);
                    const u32 v0 = (u32)_mm_cvtsi128_si32(v), v1 = (u32)_mm_cvtsi128_si32(_mm_srli_si128(v, 4));
                    write_be32(p, v0 << 16 | (v1 & 0xFFFFu));
                    return true;
                }
            }
        }
    }
    return gxrt_psq_store_c(cpu, s, ea, w, gqr_index, indexed, cia);
}

#endif /* GATCHA_PS_SSE2_H */
