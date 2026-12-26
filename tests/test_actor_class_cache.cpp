#include "TestHelper.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/EngineClasses.h"
#include "Core/ObjectKindRegistry.h"

namespace {

std::unique_ptr<ActorAssetData> MakeClass(const std::string& name) {
    auto data = std::make_unique<ActorAssetData>();
    data->assetName = name;
    return data;
}

struct Guard {
    ~Guard() {
        ActorClassCache::Get().Clear();
        for (const std::string& path : ActorClassCache::Get().GetVirtualPaths()) ActorClassCache::Get().UnregisterVirtual(path);
    }
};

}

TEST(a_virtual_class_is_found_without_a_file) {
    Guard guard;
    ActorClassCache& cache = ActorClassCache::Get();
    CHECK(cache.GetOrLoad("Networking/Session.staractor") == nullptr);
    CHECK(cache.RegisterVirtual("Networking/Session.staractor", MakeClass("Session")));
    const ActorAssetData* found = cache.GetOrLoad("Networking/Session.staractor");
    REQUIRE(found != nullptr);
    CHECK(found->assetName == "Session");
    CHECK(cache.IsVirtual("Networking/Session.staractor"));
    CHECK(cache.GetOrLoad("Networking/Session.staractor") == found);
}

TEST(virtual_classes_survive_invalidate_and_clear) {
    Guard guard;
    ActorClassCache& cache = ActorClassCache::Get();
    REQUIRE(cache.RegisterVirtual("Networking/Session.staractor", MakeClass("Session")));
    cache.Invalidate("Networking/Session.staractor");
    CHECK(cache.GetOrLoad("Networking/Session.staractor") != nullptr);
    cache.Clear();
    CHECK(cache.GetOrLoad("Networking/Session.staractor") != nullptr);
    CHECK(cache.GetVirtualPaths().size() == 1);
}

TEST(registration_is_checked_and_reversible) {
    Guard guard;
    ActorClassCache& cache = ActorClassCache::Get();
    CHECK(!cache.RegisterVirtual("", MakeClass("Empty")));
    CHECK(!cache.RegisterVirtual("Networking/Null.staractor", nullptr));
    CHECK(cache.RegisterVirtual("Networking/Session.staractor", MakeClass("First")));
    CHECK(!cache.RegisterVirtual("Networking/Session.staractor", MakeClass("Second")));
    CHECK(cache.GetOrLoad("Networking/Session.staractor")->assetName == "First");
    cache.UnregisterVirtual("Networking/Session.staractor");
    CHECK(!cache.IsVirtual("Networking/Session.staractor"));
    CHECK(cache.GetOrLoad("Networking/Session.staractor") == nullptr);
    CHECK(cache.GetVirtualPaths().empty());
}

TEST(engine_base_follows_the_chain_to_its_root) {
    Guard guard;
    ActorClassCache& cache = ActorClassCache::Get();
    auto game = MakeClass("Game");
    game->parentClass = EngineClasses::GameActor;
    REQUIRE(cache.RegisterVirtual("Test/Game.staractor", std::move(game)));
    auto child = MakeClass("Child");
    child->parentClass = "Test/Game.staractor";
    REQUIRE(cache.RegisterVirtual("Test/Child.staractor", std::move(child)));
    REQUIRE(cache.RegisterVirtual("Test/Plain.staractor", MakeClass("Plain")));
    CHECK(cache.EngineBaseOf("GameActor") == "Game");
    CHECK(cache.EngineBaseOf("Game") == "Game");
    CHECK(cache.EngineBaseOf("Test/Child.staractor") == "Game");
    CHECK(cache.EngineBaseOf("Test/Plain.staractor") == "Actor");
    CHECK(cache.EngineBaseOf("Test/Missing.staractor") == "Actor");
    CHECK(ObjectKindRegistry::Get().IsCompatible("Test/Child.staractor", "Game"));
    CHECK(!ObjectKindRegistry::Get().IsCompatible("Test/Child.staractor", "Actor"));
    CHECK(!ObjectKindRegistry::Get().IsCompatible("Test/Plain.staractor", "Game"));
}

TEST(a_project_class_reference_must_stay_inside_the_content_folder) {
    CHECK(EngineClasses::IsProjectClassRef("Game/Main.staractor"));
    CHECK(!EngineClasses::IsProjectClassRef(""));
    CHECK(!EngineClasses::IsProjectClassRef("GameActor"));
    CHECK(!EngineClasses::IsProjectClassRef("../Outside.staractor"));
    CHECK(!EngineClasses::IsProjectClassRef("/etc/Main.staractor"));
    CHECK(!EngineClasses::IsProjectClassRef("Game\nname=x.staractor"));
}

TEST_MAIN()
