// VI (paso 6 del M0, adelantado para el puente GX: docs/RUNTIME-NATIVO.md 17.14).
//
// La imagen la presenta aurora con la copia de la EFB a la XFB (puente GX), no VI. De VI solo
// hace falta lo que el juego ve en la RAM: la estructura sombra de los registros (803D7B68, que
// rellenan VIConfigure, VIFlush, VISetNextFrameBuffer y VISetBlack sin tocar el hardware: se
// quedan traducidas), las variables del área de datos pequeños (r13) y el retrazado vertical,
// que el runtime entrega a 59,94 Hz con el reloj del host (Guest::deliver_retrace).
#include "sdk.hpp"

#include "../guest.hpp"

namespace gatcha::sdk {
namespace {

// Registro de control de VI (CC002002) como lo deja el IPL: imagen activada (ENB), entrelazada
// (NIN = 0) y NTSC (FMT = 0). Fuente: VideoInterfaceManager::Preset de Dolphin (VideoInterface.cpp),
// que lo pone así antes de arrancar un juego NTSC; esta ISO es NTSC (GG4E08).
constexpr uint32_t kIplDisplayControl = 0x0001u;

// Lo que VIInit (80210C20) hace con el hardware. Lee el control: con la imagen ya activada no llama a __VIInit, que
// programaría VI entero. Lo demás que lee son las interrupciones de pantalla (CC002030, CC002034), sin ninguna
// pendiente, y lo que escribe (esas y el filtro, CC00204C-CC002070) no hace falta: la imagen la saca aurora.
// Los retrazados empiezan cuando desenmascara su interrupción (__OSUnmaskInterrupts, os.cpp).
uint32_t vi_read(Guest&, uint32_t address) { return address == 0xCC002002u ? kIplDisplayControl : 0; }
void vi_write(Guest&, uint32_t, uint32_t) {}

constexpr Registers kRegisters[] = {{0x80210C20u, 0x802110CCu, 0xCC002002u, 0xCC002070u, &vi_read, &vi_write}};

// u32 VIGetDTVStatus(void) — 802125B4: con interrupciones desactivadas lee el estado DTV de VI
// (CC00206E) y devuelve el bit 0, cable de componentes conectado (802125C4-802125D8). Aquí 0: sin
// barrido progresivo, como el reloj de VI de 27 MHz (17.14). Dolphin lo pone a 1 por defecto
// (component_plugged = SYSCONF_PROGRESSIVE_SCAN, VideoInterface.cpp:165 y SYSCONFSettings.cpp:17).
void VIGetDTVStatus(Guest& g) {
  const uint32_t level = g.call(0x802037B4u);  // OSDisableInterrupts (802125C4)
  g.call(0x802037DCu, {level});                // OSRestoreInterrupts (802125D4)
  g.cpu().gpr[3] = 0;
}

constexpr Native kNatives[] = {
    {"VIGetDTVStatus", &VIGetDTVStatus},
};

}  // namespace

std::span<const Native> vi_natives() { return kNatives; }
std::span<const Registers> vi_registers() { return kRegisters; }

}  // namespace gatcha::sdk
