#include "TestHelper.h"
#include "Core/TextEditing.h"
#include <random>

using namespace TextEditing;

namespace {

bool IsValidUtf8(const std::string& s) {
    size_t i = 0;
    while (i < s.size()) {
        const unsigned char c = (unsigned char)s[i];
        size_t len = 0;
        unsigned int cp = 0;
        if (c < 0x80) { len = 1; cp = c; }
        else if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
        else return false;
        if (s.size() - i < len) return false;
        for (size_t k = 1; k < len; k++) {
            const unsigned char cc = (unsigned char)s[i + k];
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (len == 2 && cp < 0x80) return false;
        if (len == 3 && cp < 0x800) return false;
        if (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return false;
        if (cp >= 0xD800 && cp <= 0xDFFF) return false;
        i += len;
    }
    return true;
}

}

TEST(codepoint_steps_stay_on_boundaries) {
    const std::string s = "a\xC3\xA4" "b\xE2\x82\xAC" "c\xF0\x9F\x98\x80";
    CHECK_EQ_STR(std::to_string(NextCodepoint(s, 0)), "1");
    CHECK_EQ_STR(std::to_string(NextCodepoint(s, 1)), "3");
    CHECK_EQ_STR(std::to_string(NextCodepoint(s, 4)), "7");
    CHECK_EQ_STR(std::to_string(NextCodepoint(s, 8)), std::to_string(s.size()));
    CHECK_EQ_STR(std::to_string(PrevCodepoint(s, s.size())), "8");
    CHECK_EQ_STR(std::to_string(PrevCodepoint(s, 7)), "4");
    CHECK_EQ_STR(std::to_string(PrevCodepoint(s, 3)), "1");
    CHECK_EQ_STR(std::to_string(PrevCodepoint(s, 0)), "0");
    CHECK_EQ_STR(std::to_string(NextCodepoint(s, s.size() + 5)), std::to_string(s.size()));
}

TEST(word_movement_stops_at_spaces) {
    const std::string s = "hello  big world";
    CHECK_EQ_STR(std::to_string(WordRight(s, 0)), "5");
    CHECK_EQ_STR(std::to_string(WordRight(s, 5)), "10");
    CHECK_EQ_STR(std::to_string(WordRight(s, 10)), "16");
    CHECK_EQ_STR(std::to_string(WordRight(s, 16)), "16");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 16)), "11");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 11)), "7");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 7)), "0");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 0)), "0");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 3)), "0");
    CHECK_EQ_STR(std::to_string(WordRight(s, 2)), "5");
}

TEST(word_movement_treats_newline_as_a_separator) {
    const std::string s = "ab\ncd";
    CHECK_EQ_STR(std::to_string(WordRight(s, 0)), "2");
    CHECK_EQ_STR(std::to_string(WordRight(s, 2)), "5");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 5)), "3");
    CHECK_EQ_STR(std::to_string(WordLeft(s, 3)), "0");
}

TEST(lines_split_on_newlines) {
    const std::vector<Line> lines = SplitLines("ab\n\ncde");
    REQUIRE(lines.size() == 3);
    CHECK(lines[0].start == 0 && lines[0].end == 2);
    CHECK(lines[1].start == 3 && lines[1].end == 3);
    CHECK(lines[2].start == 4 && lines[2].end == 7);
    CHECK_EQ_STR(std::to_string(LineOf(lines, 0)), "0");
    CHECK_EQ_STR(std::to_string(LineOf(lines, 2)), "0");
    CHECK_EQ_STR(std::to_string(LineOf(lines, 3)), "1");
    CHECK_EQ_STR(std::to_string(LineOf(lines, 7)), "2");
    CHECK_EQ_STR(std::to_string(LineOf(lines, 99)), "2");
    CHECK(SplitLines("").size() == 1);
}

TEST(newlines_are_normalized) {
    CHECK_EQ_STR(NormalizeNewlines("a\r\nb\rc\nd"), "a\nb\nc\nd");
    CHECK_EQ_STR(NormalizeNewlines("\r\r\n"), "\n\n");
}

TEST(paste_keeps_newlines_only_when_allowed) {
    CHECK_EQ_STR(FilterInsert("a\r\nb", "", 0, false, true, 100), "a\nb");
    CHECK_EQ_STR(FilterInsert("a\r\nb", "", 0, false, false, 100), "ab");
    CHECK_EQ_STR(FilterInsert("a\tb", "", 0, false, true, 100), "a b");
    CHECK_EQ_STR(FilterInsert(std::string("a\0b\x01\x7F" "c", 6), "", 0, false, true, 100), "abc");
}

