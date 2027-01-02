#include "TestHelper.h"
#include "Core/ScriptApi.h"

using namespace ScriptApi;

namespace {

Function Make(const char* node, const char* script) {
    Function function;
    function.names = { node, script };
    function.call = [](const Call&) { return Result{}; };
    return function;
}

Library Fixture(const char* moduleName) {
    Function plain = Make("Fixture_Do", "fixture_do");
    Function hidden = Make("Fixture_Peek", "fixture_peek");
    hidden.surfaces = { { "Alpha", Take::Hide, "not needed" } };
    Function replaced = Make("Fixture_Own", "fixture_own");
    replaced.surfaces = { { "Alpha", Take::Replace, "has its own" } };
    Event event;
    event.names = { "On_Fixture", "OnFixture" };
    return { moduleName, "Fixtures", {}, { plain, hidden, replaced }, { event } };
}

bool Refused(Library library) {
    Registry registry;
    std::string error;
    return !registry.Register(library, error) && !error.empty() && registry.Libraries().empty();
}

}

TEST(entries_an_interface_did_not_bind_are_reported_as_missing) {
    Registry registry;
    std::string error;
    REQUIRE(registry.Register(Fixture("Fixture"), error));
    CHECK(registry.Missing("Alpha").size() == (size_t)3);
    registry.MarkBound("Alpha", "fixture_do");
    registry.MarkBound("Alpha", "OnFixture");
    REQUIRE(registry.Missing("Alpha").size() == 1);
    CHECK_EQ_STR(registry.Missing("Alpha")[0], "fixture_own");
    registry.MarkBound("Alpha", "fixture_own");
    CHECK(registry.Missing("Alpha").empty());
    CHECK(registry.Missing("Beta").size() == (size_t)4);
}

TEST(an_interface_that_starts_late_still_receives_every_library) {
    Registry registry;
    std::string error;
    REQUIRE(registry.Register(Fixture("Fixture"), error));
    int added = 0;
    int removed = 0;
    Listener listener;
    listener.added = [&](const Library&) { added++; };
    listener.removed = [&](const Library&) { removed++; };
    registry.Listen("Alpha", listener);
    registry.Listen("Alpha", listener);
    CHECK(added == 1);
    registry.Unregister("Fixture");
    CHECK(removed == 1);
    CHECK(!registry.FindByScript("fixture_do"));
    REQUIRE(registry.Register(Fixture("Fixture"), error));
    CHECK(added == 2);
    CHECK(registry.FindByScript("fixture_do"));
}

TEST(entries_keep_their_address_while_more_modules_register) {
    Registry registry;
    std::string error;
    REQUIRE(registry.Register(Fixture("Fixture"), error));
    const Function* first = registry.FindByScript("fixture_do");
    for (int i = 0; i < 40; i++) {
        const std::string name = "extra_" + std::to_string(i);
        Library library{ name, "Fixtures", {}, { Make(name.c_str(), name.c_str()) }, {} };
        REQUIRE(registry.Register(library, error));
    }
    CHECK(registry.FindByScript("fixture_do") == first);
}

TEST(a_bad_library_is_refused_as_a_whole) {
    Library duplicate = Fixture("Fixture");
    duplicate.functions.push_back(Make("Other", "fixture_do"));
    CHECK(Refused(duplicate));

    Library badName = Fixture("Fixture");
    badName.functions.push_back(Make("Bad Name", "bad name"));
    CHECK(Refused(badName));

    Library noCall = Fixture("Fixture");
    noCall.functions[0].call = nullptr;
    CHECK(Refused(noCall));

    Library noChannel = Fixture("Fixture");
    noChannel.functions[0].flow = Flow::Latent;
    CHECK(Refused(noChannel));

    Library mixed = Fixture("Fixture");
    mixed.functions[0].flow = mixed.functions[1].flow = Flow::Latent;
    mixed.functions[0].channel = mixed.functions[1].channel = "Fixture.Wait";
    mixed.functions[1].completion = { { "Code", { SigKind::String } } };
    CHECK(Refused(mixed));

    CHECK(Refused(Fixture("")));
}

TEST(events_and_results_reach_only_the_interfaces_that_take_them) {
    Registry registry;
    std::string error;
    Library library = Fixture("Fixture");
    library.events[0].surfaces = { { "Beta", Take::Hide, "not needed" } };
    REQUIRE(registry.Register(library, error));
    std::string seen;
    Listener alpha;
    alpha.event = [&](Actor*, Widget*, const Event&, const std::vector<Value>&) { seen += "a"; };
    alpha.completed = [&](const std::string& channel, const std::string&, const std::vector<Value>& values) {
        seen += channel + values.at(0).Text();
    };
    Listener beta;
    beta.event = [&](Actor*, Widget*, const Event&, const std::vector<Value>&) { seen += "b"; };
    registry.Listen("Alpha", alpha);
    registry.Listen("Beta", beta);
    registry.Emit(nullptr, nullptr, "OnFixture", {});
    registry.Emit(nullptr, nullptr, "OnUnknown", {});
    registry.Complete("Fixture.Wait", "", { Value::Int(7) });
    CHECK_EQ_STR(seen, "aFixture.Wait7");
}

TEST(values_turn_into_the_text_scripts_read) {
    CHECK_EQ_STR(Value::Bool(true).Text(), "true");
    CHECK_EQ_STR(Value::Int(-4).Text(), "-4");
    CHECK_EQ_STR(Value::Array(SigKind::String, { Value::String("a\"b"), Value::String("c") }).Text(), "[\"a\\\"b\",\"c\"]");
    CHECK_EQ_STR(Value::Array(SigKind::String, {}).Text(), "[]");
    CHECK(Value::FromText(SigKind::Int, "12").i == 12LL);
    CHECK(Value::FromText(SigKind::Bool, "true").b);
    CHECK(!Value::FromText(SigKind::Bool, "").b);
}

TEST_MAIN()
