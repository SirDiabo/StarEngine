#include "TestHelper.h"
#include "Modules/Starscript/StarscriptModuleBuiltins.h"
#include <string>

namespace {

using namespace Starscript;

Value Answer(Runtime&, std::vector<Value>&) { return Value(); }
Value Other(Runtime&, std::vector<Value>&) { return Value(); }

BuiltinDef Def(const char* name, BuiltinFn fn = Answer) {
    BuiltinDef def{ name, {}, 0, SType(), RetRule::Fixed, false, fn };
    return def;
}

bool Never(const std::string&) { return false; }

}

TEST(a_registered_function_can_be_found_with_its_own_copy_of_the_name) {
    ModuleBuiltinRegistry registry;
    std::string error;
    {
        std::string temporary = "net_is_host";
        REQUIRE(registry.Register("Networking", { Def(temporary.c_str()) }, Never, error));
        temporary.assign("zzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzzz");
    }
    const BuiltinDef* found = registry.Find("net_is_host");
    REQUIRE(found != nullptr);
    CHECK(std::string(found->name) == "net_is_host");
    CHECK(found->fn == Answer);
    CHECK(registry.Find("missing") == nullptr);
    std::vector<const BuiltinDef*> all;
    registry.Collect(all);
    CHECK(all.size() == 1);
}

TEST(names_that_are_not_identifiers_are_refused) {
    ModuleBuiltinRegistry registry;
    std::string error;
    for (const char* bad : { "", "1abc", "a b", "a-b", "a.b", "a(", "caf\xC3\xA9" }) {
        CHECK_MSG(!registry.Register("M", { Def(bad) }, Never, error), bad);
        CHECK(!error.empty());
    }
    CHECK(!registry.Register("M", { Def(std::string(65, 'a').c_str()) }, Never, error));
    CHECK(registry.Register("M", { Def(std::string(64, 'a').c_str()), Def("_ok1") }, Never, error));
}

TEST(malformed_definitions_are_refused) {
    ModuleBuiltinRegistry registry;
    std::string error;
    CHECK(!registry.Register("", { Def("a") }, Never, error));
    CHECK(!registry.Register("M", { Def("a", nullptr) }, Never, error));
    BuiltinDef tooManyRequired = Def("b");
    tooManyRequired.minArgs = 1;
    CHECK(!registry.Register("M", { tooManyRequired }, Never, error));
    BuiltinDef tooManyParams = Def("c");
    tooManyParams.params.assign(17, SType());
    tooManyParams.minArgs = 0;
    CHECK(!registry.Register("M", { tooManyParams }, Never, error));
    std::vector<const BuiltinDef*> all;
    registry.Collect(all);
    CHECK(all.empty());
}

TEST(reserved_and_duplicate_names_are_refused_and_nothing_is_half_registered) {
    ModuleBuiltinRegistry registry;
    std::string error;
    auto reserved = [](const std::string& name) { return name == "print"; };
    CHECK(!registry.Register("M", { Def("fine"), Def("print") }, reserved, error));
    CHECK(registry.Find("fine") == nullptr);
    CHECK(!registry.Register("M", { Def("x"), Def("x") }, Never, error));
    CHECK(registry.Find("x") == nullptr);
    REQUIRE(registry.Register("M", { Def("shared") }, Never, error));
    CHECK(!registry.Register("Other", { Def("shared", Other) }, Never, error));
    CHECK(registry.Find("shared")->fn == Answer);
}

TEST(pointers_stay_valid_while_more_functions_are_registered) {
    ModuleBuiltinRegistry registry;
    std::string error;
    REQUIRE(registry.Register("M", { Def("first") }, Never, error));
    const BuiltinDef* first = registry.Find("first");
    for (int i = 0; i < 2000; i++) {
        const std::string name = "f" + std::to_string(i);
        REQUIRE(registry.Register("M", { Def(name.c_str()) }, Never, error));
    }
    CHECK(registry.Find("first") == first);
    CHECK(std::string(first->name) == "first");
}

TEST(unregistering_a_module_hides_its_functions_but_keeps_old_pointers_readable) {
    ModuleBuiltinRegistry registry;
    std::string error;
    REQUIRE(registry.Register("A", { Def("one"), Def("two") }, Never, error));
    REQUIRE(registry.Register("B", { Def("three") }, Never, error));
    const BuiltinDef* one = registry.Find("one");
    registry.Unregister("A");
    CHECK(registry.Find("one") == nullptr);
    CHECK(registry.Find("three") != nullptr);
    CHECK(std::string(one->name) == "one");
    std::vector<const BuiltinDef*> all;
    registry.Collect(all);
    CHECK(all.size() == 1);
    CHECK(registry.Register("B", { Def("one", Other) }, Never, error));
    CHECK(registry.Find("one")->fn == Other);
}

TEST_MAIN()
