/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <cstdio>
#include <string>

#include "tools/course_dims/landings.hpp"
#include "tools/course_dims/maneuvers.hpp"

int main() {
    using namespace unbound::course_dims;
    std::string const out =
        landingsTsv(probeAllLandings(probeMap())) + "\n" + runsTsv(probeAllRuns());
    std::fputs(out.c_str(), stdout);
    return 0;
}
