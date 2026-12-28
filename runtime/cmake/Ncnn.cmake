# ncnn (Tencent, BSD-3-Clause), estática, con Vulkan y solo las capas que usan los modelos de runtime/modelos/.
# Carga el Vulkan del sistema al usarlo (NCNN_SIMPLEVK): si no hay, el programa arranca igual y lo dice.
include(FetchContent)
FetchContent_Declare(ncnn
  URL https://github.com/Tencent/ncnn/releases/download/20261020/ncnn-20261020-full-source.zip
  URL_HASH SHA256=699d9acc67489eee0993a551ca1ebc247bbf0f4e33babe1dec810e6a9a52b988
  SOURCE_SUBDIR no-configurar)
foreach (_o NCNN_VULKAN NCNN_SIMPLEVK)
  set(${_o} ON CACHE BOOL "" FORCE)
endforeach ()
foreach (_o NCNN_OPENMP NCNN_INSTALL_SDK NCNN_C_API NCNN_PIXEL NCNN_PIXEL_ROTATE NCNN_PIXEL_AFFINE NCNN_PIXEL_DRAWING NCNN_INT8
         NCNN_WEIGHT_QUANT NCNN_BF16 NCNN_RUNTIME_CPU NCNN_BUILD_BENCHMARK NCNN_BUILD_TOOLS NCNN_BUILD_EXAMPLES NCNN_BUILD_TESTS
         NCNN_SHARED_LIB NCNN_AVX NCNN_FMA NCNN_F16C NCNN_AVX2 NCNN_AVX512 NCNN_XOP)
  set(${_o} OFF CACHE BOOL "" FORCE)
endforeach ()
set(_keep AbsVal BinaryOp Clip Concat Convolution Crop Deconvolution Flatten Gemm HardSwish InnerProduct Input Interp Mish Packing Padding
  PixelShuffle Pooling ReLU Reshape Sigmoid Split Swish UnaryOp Cast Noop)
FetchContent_MakeAvailable(ncnn)  # solo descarga: SOURCE_SUBDIR no existe
file(STRINGS "${ncnn_SOURCE_DIR}/src/CMakeLists.txt" _layers REGEX "^ncnn_add_layer\\(")
foreach (_l IN LISTS _layers)
  string(REGEX REPLACE "^ncnn_add_layer\\(([A-Za-z0-9]+).*" "\\1" _l "${_l}")
  if (NOT _l IN_LIST _keep)
    string(TOLOWER "${_l}" _l)
    set(WITH_LAYER_${_l} OFF CACHE BOOL "" FORCE)
  endif ()
endforeach ()
add_subdirectory("${ncnn_SOURCE_DIR}" "${ncnn_BINARY_DIR}" EXCLUDE_FROM_ALL)
