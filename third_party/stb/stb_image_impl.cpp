// Compiles the stb_image implementation exactly once (the single-header
// idiom). Map layers are 16-bit grayscale PNGs, so only the PNG decoder is
// pulled in. Consumers include "stb_image.h" and link //third_party/stb.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include "stb_image.h"
