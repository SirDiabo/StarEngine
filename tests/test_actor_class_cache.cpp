#include "TestHelper.h"
#include "Runtime/ActorClassCache.h"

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

TEST_MAIN()
