// Compiles the stb_image implementation exactly once (the single-header
// idiom). Map layers are 16-bit grayscale PNGs and a map's skybox is an
// 8-bit equirectangular JPG (map_compile_lib's loadHeightmapPng/
// loadSkyboxImage), so both the PNG and JPEG decoders are pulled in and
// every other format decoder left out. Consumers include "stb_image.h" and
// link //third_party/stb.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"
