/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

/// \file
/// \brief `cue_board --out DIR`: writes every board file and INDEX.txt to DIR.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

#include "src/unbound/app/capture_audio.hpp"
#include "tools/cue_board/board.hpp"

namespace {

/// \brief Writes the board to `dir`; returns the process exit code (0, or 1 naming the file that
///   could not be written on stderr), and the number of WAV files written in `*written`.
int writeBoard(std::filesystem::path const& dir, int* written) {
    namespace fs = std::filesystem;
    std::vector<unbound::cue_board::SheetEntry> index;
    int status = 0;
    unbound::cue_board::buildCueBoard(
        [&](unbound::cue_board::BoardFile const& file) {
            if (status != 0) return;
            fs::path const path = dir / file.name;
            if (!unbound::app::writeWavFile(path.string(), file.interleaved,
                                            unbound::cue_board::k_board_sample_rate)) {
                std::cerr << path.string() << '\n';
                status = 1;
                return;
            }
            ++*written;
        },
        &index);
    if (status != 0) return status;
    fs::path const index_path = dir / "INDEX.txt";
    std::ofstream out(index_path, std::ios::binary);
    out << unbound::cue_board::indexText(index);
    out.flush();
    if (!out) {
        std::cerr << index_path.string() << '\n';
        return 1;
    }
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    if (argc != 3 || std::string_view(argv[1]) != "--out") {
        std::cerr << "usage: cue_board --out DIR\n";
        return 2;
    }
    fs::path dir = argv[2];
    char const* base = std::getenv("BUILD_WORKING_DIRECTORY");
    if (dir.is_relative() && base != nullptr && *base != '\0') dir = fs::path(base) / dir;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        std::cerr << dir.string() << '\n';
        return 1;
    }
    int written = 0;
    int const status = writeBoard(dir, &written);
    if (status != 0) return status;
    std::cout << "cue_board: " << written + 1 << " files in " << fs::absolute(dir).string() << '\n';
    return 0;
}
