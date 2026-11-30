#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/PackageBundle.h"
#include "Core/IconBuilder.h"

TEST(external_pak_candidates_plain_and_bundle) {
    std::vector<std::string> plain = PackageBundle::ExternalPakCandidates("/home/me/game/MyGame");
    REQUIRE(plain.size() == 1);
    CHECK(plain[0].find("content.starpak") != std::string::npos);
    CHECK(plain[0].find("Resources") == std::string::npos);

    std::vector<std::string> bundle = PackageBundle::ExternalPakCandidates("/Users/me/MyGame.app/Contents/MacOS/MyGame");
    REQUIRE(bundle.size() == 2);
    CHECK(bundle[0].find("Resources") != std::string::npos);
    CHECK(bundle[0].find("content.starpak") != std::string::npos);
    CHECK(bundle[1].find("MacOS") != std::string::npos);

    CHECK(PackageBundle::ExternalPakCandidates("").empty());
}

TEST(sanitize_name_is_file_safe) {
    CHECK_EQ_STR(PackageBundle::SanitizeName("My Game"), "My Game");
    CHECK_EQ_STR(PackageBundle::SanitizeName("a/b\\c:d"), "a_b_c_d");
    CHECK_EQ_STR(PackageBundle::SanitizeName("../evil"), "_evil");
    CHECK_EQ_STR(PackageBundle::SanitizeName("  .. "), "Game");
    CHECK_EQ_STR(PackageBundle::SanitizeName(""), "Game");
    CHECK_EQ_STR(PackageBundle::SanitizeName("name."), "name");
    CHECK(PackageBundle::SanitizeName("x/../../y").find('/') == std::string::npos);
}

TEST(bundle_identifier_is_reverse_dns_safe) {
    CHECK_EQ_STR(PackageBundle::BundleIdentifier("My Game!"), "io.starengine.game.my-game");
    CHECK_EQ_STR(PackageBundle::BundleIdentifier("Super StarEngine Demo"), "io.starengine.game.super-starengine-demo");
    CHECK_EQ_STR(PackageBundle::BundleIdentifier("???"), "io.starengine.game.game");
    CHECK_EQ_STR(PackageBundle::BundleIdentifier(""), "io.starengine.game.game");
}

TEST(xml_escape_covers_markup_characters) {
    CHECK_EQ_STR(PackageBundle::XmlEscape("a&b<c>\"d\"'e'"), "a&amp;b&lt;c&gt;&quot;d&quot;&apos;e&apos;");
    CHECK_EQ_STR(PackageBundle::XmlEscape(std::string("a\x01" "b")), "ab");
}

TEST(info_plist_has_required_keys_and_escapes) {
    PackageBundle::PlistInfo info;
    info.name = "Tom & Jerry <3";
    info.identifier = "io.starengine.game.tom-jerry";
    info.executable = "Tom & Jerry <3";
    info.version = "2.5";
    info.buildNumber = "42";
    std::string plist = PackageBundle::BuildInfoPlist(info);

    CHECK(plist.find("<key>CFBundleExecutable</key><string>Tom &amp; Jerry &lt;3</string>") != std::string::npos);
    CHECK(plist.find("<key>CFBundleIdentifier</key><string>io.starengine.game.tom-jerry</string>") != std::string::npos);
    CHECK(plist.find("<key>CFBundleShortVersionString</key><string>2.5</string>") != std::string::npos);
    CHECK(plist.find("<key>CFBundleVersion</key><string>42</string>") != std::string::npos);
    CHECK(plist.find("<key>CFBundlePackageType</key><string>APPL</string>") != std::string::npos);
    CHECK(plist.find("<key>NSHighResolutionCapable</key><true/>") != std::string::npos);
    CHECK(plist.find("CFBundleIconFile") == std::string::npos);
    CHECK(plist.find("Tom & Jerry") == std::string::npos);

    info.iconFile = "Icon";
    CHECK(PackageBundle::BuildInfoPlist(info).find("<key>CFBundleIconFile</key><string>Icon</string>") != std::string::npos);
}

TEST(assemble_bundle_layout) {
    test::TempDir dir;
    REQUIRE(test::WriteText(dir.Path("build/StarEngineGame"), "fake executable"));
    REQUIRE(test::WriteText(dir.Path("build/content.starpak"), "fake pak"));

    PackageBundle::BundleInput input;
    input.outputDir = dir.Str("out");
    input.name = "My Game";
    input.exePath = dir.Str("build/StarEngineGame");
    input.pakPath = dir.Str("build/content.starpak");
    input.icns = { 'i', 'c', 'n', 's', 0, 0, 0, 8 };
    input.version = "1.2";

    PackageBundle::BundleResult result = PackageBundle::AssembleMacBundle(input);
    REQUIRE(result.success);

    const test::fs::path app = dir.Path("out/My Game.app");
    CHECK(test::fs::equivalent(result.bundlePath, app));
    CHECK(test::fs::exists(app / "Contents" / "MacOS" / "My Game"));
    CHECK(test::fs::equivalent(result.executablePath, app / "Contents" / "MacOS" / "My Game"));
    CHECK(test::ReadText(app / "Contents" / "MacOS" / "My Game") == "fake executable");
    CHECK(test::ReadText(app / "Contents" / "Resources" / "content.starpak") == "fake pak");
    CHECK(test::fs::exists(app / "Contents" / "Resources" / "My Game.icns"));
    CHECK(!test::fs::exists(dir.Path("build/StarEngineGame")));

    std::string plist = test::ReadText(app / "Contents" / "Info.plist");
    CHECK(plist.find("<key>CFBundleExecutable</key><string>My Game</string>") != std::string::npos);
    CHECK(plist.find("<key>CFBundleIconFile</key><string>My Game</string>") != std::string::npos);
    CHECK(plist.find("<string>1.2</string>") != std::string::npos);

#if !defined(_WIN32)
    CHECK((test::fs::status(app / "Contents" / "MacOS" / "My Game").permissions() & test::fs::perms::owner_exec) != test::fs::perms::none);
#endif

    std::vector<std::string> candidates = PackageBundle::ExternalPakCandidates(result.executablePath);
    REQUIRE(candidates.size() == 2);
    CHECK(test::fs::equivalent(candidates[0], app / "Contents" / "Resources" / "content.starpak"));
}

