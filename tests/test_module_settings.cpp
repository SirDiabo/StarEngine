#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/ModuleSettings.h"
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

std::string ReadAll(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

}

TEST(names_keys_and_values_follow_strict_rules) {
    for (const char* good : { "Networking", "My Module", "a", "Mod.v2", "a_b-c" }) CHECK_MSG(ModuleSettings::IsValidModuleName(good), good);
    for (const char* bad : { "", ".hidden", " lead", "trail ", "trail.", "a/b", "a\\b", "..", "a..b", "a:b", "a=b", "caf\xC3\xA9" }) {
        CHECK_MSG(!ModuleSettings::IsValidModuleName(bad), bad);
    }
    CHECK(!ModuleSettings::IsValidModuleName(std::string(65, 'a')));

    for (const char* good : { "ServerAddress", "k1", "_x", "A_b_2" }) CHECK_MSG(ModuleSettings::IsValidKey(good), good);
    for (const char* bad : { "", "a b", "a.b", "a=b", "a/b", "caf\xC3\xA9" }) CHECK_MSG(!ModuleSettings::IsValidKey(bad), bad);

    CHECK(ModuleSettings::IsValidValue(""));
    CHECK(ModuleSettings::IsValidValue("star://host:7777#abc"));
    CHECK(!ModuleSettings::IsValidValue("a\nb"));
    CHECK(!ModuleSettings::IsValidValue("a\rb"));
    CHECK(!ModuleSettings::IsValidValue(std::string("a\0b", 3)));
    CHECK(ModuleSettings::IsValidValue(std::string(ModuleSettings::kMaxValueLength, 'a')));
    CHECK(!ModuleSettings::IsValidValue(std::string(ModuleSettings::kMaxValueLength + 1, 'a')));
}

TEST(values_are_saved_per_module_and_read_back_after_a_reload) {
    test::TempDir dir;
    ModuleSettings settings;
    settings.LoadProject(dir.Path("Project").string());
    CHECK(settings.SetString("Networking", "ServerAddress", "star://example.net:7777#key"));
    CHECK(settings.SetBool("Networking", "UseRelay", true));
    CHECK(settings.SetInt("Other", "Count", -42));
    CHECK(settings.SetFloat("Other", "Scale", 0.1f));
    CHECK(fs::is_regular_file(dir.Path("Project/Config/Modules/Networking.cfg")));
    CHECK(fs::is_regular_file(dir.Path("Project/Config/Modules/Other.cfg")));

    ModuleSettings reloaded;
    reloaded.LoadProject(dir.Path("Project").string());
    CHECK(reloaded.GetString("Networking", "ServerAddress") == "star://example.net:7777#key");
    CHECK(reloaded.GetBool("Networking", "UseRelay", false));
    CHECK(reloaded.GetInt("Other", "Count", 0) == -42);
    CHECK(reloaded.GetFloat("Other", "Scale", 0.0f) == 0.1f);
    CHECK(reloaded.Has("Networking", "UseRelay"));
    CHECK(!reloaded.Has("Networking", "Missing"));
}

TEST(typed_getters_fall_back_when_the_stored_text_is_not_that_type) {
    test::TempDir dir;
    ModuleSettings settings;
    settings.LoadProject(dir.Path("P").string());
    REQUIRE(settings.SetString("M", "Text", "hello"));
    CHECK(settings.GetInt("M", "Text", 7) == 7);
    CHECK(settings.GetFloat("M", "Text", 2.5f) == 2.5f);
    CHECK(settings.GetBool("M", "Text", true));
    CHECK(settings.GetString("M", "Absent", "fallback") == "fallback");
    CHECK(settings.GetInt("Nope", "Text", 9) == 9);
}

