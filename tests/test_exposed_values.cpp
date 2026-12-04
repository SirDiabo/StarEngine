#include "TestHelper.h"
#include "Core/ExposedValueText.h"
#include "Runtime/ActorOverrides.h"
#include "Runtime/StarMap.h"

TEST(bool_text_round_trips) {
    CHECK(ExposedValueText::ParseBool("true"));
    CHECK(ExposedValueText::ParseBool("1"));
    CHECK(!ExposedValueText::ParseBool("false"));
    CHECK(!ExposedValueText::ParseBool(""));
    CHECK_EQ_STR(ExposedValueText::FormatBool(true), "true");
    CHECK_EQ_STR(ExposedValueText::FormatBool(false), "false");
}

TEST(float_and_int_text_round_trip) {
    CHECK(ExposedValueText::ParseFloat("2.5") == 2.5f);
    CHECK(ExposedValueText::ParseFloat("") == 0.0f);
    CHECK(ExposedValueText::ParseFloat(ExposedValueText::FormatFloat(-0.125f)) == -0.125f);
    CHECK(ExposedValueText::ParseFloat(ExposedValueText::FormatFloat(1234.5678f)) == 1234.5678f);
    CHECK_EQ_STR(ExposedValueText::FormatInt(41.6f), "42");
    CHECK_EQ_STR(ExposedValueText::FormatInt(-3.0f), "-3");
}

TEST(vec3_text_round_trips) {
    float x = 9, y = 9, z = 9;
    ExposedValueText::ParseVec3(ExposedValueText::FormatVec3(1.5f, -2.0f, 300.25f), x, y, z);
    CHECK(x == 1.5f && y == -2.0f && z == 300.25f);
    ExposedValueText::ParseVec3("", x, y, z);
    CHECK(x == 0.0f && y == 0.0f && z == 0.0f);
    ExposedValueText::ParseVec3("1,2,3", x, y, z);
    CHECK(x == 1.0f && y == 2.0f && z == 3.0f);
}

TEST(defaults_match_each_type) {
    CHECK_EQ_STR(ExposedValueText::DefaultFor(ExposedType::Bool), "false");
    CHECK_EQ_STR(ExposedValueText::DefaultFor(ExposedType::Int), "0");
    CHECK_EQ_STR(ExposedValueText::DefaultFor(ExposedType::String), "");
    CHECK_EQ_STR(ExposedValueText::DefaultFor(ExposedType::Vec3), "0,0,0");
    CHECK_EQ_STR(ExposedValueText::DefaultFor(ExposedType::Rotator), "0,0,0");
}

TEST(setting_a_variable_to_its_default_removes_the_override) {
    ActorInstance inst;
    ActorOverrides::SetVariable(inst, "Health", "50", "100");
    REQUIRE(ActorOverrides::FindVariable(inst, "Health") != nullptr);
    CHECK_EQ_STR(ActorOverrides::FindVariable(inst, "Health")->value, "50");

    ActorOverrides::SetVariable(inst, "Health", "75", "100");
    REQUIRE(inst.variableOverrides.size() == 1);
    CHECK_EQ_STR(inst.variableOverrides[0].value, "75");

    ActorOverrides::SetVariable(inst, "Health", "100", "100");
    CHECK(inst.variableOverrides.empty());
}

TEST(array_variable_overrides_replace_the_whole_array_and_clear_at_default) {
    ActorInstance inst;
    std::vector<std::string> defaults = { "1", "2" };
    ActorOverrides::SetVariableArray(inst, "Waypoints", { "1", "2", "3" }, defaults);
    REQUIRE(ActorOverrides::FindVariable(inst, "Waypoints") != nullptr);
    CHECK(ActorOverrides::FindVariable(inst, "Waypoints")->isArray);
    CHECK(ActorOverrides::FindVariable(inst, "Waypoints")->arrayValues.size() == 3);

    ActorOverrides::SetVariableArray(inst, "Waypoints", defaults, defaults);
    CHECK(inst.variableOverrides.empty());
}

TEST(clear_variable_only_removes_the_named_one) {
    ActorInstance inst;
    ActorOverrides::SetVariable(inst, "A", "1", "0");
    ActorOverrides::SetVariable(inst, "B", "2", "0");
    ActorOverrides::ClearVariable(inst, "A");
    REQUIRE(inst.variableOverrides.size() == 1);
    CHECK_EQ_STR(inst.variableOverrides[0].name, "B");
}

TEST(variable_overrides_round_trip_through_the_map) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Enemy_1";
    inst.className = "Actor";
    inst.classAssetPath = "Content/Enemy.staractor";
    ActorOverrides::SetVariable(inst, "Health", "50", "100");
    ActorOverrides::SetVariable(inst, "Label", "has = equals", "");
    ActorOverrides::SetVariable(inst, "Spawn Offset", "1,2,3", "0,0,0");
    ActorOverrides::SetVariableArray(inst, "Waypoints", { "0,0,0", "5,0,5", "" }, { "0,0,0" });
    map.AddInstance(inst);

    StarMap reloaded;
    REQUIRE(reloaded.LoadFromString(map.SerializeToString()));
    REQUIRE(reloaded.GetInstances().size() == 1);
    const ActorInstance& loaded = reloaded.GetInstances()[0];
    REQUIRE(loaded.variableOverrides.size() == 4);

    CHECK_EQ_STR(loaded.variableOverrides[0].name, "Health");
    CHECK(!loaded.variableOverrides[0].isArray);
    CHECK_EQ_STR(loaded.variableOverrides[0].value, "50");
    CHECK_EQ_STR(loaded.variableOverrides[1].value, "has = equals");
    CHECK_EQ_STR(loaded.variableOverrides[2].name, "Spawn Offset");
    CHECK_EQ_STR(loaded.variableOverrides[2].value, "1,2,3");
    CHECK(loaded.variableOverrides[3].isArray);
    REQUIRE(loaded.variableOverrides[3].arrayValues.size() == 3);
    CHECK_EQ_STR(loaded.variableOverrides[3].arrayValues[1], "5,0,5");
    CHECK(loaded.variableOverrides[3].arrayValues[2].empty());
}

TEST(maps_without_variable_overrides_write_no_variable_lines) {
    StarMap map;
    ActorInstance inst;
    inst.name = "Plain";
    inst.classAssetPath = "Content/Thing.staractor";
    map.AddInstance(inst);
    CHECK(map.SerializeToString().find("Variable") == std::string::npos);
}

TEST_MAIN()
