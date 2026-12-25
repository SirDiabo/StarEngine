#include "TestHelper.h"
#include "Runtime/PackagedGameConfig.h"

TEST(config_round_trips_including_project_module_settings) {
    PackagedGameConfig config;
    config.name = "My Game";
    config.renderScale = 0.75f;
    config.shadingType = "Unlit";
    config.defaultMap = "Maps/Start.starmap";
    config.gameVersion = "2.1.0-beta";
    config.gameActorClass = "Game/Main.staractor";
    config.moduleSettings["quality"] = "high";
    config.projectModuleSettings["Networking.ServerAddress"] = "star://host:7777#key";
    config.projectModuleSettings["Mod.v2.On"] = "1";

    PackagedGameConfig loaded;
    REQUIRE(PackagedGameConfig::LoadFromText(config.ToText(), loaded));
    CHECK(loaded.name == "My Game");
    CHECK(loaded.renderScale == 0.75f);
    CHECK(loaded.defaultMap == "Maps/Start.starmap");
    CHECK(loaded.gameVersion == "2.1.0-beta");
    CHECK(loaded.gameActorClass == "Game/Main.staractor");
    CHECK(loaded.moduleSettings.size() == 1 && loaded.moduleSettings["quality"] == "high");
    CHECK(loaded.projectModuleSettings.size() == 2);
    CHECK(loaded.projectModuleSettings["Networking.ServerAddress"] == "star://host:7777#key");
    CHECK(loaded.projectModuleSettings["Mod.v2.On"] == "1");
}

TEST(project_module_settings_do_not_mix_with_technique_settings) {
    PackagedGameConfig loaded;
    REQUIRE(PackagedGameConfig::LoadFromText("module.a=1\nsetting.M.b=2\nCRLF=ok\r\nsetting.M.c=3\r\n", loaded));
    CHECK(loaded.moduleSettings.size() == 1 && loaded.moduleSettings.count("a") == 1);
    CHECK(loaded.projectModuleSettings.size() == 2);
    CHECK(loaded.projectModuleSettings["M.c"] == "3");
}

TEST(a_file_with_too_many_settings_is_capped) {
    std::string text;
    for (int i = 0; i < 20000; i++) text += "setting.M.k" + std::to_string(i) + "=v\n";
    PackagedGameConfig loaded;
    REQUIRE(PackagedGameConfig::LoadFromText(text, loaded));
    CHECK(loaded.projectModuleSettings.size() == 64 * 256);
}

TEST_MAIN()