TEST(hostile_names_and_values_are_refused_and_write_nothing) {
    test::TempDir dir;
    ModuleSettings settings;
    settings.LoadProject(dir.Path("Project").string());
    CHECK(!settings.SetString("../Escape", "Key", "v"));
    CHECK(!settings.SetString("a/b", "Key", "v"));
    CHECK(!settings.SetString("Mod", "bad key", "v"));
    CHECK(!settings.SetString("Mod", "Key", "line1\nline2=injected"));
    CHECK(!settings.SetString("Mod", "Key", std::string(ModuleSettings::kMaxValueLength + 1, 'x')));
    CHECK(!fs::exists(dir.Path("Project/Config/Escape.cfg")));
    CHECK(!fs::exists(dir.Path("Escape.cfg")));
    CHECK(!fs::exists(dir.Path("Project/Config/Modules")));
    CHECK(settings.CollectPackaged().empty());
}

TEST(counts_are_capped) {
    test::TempDir dir;
    ModuleSettings settings;
    settings.LoadProject(dir.Path("P").string());
    for (size_t i = 0; i < ModuleSettings::kMaxKeysPerModule; i++) CHECK(settings.SetString("M", "k" + std::to_string(i), "v"));
    CHECK(!settings.SetString("M", "oneTooMany", "v"));
    CHECK(settings.SetString("M", "k0", "changed"));
    CHECK(settings.GetString("M", "k0") == "changed");

    ModuleSettings many;
    many.LoadProject(dir.Path("Q").string());
    for (size_t i = 0; i < ModuleSettings::kMaxModules; i++) CHECK(many.SetString("Mod" + std::to_string(i), "k", "v"));
    CHECK(!many.SetString("OneTooMany", "k", "v"));
}

TEST(loading_skips_bad_files_and_bad_lines) {
    test::TempDir dir;
    REQUIRE(test::WriteText(dir.Path("P/Config/Modules/Good.cfg"), "# header\nName=value\r\nCount=3\n"));
    REQUIRE(test::WriteText(dir.Path("P/Config/Modules/Mixed.cfg"), "ok=1\nbad key=2\n=3\nnoequalsign\nbig=" + std::string(5000, 'x') + "\n"));
    REQUIRE(test::WriteText(dir.Path("P/Config/Modules/bad name!.cfg"), "a=1\n"));
    REQUIRE(test::WriteText(dir.Path("P/Config/Modules/Ignored.txt"), "a=1\n"));
    ModuleSettings settings;
    settings.LoadProject(dir.Path("P").string());
    CHECK(settings.GetString("Good", "Name") == "value");
    CHECK(settings.GetInt("Good", "Count", 0) == 3);
    CHECK(settings.GetString("Mixed", "ok") == "1");
    CHECK(!settings.Has("Mixed", "bad key"));
    CHECK(!settings.Has("Mixed", "big"));
    CHECK(settings.CollectPackaged().size() == 3);
}

TEST(packaged_values_round_trip_and_ignore_malformed_keys) {
    test::TempDir dir;
    ModuleSettings source;
    source.LoadProject(dir.Path("P").string());
    REQUIRE(source.SetString("Networking", "Server", "star://h:1#k"));
    REQUIRE(source.SetBool("Mod.v2", "On", true));
    const auto packaged = source.CollectPackaged();
    CHECK(packaged.size() == 2);

    ModuleSettings game;
    auto hostile = packaged;
    hostile["nodot"] = "x";
    hostile[".key"] = "x";
    hostile["Mod."] = "x";
    hostile["../Escape.key"] = "x";
    hostile["Networking.bad key"] = "x";
    hostile["Networking.Line"] = "a\nb";
    game.ApplyPackaged(hostile);
    CHECK(game.GetString("Networking", "Server") == "star://h:1#k");
    CHECK(game.GetBool("Mod.v2", "On", false));
    CHECK(game.CollectPackaged().size() == 2);
    CHECK(game.FilePathFor("Networking").empty());
    CHECK(game.SetString("Networking", "Server", "changed"));
    CHECK(game.GetString("Networking", "Server") == "changed");
    CHECK(!fs::exists(dir.Path("P/Config/Modules/Networking.cfg")) || ReadAll(dir.Path("P/Config/Modules/Networking.cfg")).find("changed") == std::string::npos);
}

TEST_MAIN()
