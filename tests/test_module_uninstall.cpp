#include "TestHelper.h"
#include "TestFiles.h"
#include "Core/ModuleUninstall.h"
#include <algorithm>

namespace fs = std::filesystem;
using test::TempDir;
using test::WriteText;

namespace {

fs::path MakeModule(const fs::path& modulesRoot, const std::string& name) {
    const fs::path dir = modulesRoot / name;
    WriteText(dir / (name + ".starmodule"), "name=" + name + "\n");
    WriteText(dir / "Source.cpp", "x");
    WriteText(dir / "external" / "dep" / "file.c", "y");
    return dir;
}

bool RunRemove(const fs::path& dir, const fs::path& root, const std::vector<fs::path>& builds = {}) {
    std::string error;
    std::vector<std::string> warnings;
    return ModuleUninstall::Remove(dir, { "", root.string() }, builds, error, warnings);
}

constexpr fs::perms kAllWrite = fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write;

void SetReadOnly(const fs::path& file) {
    std::error_code ec;
    fs::permissions(file, kAllWrite, fs::perm_options::remove, ec);
}

bool IsReadOnly(const fs::path& file) {
    std::error_code ec;
    return (fs::status(file, ec).permissions() & kAllWrite) == fs::perms::none;
}

bool TryLinkDirectory(const fs::path& target, const fs::path& link) {
    std::error_code ec;
    fs::create_directory_symlink(target, link, ec);
    return !ec;
}

bool Contains(const std::vector<fs::path>& list, const fs::path& wanted) {
    std::error_code ec;
    return std::any_of(list.begin(), list.end(), [&](const fs::path& p) { return fs::equivalent(p, wanted, ec); });
}

}

TEST(RemovesModuleFolderAndItsBuildOutput) {
    TempDir temp;
    const fs::path modules = temp.Path("Project/Modules");
    const fs::path module = MakeModule(modules, "Net");
    MakeModule(modules, "Other");
    const fs::path editorBuild = temp.Path("editor");
    const fs::path outerBuild = temp.Path("outer");
    for (const fs::path& build : { editorBuild, outerBuild }) {
        WriteText(build / "modules" / "Net" / "a.obj", "1");
        WriteText(build / "modules" / "Other" / "b.obj", "1");
    }

    CHECK(RunRemove(module, modules, { editorBuild, outerBuild, temp.Path("missing") }));
    CHECK(!fs::exists(module));
    CHECK(fs::exists(modules / "Other" / "Other.starmodule"));
    for (const fs::path& build : { editorBuild, outerBuild }) {
        CHECK(!fs::exists(build / "modules" / "Net"));
        CHECK(fs::exists(build / "modules" / "Other" / "b.obj"));
    }
}

TEST(RemovesReadOnlyFiles) {
    TempDir temp;
    const fs::path modules = temp.Path("Modules");
    const fs::path module = MakeModule(modules, "Net");
    const fs::path object = module / ".git" / "objects" / "pack";
    WriteText(object, "z");
    SetReadOnly(object);
    CHECK(IsReadOnly(object));

    CHECK(RunRemove(module, modules));
    CHECK(!fs::exists(module));
}

TEST(RefusesFoldersThatAreNotAnInstalledModule) {
    TempDir temp;
    const fs::path modules = temp.Path("Project/Modules");
    const fs::path module = MakeModule(modules, "Net");
    const fs::path builtIn = MakeModule(temp.Path("engine/src/Modules"), "Stargraph");
    const fs::path nested = MakeModule(module / "inner", "Deep");
    WriteText(modules / "NoManifest" / "keep.txt", "k");
    WriteText(modules / "stray.starmodule", "name=stray\n");

    CHECK(!RunRemove(builtIn, modules));
    CHECK(!RunRemove(nested, modules));
    CHECK(!RunRemove(modules, modules));
    CHECK(!RunRemove(modules / "Net" / "..", modules));
    CHECK(!RunRemove(temp.Path("Project"), modules));
    CHECK(!RunRemove(modules / "NoManifest", modules));
    CHECK(!RunRemove(modules / "stray.starmodule", modules));
    CHECK(!RunRemove(modules / "Absent", modules));
    CHECK(!RunRemove(fs::path(), modules));
    CHECK(fs::exists(builtIn / "Source.cpp"));
    CHECK(fs::exists(nested / "Source.cpp"));
    CHECK(fs::exists(module / "Source.cpp"));
    CHECK(fs::exists(modules / "NoManifest" / "keep.txt"));
    CHECK(fs::exists(modules / "stray.starmodule"));
}

