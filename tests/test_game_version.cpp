#include "TestHelper.h"
#include "Core/GameVersion.h"

TEST(ordinary_versions_are_accepted) {
    CHECK(GameVersion::IsValid("1.0.0"));
    CHECK(GameVersion::IsValid("0.3 alpha"));
    CHECK(GameVersion::IsValid("2.1.0-beta+build.7"));
    CHECK(GameVersion::IsValid(GameVersion::kDefault));
    CHECK(GameVersion::IsValid(std::string(GameVersion::kMaxBytes, '9')));
}

TEST(bad_versions_are_rejected) {
    CHECK(!GameVersion::IsValid(""));
    CHECK(!GameVersion::IsValid(std::string(GameVersion::kMaxBytes + 1, '9')));
    CHECK(!GameVersion::IsValid(" 1.0"));
    CHECK(!GameVersion::IsValid("1.0 "));
    CHECK(!GameVersion::IsValid("1.0\n"));
    CHECK(!GameVersion::IsValid(std::string("1\0" "0", 3)));
    CHECK(!GameVersion::IsValid("1.0\t"));
    CHECK(!GameVersion::IsValid("v\xC3\xA9"));
    CHECK(!GameVersion::IsValid("1.0\x7F"));
}

TEST_MAIN()