TEST(assemble_bundle_replaces_old_bundle_and_skips_icon) {
    test::TempDir dir;
    REQUIRE(test::WriteText(dir.Path("out/Game.app/Contents/Resources/stale.txt"), "old"));
    REQUIRE(test::WriteText(dir.Path("exe"), "exe"));
    REQUIRE(test::WriteText(dir.Path("pak"), "pak"));

    PackageBundle::BundleInput input;
    input.outputDir = dir.Str("out");
    input.name = "Game";
    input.exePath = dir.Str("exe");
    input.pakPath = dir.Str("pak");

    PackageBundle::BundleResult result = PackageBundle::AssembleMacBundle(input);
    REQUIRE(result.success);
    CHECK(!test::fs::exists(dir.Path("out/Game.app/Contents/Resources/stale.txt")));
    CHECK(!test::fs::exists(dir.Path("out/Game.app/Contents/Resources/Game.icns")));
    CHECK(test::ReadText(dir.Path("out/Game.app/Contents/Info.plist")).find("CFBundleIconFile") == std::string::npos);
}

TEST(assemble_bundle_name_cannot_escape_output_folder) {
    test::TempDir dir;
    REQUIRE(test::WriteText(dir.Path("exe"), "exe"));
    REQUIRE(test::WriteText(dir.Path("pak"), "pak"));

    PackageBundle::BundleInput input;
    input.outputDir = dir.Str("out");
    input.name = "../../escaped";
    input.exePath = dir.Str("exe");
    input.pakPath = dir.Str("pak");

    PackageBundle::BundleResult result = PackageBundle::AssembleMacBundle(input);
    REQUIRE(result.success);
    CHECK(test::fs::path(result.bundlePath).parent_path() == dir.Path("out"));
    CHECK(test::fs::path(result.bundlePath).extension() == ".app");
    CHECK(!test::fs::exists(dir.Path("escaped.app")));
}

TEST(assemble_bundle_reports_missing_inputs) {
    test::TempDir dir;
    REQUIRE(test::WriteText(dir.Path("pak"), "pak"));

    PackageBundle::BundleInput input;
    input.outputDir = dir.Str("out");
    input.name = "Game";
    input.exePath = dir.Str("missing_exe");
    input.pakPath = dir.Str("pak");
    CHECK(!PackageBundle::AssembleMacBundle(input).success);

    REQUIRE(test::WriteText(dir.Path("exe"), "exe"));
    input.exePath = dir.Str("exe");
    input.pakPath = dir.Str("missing_pak");
    PackageBundle::BundleResult result = PackageBundle::AssembleMacBundle(input);
    CHECK(!result.success);
    CHECK(!result.error.empty());
    CHECK(!test::fs::exists(dir.Path("out/Game.app/Contents/MacOS/Game")));

    input.outputDir.clear();
    CHECK(!PackageBundle::AssembleMacBundle(input).success);
}

TEST(icns_container_layout) {
    std::vector<std::vector<uint8_t>> pngs = {
        std::vector<uint8_t>(10, 1), std::vector<uint8_t>(20, 2), std::vector<uint8_t>(30, 3), std::vector<uint8_t>(40, 4)
    };
    std::vector<int> sizes = { 16, 24, 32, 256 };
    std::vector<uint8_t> icns = IconBuilder::AssembleIcns(pngs, sizes);
    REQUIRE(!icns.empty());

    CHECK(std::string(icns.begin(), icns.begin() + 4) == "icns");
    auto be32 = [&](size_t at) { return ((uint32_t)icns[at] << 24) | ((uint32_t)icns[at + 1] << 16) | ((uint32_t)icns[at + 2] << 8) | (uint32_t)icns[at + 3]; };
    CHECK(be32(4) == icns.size());
    CHECK(icns.size() == 8 + (8 + 10) + (8 + 30) + (8 + 40));

    size_t at = 8;
    CHECK(std::string(icns.begin() + at, icns.begin() + at + 4) == "icp4");
    CHECK(be32(at + 4) == 18);
    at += 18;
    CHECK(std::string(icns.begin() + at, icns.begin() + at + 4) == "icp5");
    CHECK(be32(at + 4) == 38);
    at += 38;
    CHECK(std::string(icns.begin() + at, icns.begin() + at + 4) == "ic08");
    CHECK(be32(at + 4) == 48);
    CHECK(icns[at + 8] == 4);

    CHECK(IconBuilder::AssembleIcns({}, {}).empty());
    CHECK(IconBuilder::AssembleIcns({ std::vector<uint8_t>(5, 1) }, { 24 }).empty());
}

TEST_MAIN()
