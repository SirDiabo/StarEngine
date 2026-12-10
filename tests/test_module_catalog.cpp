#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/ModuleCatalog.h"
#include "Core/ModuleVersion.h"
#include "Core/ModuleManifest.h"
#include <random>

namespace {

bool Parses(const std::string& text) {
    ModuleVersion v;
    return ModuleVersionUtil::Parse(text, v);
}

int Cmp(const std::string& a, const std::string& b) {
    ModuleVersion va, vb;
    const bool okA = ModuleVersionUtil::Parse(a, va);
    const bool okB = ModuleVersionUtil::Parse(b, vb);
    CHECK_MSG(okA && okB, (a + " vs " + b).c_str());
    return ModuleVersionUtil::Compare(va, vb);
}

}

TEST(version_parsing_accepts_common_shapes) {
    CHECK(Parses("1"));
    CHECK(Parses("1.0"));
    CHECK(Parses("v1.2.3"));
    CHECK(Parses("V1.2.3"));
    CHECK(Parses("1.2.3-beta.1"));
    CHECK(Parses("1.2.3+build5"));
    CHECK(Parses("1.2.3-rc.1+b7"));
    CHECK(Parses("0.12"));
    CHECK(Parses("1.2.3.4"));
}

TEST(version_parsing_rejects_junk) {
    for (const char* bad : { "", "v", "abc", "1..2", ".1", "1.", "1.2.x", "1.2.3.4.5", "1.2.3-", "1.2.3+",
                              "1.2.3-be ta", "1.2.3-beta..1", "-1.0", "1.0;rm", "1.0\n2", "1234567890.0",
                              "1.0-1234567890" }) {
        CHECK_MSG(!Parses(bad), bad);
    }
    CHECK(!Parses(std::string(41, '1')));
    CHECK(!Parses(std::string("1.0\0" "x", 5)));
}

TEST(versions_compare_like_semver) {
    CHECK(Cmp("1.0", "1.0.0") == 0);
    CHECK(Cmp("v1.0.0", "1.0.0") == 0);
    CHECK(Cmp("1.2.3", "1.10.0") < 0);
    CHECK(Cmp("2.0.0", "1.99.99") > 0);
    CHECK(Cmp("1.0.0-beta", "1.0.0") < 0);
    CHECK(Cmp("1.0.0", "1.0.0-rc.1") > 0);
    CHECK(Cmp("1.0.0-beta.2", "1.0.0-beta.10") < 0);
    CHECK(Cmp("1.0.0-alpha", "1.0.0-beta") < 0);
    CHECK(Cmp("1.0.0-1", "1.0.0-alpha") < 0);
    CHECK(Cmp("1.0.0-beta", "1.0.0-beta.1") < 0);
    CHECK(Cmp("1.0.0-beta.1", "1.0.0-beta.1") == 0);
    CHECK(Cmp("1.0.0+a", "1.0.0+b") == 0);
}

TEST(updates_are_offered_only_for_newer_suitable_versions) {
    CHECK(ModuleVersionUtil::UpdateAvailable("1.0.0", "1.1.0"));
    CHECK(ModuleVersionUtil::UpdateAvailable("1.0", "1.0.1"));
    CHECK(!ModuleVersionUtil::UpdateAvailable("1.1.0", "1.1.0"));
    CHECK(!ModuleVersionUtil::UpdateAvailable("1.2.0", "1.1.0"));
    CHECK(!ModuleVersionUtil::UpdateAvailable("1.0.0", "1.1.0-beta.1"));
    CHECK(ModuleVersionUtil::UpdateAvailable("1.1.0-beta.1", "1.1.0-beta.2"));
    CHECK(ModuleVersionUtil::UpdateAvailable("1.1.0-beta.2", "1.1.0"));
    CHECK(ModuleVersionUtil::UpdateAvailable("1.0.0-beta", "1.1.0-beta"));
    CHECK(!ModuleVersionUtil::UpdateAvailable("junk", "1.1.0"));
    CHECK(!ModuleVersionUtil::UpdateAvailable("1.0.0", "junk"));
    CHECK(!ModuleVersionUtil::UpdateAvailable("", ""));
}

TEST(engine_version_minimums) {
    CHECK(ModuleVersionUtil::IsAtLeast("0.12", "0.12"));
    CHECK(ModuleVersionUtil::IsAtLeast("0.12.1", "0.12"));
    CHECK(ModuleVersionUtil::IsAtLeast("1.0", "0.12"));
    CHECK(!ModuleVersionUtil::IsAtLeast("0.11", "0.12"));
    CHECK(!ModuleVersionUtil::IsAtLeast("0.11.9", "0.12"));
    CHECK(ModuleVersionUtil::IsAtLeast("0.12-beta", "0.12"));
    CHECK(!ModuleVersionUtil::IsAtLeast("0.12", "junk"));
}

