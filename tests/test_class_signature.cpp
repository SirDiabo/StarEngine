#include "TestHelper.h"
#include "Core/ClassSignature.h"

TEST(types_compare_and_print) {
    SigType a;
    a.kind = SigKind::Int;
    SigType b = a;
    CHECK(a == b);
    b.isArray = true;
    CHECK(a != b);
    CHECK(a.ToText() == "Int");
    CHECK(b.ToText() == "Array<Int>");

    SigType object;
    object.kind = SigKind::Object;
    CHECK(object.ToText() == "Object");
    object.objectKind = "Actor";
    CHECK(object.ToText() == "Object<Actor>");
    SigType other = object;
    other.objectKind = "Networking/Session.staractor";
    CHECK(object != other);
    object.isArray = true;
    CHECK(object.ToText() == "Array<Object<Actor>>");

    SigType none;
    CHECK(none.ToText() == "Void");
}

TEST(members_are_found_by_name) {
    ClassSignature signature;
    signature.variables.push_back({ "Health", { SigKind::Int, false, "" }, ReplicationMode::Replicated, true, "100", {} });
    signature.functions.push_back({ "Heal", { { "Amount", { SigKind::Float, false, "" } } }, { { "Result", { SigKind::Bool, false, "" } } }, false });
    signature.events.push_back({ "Hit", { { "Damage", { SigKind::Int, false, "" } } }, ReplicationMode::RunOnServer, true });

    REQUIRE(signature.FindVariable("Health") != nullptr);
    CHECK(signature.FindVariable("Health")->exposeOnSpawn);
    CHECK(signature.FindVariable("health") == nullptr);
    CHECK(signature.FindVariable("Missing") == nullptr);
    REQUIRE(signature.FindFunction("Heal") != nullptr);
    CHECK(signature.FindFunction("Heal")->params.size() == 1 && signature.FindFunction("Heal")->returns.size() == 1);
    CHECK(signature.FindFunction("Hit") == nullptr);
    REQUIRE(signature.FindEvent("Hit") != nullptr);
    CHECK(signature.FindEvent("Hit")->unreliable && signature.FindEvent("Hit")->replication == ReplicationMode::RunOnServer);
    CHECK(signature.FindEvent("Heal") == nullptr);

    ClassSignature empty;
    CHECK(empty.FindVariable("Health") == nullptr && empty.FindFunction("Heal") == nullptr && empty.FindEvent("Hit") == nullptr);
}

TEST_MAIN()
