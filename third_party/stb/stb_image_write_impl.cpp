// Compiles the stb_image_write implementation exactly once (the single-header idiom).
// Only the PNG writer is used (app/screenshot_writer.cpp); the header has no per-format
// opt-out macros, so the other writers are compiled but never referenced. Consumers include
// "stb_image_write.h" and link //third_party/stb:stb_image_write.
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"
