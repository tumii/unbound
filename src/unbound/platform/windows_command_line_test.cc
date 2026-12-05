/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/platform/windows_command_line.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace {

TEST(WindowsCommandLineTest, ExecutableOnlyProducesNoTrailingSpace) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {}),
              R"("C:\unbound\main.exe")");
}

TEST(WindowsCommandLineTest, SingleArgumentIsAppendedAfterTheExecutable) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {"--host"}),
              R"("C:\unbound\main.exe" "--host")");
}

TEST(WindowsCommandLineTest, TwoArgumentsAreJoinedByExactlyOneSpace) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {"--host", "--port"}),
              R"("C:\unbound\main.exe" "--host" "--port")");
}

TEST(WindowsCommandLineTest, ArgumentContainingASpaceStaysWithinOneQuotedElement) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)",
                                                    {"--config-dir", R"(C:\my games\cfg)"}),
              R"("C:\unbound\main.exe" "--config-dir" "C:\my games\cfg")");
}

TEST(WindowsCommandLineTest, EmptyArgumentBecomesAnEmptyQuotedElement) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {""}),
              R"("C:\unbound\main.exe" "")");
}

TEST(WindowsCommandLineTest, EmbeddedDoubleQuoteIsEscaped) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {R"(a"b)"}),
              R"("C:\unbound\main.exe" "a\"b")");
}

TEST(WindowsCommandLineTest, TrailingBackslashIsDoubledBeforeTheClosingQuote) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {R"(C:\dir\)"}),
              R"("C:\unbound\main.exe" "C:\dir\\")");
}

TEST(WindowsCommandLineTest, BackslashRunImmediatelyBeforeAnEmbeddedQuoteIsDoubled) {
    // Two backslashes then a quote: the run doubles to four, and the quote
    // itself is emitted as \", for five backslashes total before it.
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {R"(a\\"b)"}),
              R"("C:\unbound\main.exe" "a\\\\\"b")");
}

TEST(WindowsCommandLineTest, BackslashesNotAdjacentToAQuoteAreCopiedVerbatim) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {R"(C:\a\b)"}),
              R"("C:\unbound\main.exe" "C:\a\b")");
}

TEST(WindowsCommandLineTest, ExecutablePathContainingASpaceIsQuoted) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\Program Files\unbound\main.exe)", {}),
              R"("C:\Program Files\unbound\main.exe")");
}

TEST(WindowsCommandLineTest, EmptyExecutablePathYieldsAnEmptyResult) {
    EXPECT_EQ(unbound::platform::windowsCommandLine("", {}), "");
}

TEST(WindowsCommandLineTest, EmptyExecutablePathYieldsAnEmptyResultEvenWithArguments) {
    EXPECT_EQ(unbound::platform::windowsCommandLine("", {"--host"}), "");
}

TEST(WindowsCommandLineTest, SingleBackslashArgumentIsDoubledBeforeTheClosingQuote) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {R"(\)"}),
              R"("C:\unbound\main.exe" "\\")");
}

TEST(WindowsCommandLineTest, SingleQuoteArgumentIsEscaped) {
    EXPECT_EQ(unbound::platform::windowsCommandLine(R"(C:\unbound\main.exe)", {R"(")"}),
              R"("C:\unbound\main.exe" "\"")");
}

}  // namespace
