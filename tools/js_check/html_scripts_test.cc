/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/js_check/html_scripts.hpp"

#include <gtest/gtest.h>

#include <string>
#include <vector>

namespace unbound::tools {
namespace {

TEST(InlineScripts, EmptyInputGivesNoScripts) { EXPECT_TRUE(inlineScripts("").empty()); }

TEST(InlineScripts, ScriptFreeHtmlGivesNoScripts) {
    EXPECT_TRUE(inlineScripts("<html><body><p>hi</p></body></html>").empty());
}

TEST(InlineScripts, PlainScriptIsOneClassicScriptOnLineOne) {
    auto const scripts = inlineScripts("<script>a()</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].kind, ScriptKind::k_classic);
    EXPECT_EQ(scripts[0].first_line, 1U);
    EXPECT_EQ(scripts[0].text, "a()");
}

TEST(InlineScripts, FirstLineIsTheLineOfTheTagsClosingBracket) {
    auto const scripts = inlineScripts("<html>\n<body>\n<script>\nfoo();\n</script>\n");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].first_line, 3U);
    EXPECT_EQ(scripts[0].text, "\nfoo();\n");
}

TEST(InlineScripts, TagSpanningLinesStartsOnTheLineOfItsBracket) {
    auto const scripts = inlineScripts("<script\n  type=\"module\"\n>x</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].first_line, 3U);
    EXPECT_EQ(scripts[0].text, "x");
}

TEST(InlineScripts, TagsAreCaseInsensitive) {
    auto const scripts = inlineScripts("<SCRIPT>b()</Script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].text, "b()");
}

TEST(InlineScripts, LongerTagNamesAreNotScripts) {
    EXPECT_TRUE(inlineScripts("<scripts>a()</scripts>").empty());
    EXPECT_TRUE(inlineScripts("<scriptx>a()</scriptx>").empty());
}

TEST(InlineScripts, SrcScriptIsSkipped) {
    EXPECT_TRUE(inlineScripts("<script src=\"x.js\"></script>").empty());
}

TEST(InlineScripts, DataSrcIsNotSrc) {
    auto const scripts = inlineScripts("<script data-src=\"x\">b()</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].text, "b()");
}

TEST(InlineScripts, ClassicTypesGiveClassic) {
    for (char const* html :
         {"<script type=\"\">a</script>", "<script type=\"text/javascript\">a</script>",
          "<script type=\"application/javascript\">a</script>"}) {
        auto const scripts = inlineScripts(html);
        ASSERT_EQ(scripts.size(), 1U) << html;
        EXPECT_EQ(scripts[0].kind, ScriptKind::k_classic) << html;
    }
}

TEST(InlineScripts, ModuleTypeGivesModule) {
    auto const scripts = inlineScripts("<script type=\"module\">a</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].kind, ScriptKind::k_module);
}

TEST(InlineScripts, SingleQuotedJsonTypeGivesJson) {
    auto const scripts = inlineScripts("<script type='application/json'>{}</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].kind, ScriptKind::k_json);
}

TEST(InlineScripts, BareImportmapTypeGivesJson) {
    auto const scripts = inlineScripts("<script type=importmap>{}</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].kind, ScriptKind::k_json);
}

TEST(InlineScripts, UnknownTypeIsSkipped) {
    EXPECT_TRUE(inlineScripts("<script type=\"text/template\"><p></p></script>").empty());
}

TEST(InlineScripts, AttributeNameAndValueAreLowerCased) {
    auto const scripts = inlineScripts("<script TYPE=\"Module\">a</script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].kind, ScriptKind::k_module);
}

TEST(InlineScripts, SeveralScriptsComeInDocumentOrderWithOwnLines) {
    auto const scripts = inlineScripts(
        "<script>one</script>\n"
        "<script src=\"skip.js\"></script>\n"
        "<p>\n"
        "<script type=\"application/json\">{}</script>\n"
        "<script type=\"module\">three</script>");
    ASSERT_EQ(scripts.size(), 3U);
    EXPECT_EQ(scripts[0].text, "one");
    EXPECT_EQ(scripts[0].first_line, 1U);
    EXPECT_EQ(scripts[1].kind, ScriptKind::k_json);
    EXPECT_EQ(scripts[1].first_line, 4U);
    EXPECT_EQ(scripts[2].kind, ScriptKind::k_module);
    EXPECT_EQ(scripts[2].text, "three");
    EXPECT_EQ(scripts[2].first_line, 5U);
}

TEST(InlineScripts, MissingCloseTagRunsToEndOfInput) {
    auto const scripts = inlineScripts("<p></p><script>a();\nb();");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].text, "a();\nb();");
}

TEST(InlineScripts, UnterminatedOpeningTagGivesNoScript) {
    EXPECT_TRUE(inlineScripts("<p></p><script type=\"module\"").empty());
}

TEST(InlineScripts, ScriptAtVeryEndOfInputGivesNoScript) {
    EXPECT_TRUE(inlineScripts("<p></p><script").empty());
}

TEST(InlineScripts, EmptyBodyGivesEmptyText) {
    auto const scripts = inlineScripts("<script></script>");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_TRUE(scripts[0].text.empty());
}

TEST(InlineScripts, ScriptInsideHtmlCommentStillCounts) {
    auto const scripts = inlineScripts("<!-- <script>c()</script> -->");
    ASSERT_EQ(scripts.size(), 1U);
    EXPECT_EQ(scripts[0].text, "c()");
}

}  // namespace
}  // namespace unbound::tools