TEST(paste_is_cut_to_the_room_left_on_codepoint_boundaries) {
    CHECK_EQ_STR(FilterInsert("abcdef", "", 0, false, true, 3), "abc");
    CHECK_EQ_STR(FilterInsert("\xC3\xA4\xC3\xA4\xC3\xA4", "", 0, false, true, 5), "\xC3\xA4\xC3\xA4");
    CHECK_EQ_STR(FilterInsert("abc", "", 0, false, true, 0), "");
}

TEST(paste_drops_invalid_utf8) {
    CHECK_EQ_STR(FilterInsert("a\xC3" "b", "", 0, false, true, 100), "ab");
    CHECK_EQ_STR(FilterInsert("a\x80" "b", "", 0, false, true, 100), "ab");
    CHECK_EQ_STR(FilterInsert("a\xC0\xAF" "b", "", 0, false, true, 100), "ab");
    CHECK_EQ_STR(FilterInsert("a\xED\xA0\x80" "b", "", 0, false, true, 100), "ab");
    CHECK_EQ_STR(FilterInsert("a\xF5\x80\x80\x80" "b", "", 0, false, true, 100), "ab");
    CHECK_EQ_STR(FilterInsert("a\xC2\x85" "b", "", 0, false, true, 100), "ab");
    CHECK_EQ_STR(FilterInsert("\xE2\x82\xAC", "", 0, false, true, 100), "\xE2\x82\xAC");
}

TEST(numeric_paste_follows_typing_rules) {
    CHECK_EQ_STR(FilterInsert("12.5", "", 0, true, true, 100), "12.5");
    CHECK_EQ_STR(FilterInsert(" 1 2 ", "", 0, true, true, 100), "12");
    CHECK_EQ_STR(FilterInsert("1.2.3", "", 0, true, true, 100), "1.23");
    CHECK_EQ_STR(FilterInsert("1.2", "5.", 2, true, true, 100), "12");
    CHECK_EQ_STR(FilterInsert("-5", "", 0, true, true, 100), "-5");
    CHECK_EQ_STR(FilterInsert("5-5", "", 0, true, true, 100), "55");
    CHECK_EQ_STR(FilterInsert("-5", "3", 1, true, true, 100), "5");
    CHECK_EQ_STR(FilterInsert("-5", "3", 0, true, true, 100), "-5");
    CHECK_EQ_STR(FilterInsert("-5", "-3", 0, true, true, 100), "5");
    CHECK_EQ_STR(FilterInsert("1\n2", "", 0, true, true, 100), "12");
    CHECK_EQ_STR(FilterInsert("\xC3\xA4" "7", "", 0, true, true, 100), "7");
    CHECK_EQ_STR(FilterInsert("abc", "", 0, true, true, 100), "");
}

TEST(huge_input_is_bounded) {
    const std::string huge(5u * 1024u * 1024u, 'x');
    CHECK(FilterInsert(huge, "", 0, false, true, 256).size() == 256);
    CHECK(FilterInsert(huge, "", 0, false, true, 10u * 1024u * 1024u).size() <= (1u << 20));
    const std::string junk(3u * 1024u * 1024u, '\x01');
    CHECK(FilterInsert(junk, "", 0, false, true, 256).empty());
}

TEST(random_bytes_always_give_valid_bounded_text) {
    std::mt19937 rng(12345);
    for (int round = 0; round < 3000; round++) {
        std::string input;
        const int length = (int)(rng() % 64);
        for (int i = 0; i < length; i++) input += (char)(rng() & 0xFF);
        const bool numeric = (rng() % 3) == 0;
        const bool newlines = (rng() % 2) == 0;
        const size_t limit = rng() % 40;
        const std::string existing = (rng() % 2) ? "1.5" : "";
        const size_t pos = existing.empty() ? 0 : rng() % (existing.size() + 1);
        const std::string out = FilterInsert(input, existing, pos, numeric, newlines, limit);
        CHECK(IsValidUtf8(out));
        CHECK(out.size() <= limit);
        CHECK(out.find('\r') == std::string::npos);
        CHECK(out.find('\0') == std::string::npos);
        if (!newlines || numeric) CHECK(out.find('\n') == std::string::npos);
        if (numeric) {
            for (char c : out) CHECK((c >= '0' && c <= '9') || c == '.' || c == '-');
        }
    }
}

TEST_MAIN()
