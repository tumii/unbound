/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdio>
#include <string>

#include "tools/course_dims/maneuvers.hpp"

int main() {
    using namespace unbound::course_dims;
    std::string const json = dimsJson(measureAll(probeMap()));
    std::printf("%s\n", json.c_str());
    return 0;
}
