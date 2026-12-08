#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/ConversionTemp.h"
#include <set>

using test::TempDir;
namespace fs = std::filesystem;

TEST(each_conversion_gets_its_own_new_directory) {
    TempDir dir;
    const fs::path root = dir.Path("ImportTemp");
    std::set<std::string> seen;
    for (int i = 0; i < 200; i++) {
        const std::string created = ConversionTemp::CreateDirectory(root);
        REQUIRE(!created.empty());
        CHECK(fs::is_directory(created));
        CHECK(fs::path(created).parent_path() == root);
        CHECK(seen.insert(created).second);
    }
}

TEST(creating_a_directory_fails_cleanly_when_the_root_is_unusable) {
    TempDir dir;
    REQUIRE(test::WriteText(dir.Path("file.txt"), "x"));
    CHECK(ConversionTemp::CreateDirectory(dir.Path("file.txt")).empty());
    CHECK(ConversionTemp::CreateDirectory(dir.Path("file.txt") / "sub").empty());
}

TEST(stale_directories_are_purged_and_fresh_ones_kept) {
    TempDir dir;
    const fs::path root = dir.Path("ImportTemp");
    const std::string oldDir = ConversionTemp::CreateDirectory(root);
    const std::string freshDir = ConversionTemp::CreateDirectory(root);
    REQUIRE(!oldDir.empty() && !freshDir.empty());
    REQUIRE(test::WriteText(fs::path(oldDir) / "model.glb", "x"));
    REQUIRE(test::WriteText(root / "loose.txt", "x"));

    std::error_code ec;
    fs::last_write_time(oldDir, fs::file_time_type::clock::now() - std::chrono::hours(48), ec);
    REQUIRE(!ec);
    fs::last_write_time(root / "loose.txt", fs::file_time_type::clock::now() - std::chrono::hours(48), ec);

    ConversionTemp::PurgeStale(root, std::chrono::hours(24));
    CHECK(!fs::exists(oldDir));
    CHECK(fs::exists(freshDir));
    CHECK(fs::exists(root / "loose.txt"));
}

TEST(purging_never_follows_links_out_of_the_root) {
    TempDir dir;
    const fs::path root = dir.Path("ImportTemp");
    REQUIRE(!ConversionTemp::CreateDirectory(root).empty());
    REQUIRE(test::WriteText(dir.Path("precious") / "keep.txt", "x"));
    std::error_code ec;
    fs::last_write_time(dir.Path("precious"), fs::file_time_type::clock::now() - std::chrono::hours(48), ec);

    fs::create_directory_symlink(dir.Path("precious"), root / "link", ec);
    if (ec) {
        std::printf("    skipped: symbolic links are not available here\n");
        return;
    }
    ConversionTemp::PurgeStale(root, std::chrono::hours(24));
    CHECK(fs::exists(dir.Path("precious") / "keep.txt"));
}

TEST(purging_a_missing_root_does_nothing) {
    TempDir dir;
    ConversionTemp::PurgeStale(dir.Path("nowhere"), std::chrono::hours(1));
    CHECK(!fs::exists(dir.Path("nowhere")));
}

TEST_MAIN()