TEST(repository_ids_are_strict) {
    for (const char* good : { "a/b", "Owner/Example-Importer", "x_y/z.w", "o/r-1" }) {
        CHECK_MSG(ModuleCatalog::IsValidRepoId(good), good);
    }
    for (const char* bad : { "", "a", "a/b/c", "/b", "a/", "-a/b", ".a/b", "a/..", "a/b c", "a/b;rm", "a/b$(x)",
                              "a/b\n", "a\\b", "https://x/y", "a/-b", "../b" }) {
        CHECK_MSG(!ModuleCatalog::IsValidRepoId(bad), bad);
    }
    CHECK(!ModuleCatalog::IsValidRepoId(std::string(101, 'a') + "/b"));
}

TEST(release_tags_are_strict) {
    for (const char* good : { "v1.0.0", "1.2", "v1.0.0-beta.1", "v1.0.0+b5", "release_3" }) {
        CHECK_MSG(ModuleCatalog::IsValidTag(good), good);
    }
    for (const char* bad : { "", "-x", ".x", "+x", "a b", "a/b", "../x", "a..b", "a;b", "a$b", "--upload-pack=x" }) {
        CHECK_MSG(!ModuleCatalog::IsValidTag(bad), bad);
    }
    CHECK(!ModuleCatalog::IsValidTag(std::string(65, 'a')));
}

TEST(catalog_entries_are_parsed_with_defaults) {
    const std::string text =
        "# official modules\n"
        "format=1\n"
        "\n"
        "name=ExampleImporter\n"
        "repository=Owner/Example-Importer\n"
        "version=1.1.0\n"
        "category=Import\n"
        "description=Imports example files.\n"
        "engineModule=true\n"
        "minEngine=0.12\n"
        "\n"
        "name=Networking\n"
        "repository=SirDiabo/StarEngine-Networking\n"
        "version=2.0.0-beta.1\n"
        "tag=release-2.0.0-beta.1\n";
    ModuleCatalog::ParseResult result;
    REQUIRE(ModuleCatalog::Parse(text, result));
    REQUIRE(result.entries.size() == 2);
    CHECK(result.skipped == 0);
    CHECK_EQ_STR(result.entries[0].name, "ExampleImporter");
    CHECK_EQ_STR(result.entries[0].tag, "v1.1.0");
    CHECK_EQ_STR(result.entries[0].minEngine, "0.12");
    CHECK_EQ_STR(result.entries[0].category, "Import");
    CHECK(result.entries[0].engineModule);
    CHECK_EQ_STR(result.entries[1].tag, "release-2.0.0-beta.1");
    CHECK_EQ_STR(result.entries[1].category, "Other");
    CHECK(!result.entries[1].engineModule);
}

TEST(catalog_handles_crlf_and_missing_trailing_newline) {
    ModuleCatalog::ParseResult result;
    REQUIRE(ModuleCatalog::Parse("name=A\r\nrepository=o/a\r\nversion=1.0\r\n\r\nname=B\r\nrepository=o/b\r\nversion=2", result));
    CHECK(result.entries.size() == 2);
    CHECK_EQ_STR(result.entries[1].version, "2");
}

TEST(bad_entries_are_skipped_not_trusted) {
    const std::string text =
        "name=Good\nrepository=o/good\nversion=1.0\n\n"
        "name=../evil\nrepository=o/evil\nversion=1.0\n\n"
        "name=BadRepo\nrepository=o/b;ad\nversion=1.0\n\n"
        "name=NoVersion\nrepository=o/nv\n\n"
        "name=BadVersion\nrepository=o/bv\nversion=one\n\n"
        "name=BadTag\nrepository=o/bt\nversion=1.0\ntag=--upload-pack=x\n\n"
        "name=BadMin\nrepository=o/bm\nversion=1.0\nminEngine=soon\n\n"
        "name=Good\nrepository=o/dupe\nversion=9.0\n";
    ModuleCatalog::ParseResult result;
    REQUIRE(ModuleCatalog::Parse(text, result));
    REQUIRE(result.entries.size() == 1);
    CHECK_EQ_STR(result.entries[0].repository, "o/good");
    CHECK(result.skipped == 7);
}

TEST(catalog_rejects_newer_formats_and_empty_or_huge_input) {
    ModuleCatalog::ParseResult result;
    CHECK(!ModuleCatalog::Parse("format=2\n\nname=A\nrepository=o/a\nversion=1\n", result));
    CHECK(!result.error.empty());
    CHECK(result.entries.empty());
    CHECK(ModuleCatalog::Parse("format=1\n\nname=A\nrepository=o/a\nversion=1\n", result));
    CHECK(!ModuleCatalog::Parse("", result));
    CHECK(!ModuleCatalog::Parse("# nothing\n", result));
    CHECK(!ModuleCatalog::Parse("name=../x\nrepository=o/x\nversion=1\n", result));
    CHECK(!ModuleCatalog::Parse(std::string(ModuleCatalog::kMaxCatalogBytes + 1, 'x'), result));
}