TEST(LeavesLinkedModuleFoldersAlone) {
    TempDir temp;
    const fs::path modules = temp.Path("Modules");
    const fs::path outside = MakeModule(temp.Path("repos"), "Repo");
    const fs::path sibling = MakeModule(modules, "Real");
    if (!TryLinkDirectory(outside, modules / "Linked")) return;
    if (!TryLinkDirectory(sibling, modules / "Alias")) return;

    CHECK(!RunRemove(modules / "Linked", modules));
    CHECK(!RunRemove(modules / "Alias", modules));
    CHECK(fs::exists(outside / "Source.cpp"));
    CHECK(fs::exists(sibling / "Source.cpp"));
}

TEST(DoesNotFollowLinksOutOfTheModuleOrBuildFolder) {
    TempDir temp;
    const fs::path modules = temp.Path("Modules");
    const fs::path module = MakeModule(modules, "Net");
    const fs::path precious = temp.Path("precious");
    WriteText(precious / "save.txt", "s");
    SetReadOnly(precious / "save.txt");
    const fs::path build = temp.Path("build");
    std::error_code ec;
    fs::create_directories(build / "modules", ec);
    if (!TryLinkDirectory(precious, module / "link")) return;
    if (!TryLinkDirectory(precious, build / "modules" / "Net")) return;

    CHECK(RunRemove(module, modules, { build }));
    CHECK(!fs::exists(module));
    CHECK(fs::exists(precious / "save.txt"));
    CHECK(IsReadOnly(precious / "save.txt"));
    fs::permissions(precious / "save.txt", fs::perms::owner_write, fs::perm_options::add, ec);
}

TEST(FindsTheOuterBuildFolderOfThisEngineOnly) {
    TempDir temp;
    const fs::path engine = temp.Path("engine");
    std::error_code ec;
    fs::create_directories(engine, ec);
    const fs::path build = engine / "build";
    const fs::path exe = build / "Release" / "StarEngine";
    const fs::path editorBuild = build / "Release" / "Binaries" / "Build";
    WriteText(exe, "exe");
    WriteText(build / "CMakeCache.txt", "CMAKE_HOME_DIRECTORY:INTERNAL=" + engine.generic_string() + "\n");

    std::vector<fs::path> found = ModuleUninstall::FindBuildDirectories(exe, editorBuild, engine);
    CHECK(found.size() == 2);
    CHECK(!found.empty() && found[0] == editorBuild);
    CHECK(Contains(found, build));

    WriteText(build / "CMakeCache.txt", "CMAKE_HOME_DIRECTORY:INTERNAL=" + temp.Path("elsewhere").generic_string() + "\n");
    found = ModuleUninstall::FindBuildDirectories(exe, editorBuild, engine);
    CHECK(found.size() == 1);
}

TEST(RebuildStaysPendingUntilTheExecutableIsNewer) {
    TempDir temp;
    const fs::path build = temp.Path("Binaries/Build");
    const fs::path exe = temp.Path("StarEngine");
    WriteText(exe, "exe");
    CHECK(!ModuleUninstall::IsRebuildPending(build, exe));
    CHECK(ModuleUninstall::MarkRebuildPending(build));

    std::error_code ec;
    const auto now = fs::file_time_type::clock::now();
    fs::last_write_time(exe, now - std::chrono::hours(1), ec);
    CHECK(ModuleUninstall::IsRebuildPending(build, exe));
    fs::last_write_time(exe, now + std::chrono::hours(1), ec);
    CHECK(!ModuleUninstall::IsRebuildPending(build, exe));

    fs::last_write_time(exe, now - std::chrono::hours(1), ec);
    ModuleUninstall::ClearRebuildPending(build);
    CHECK(!ModuleUninstall::IsRebuildPending(build, exe));
}

TEST_MAIN()