TEST(catalog_text_fields_are_cleaned) {
    std::string description = "Nice\x01 module\x7F";
    description += std::string(400, 'x');
    ModuleCatalog::ParseResult result;
    REQUIRE(ModuleCatalog::Parse("name=A\nrepository=o/a\nversion=1\ndescription=" + description + "\ncategory=" + std::string(80, 'c') + "\n", result));
    REQUIRE(result.entries.size() == 1);
    CHECK(result.entries[0].description.size() == 300);
    CHECK(result.entries[0].description.compare(0, 11, "Nice module") == 0);
    CHECK(result.entries[0].category.size() == 32);
}

TEST(catalog_entry_count_is_bounded) {
    std::string text;
    for (int i = 0; i < 700; i++) {
        text += "name=M" + std::to_string(i) + "\nrepository=o/m" + std::to_string(i) + "\nversion=1\n\n";
    }
    ModuleCatalog::ParseResult result;
    REQUIRE(ModuleCatalog::Parse(text, result));
    CHECK(result.entries.size() == ModuleCatalog::kMaxEntries);
    CHECK(result.skipped == 200);
}

TEST(thumbnail_file_names_are_plain_image_names) {
    for (const char* good : { "Example.png", "a-b_c.JPG", "x.jpeg", "v1.2.png" }) {
        CHECK_MSG(ModuleCatalog::IsValidThumbFileName(good), good);
    }
    for (const char* bad : { "", "x", "x.gif", "x.svg", "../x.png", "a/b.png", "a\\b.png", ".png", "-x.png", "a b.png", "a..png",
                              "x.png;rm", "x.png\n", "x.pngx" }) {
        CHECK_MSG(!ModuleCatalog::IsValidThumbFileName(bad), bad);
    }
    CHECK(!ModuleCatalog::IsValidThumbFileName(std::string(70, 'a') + ".png"));
}

TEST(a_bad_thumbnail_name_drops_only_the_thumbnail) {
    ModuleCatalog::ParseResult result;
    REQUIRE(ModuleCatalog::Parse("name=A\nrepository=o/a\nversion=1\nthumb=../evil.png\n\nname=B\nrepository=o/b\nversion=1\nthumb=b.png\n", result));
    REQUIRE(result.entries.size() == 2);
    CHECK(result.entries[0].thumb.empty());
    CHECK_EQ_STR(result.entries[1].thumb, "b.png");
}

TEST(compatibility_follows_the_minimum_engine) {
    CatalogEntry entry;
    CHECK(ModuleCatalog::IsCompatible(entry, "0.11"));
    entry.minEngine = "0.12";
    CHECK(!ModuleCatalog::IsCompatible(entry, "0.11"));
    CHECK(ModuleCatalog::IsCompatible(entry, "0.12"));
    CHECK(ModuleCatalog::IsCompatible(entry, ""));
    CHECK(ModuleCatalog::IsCompatible(entry, "dev"));
}

TEST(random_catalog_text_never_yields_unsafe_entries) {
    std::mt19937 rng(777);
    const char* pieces[] = { "name=", "repository=", "version=", "tag=", "minEngine=", "format=", "\n", "\n\n", "\r\n",
                              "A", "b/c", "1.2.3", "v2", "-", "..", ";", " ", "#", "=", "\x01", "\xC3\xA4", "o/r" };
    for (int round = 0; round < 3000; round++) {
        std::string text;
        const int count = (int)(rng() % 40);
        for (int i = 0; i < count; i++) text += pieces[rng() % (sizeof(pieces) / sizeof(pieces[0]))];
        ModuleCatalog::ParseResult result;
        if (!ModuleCatalog::Parse(text, result)) continue;
        for (const CatalogEntry& entry : result.entries) {
            CHECK(ModuleManifest::IsValidName(entry.name));
            CHECK(ModuleCatalog::IsValidRepoId(entry.repository));
            CHECK(ModuleCatalog::IsValidTag(entry.tag));
            CHECK(Parses(entry.version));
        }
    }
}

TEST(manifest_thumb_is_read_only_when_it_is_a_plain_image_name) {
    test::TempDir dir;
    REQUIRE(test::WriteText(dir.Path("Good/Good.starmodule"), "name=Good\nthumb=Good_Thumb.png\n"));
    REQUIRE(test::WriteText(dir.Path("Bad/Bad.starmodule"), "name=Bad\nthumb=../../secret.png\n"));
    REQUIRE(test::WriteText(dir.Path("None/None.starmodule"), "name=None\n"));
    ModuleManifest manifest;
    REQUIRE(ModuleManifest::LoadFromFile(dir.Path("Good/Good.starmodule").string(), manifest));
    CHECK(manifest.thumb == "Good_Thumb.png");
    REQUIRE(ModuleManifest::LoadFromFile(dir.Path("Bad/Bad.starmodule").string(), manifest));
    CHECK(manifest.thumb.empty());
    REQUIRE(ModuleManifest::LoadFromFile(dir.Path("None/None.starmodule").string(), manifest));
    CHECK(manifest.thumb.empty());
}

TEST_MAIN()
