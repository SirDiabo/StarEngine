#include "ScriptHost.h"
#include "Core/ProgrammingInterfaceRegistry.h"
#include "Core/Widgets/Widget.h"
#include "Runtime/WidgetBehavior.h"
#include "Runtime/Actor.h"
#include "Runtime/ActorAsset.h"
#include "Runtime/ActorBehavior.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/Components/WidgetComponent.h"
#include "Runtime/RuntimeSpawn.h"
#include "Runtime/World.h"
#include <map>
#include <utility>

namespace ScriptHost {

namespace {

RecordBuilder recordBuilder;

class RecordBehavior : public ActorBehavior {
public:
    explicit RecordBehavior(std::map<std::string, std::string> initial) : values(std::move(initial)) {}
    void OnBeginPlay(Actor*) override {}
    void OnTick(Actor*, float) override {}
    void OnEndPlay(Actor*) override {}
    bool GetActorVariable(const std::string& name, std::string& value) override {
        auto found = values.find(name);
        if (found == values.end()) return false;
        value = found->second;
        return true;
    }
    bool SetActorVariable(const std::string& name, const std::string& value) override {
        auto found = values.find(name);
        if (found == values.end()) return false;
        found->second = value;
        return true;
    }

private:
    std::map<std::string, std::string> values;
};

class RecordContent : public IBehaviorContent {
public:
    std::map<std::string, std::string> values;
    ActorBehavior* CreateOwnBehavior() override { return new RecordBehavior(values); }
};

std::unique_ptr<ActorAssetData> BuildPlain(const ScriptApi::DataType& type) {
    auto content = new RecordContent();
    for (const ScriptApi::Field& field : type.fields) content->values[field.pin] = field.def;
    auto data = std::make_unique<ActorAssetData>();
    data->assetName = type.name;
    data->parentClass = "Actor";
    data->behaviorContent = content;
    return data;
}

bool WidgetStillHeld(Actor* holder, Widget* widget) {
    for (Component* component : holder->GetComponents()) {
        WidgetComponent* candidate = dynamic_cast<WidgetComponent*>(component);
        if (candidate && candidate->GetWidget() == widget) return true;
    }
    return false;
}

}

void SetRecordBuilder(const RecordBuilder& builder) {
    recordBuilder = builder;
}

bool RegisterType(const ScriptApi::DataType& type) {
    if (ActorClassCache::Get().IsVirtual(type.classPath)) return true;
    std::unique_ptr<ActorAssetData> data = recordBuilder ? recordBuilder(type) : nullptr;
    if (!data) data = BuildPlain(type);
    return ActorClassCache::Get().RegisterVirtual(type.classPath, std::move(data));
}

void UnregisterType(const ScriptApi::DataType& type) {
    ActorClassCache::Get().UnregisterVirtual(type.classPath);
}

Actor* SpawnRecord(const ScriptApi::DataType& type, const std::vector<ScriptApi::Value>& values) {
    if (!RegisterType(type)) return nullptr;
    std::string error;
    Actor* actor = RuntimeSpawn::Spawn(type.classPath, { 0.0f, 0.0f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 1.0f }, error,
                                       std::string(), type.name.c_str());
    if (!actor || !actor->GetBehavior()) return actor;
    for (size_t i = 0; i < type.fields.size() && i < values.size(); i++) {
        actor->GetBehavior()->SetActorVariable(type.fields[i].pin, values[i].Text());
    }
    return actor;
}

void Broadcast(const std::string& scriptName, const std::vector<ScriptApi::Value>& values) {
    const ScriptApi::Event* event = ScriptApi::Registry::Get().FindEventByScript(scriptName);
    if (!event) return;
    BehaviorCallParams params;
    for (size_t i = 0; i < event->params.size() && i < values.size(); i++) {
        params.push_back({ event->params[i].key, values[i].Text() });
    }

    World& world = World::Get();
    std::vector<Actor*> targets;
    targets.reserve(world.GetActors().size());
    for (const auto& actor : world.GetActors()) targets.push_back(actor.get());
    std::vector<std::pair<Actor*, Widget*>> widgets;
    for (Actor* actor : targets) {
        for (Component* component : actor->GetComponents()) {
            WidgetComponent* holder = dynamic_cast<WidgetComponent*>(component);
            if (holder && holder->GetWidget()) widgets.emplace_back(actor, holder->GetWidget());
        }
    }

    for (Actor* actor : targets) {
        if (!world.IsActorValid(actor) || world.IsPendingDestroy(actor)) continue;
        if (ActorBehavior* behavior = actor->GetBehavior()) behavior->OnCustomEvent(actor, scriptName, params);
        ScriptApi::Registry::Get().Emit(actor, nullptr, scriptName, values);
    }

    for (const auto& entry : widgets) {
        if (!world.IsActorValid(entry.first) || world.IsPendingDestroy(entry.first)) continue;
        if (!WidgetStillHeld(entry.first, entry.second)) continue;
        if (WidgetBehavior* behavior = entry.second->GetBehavior()) behavior->CallWidgetEvent(entry.second, scriptName, params);
        ScriptApi::Registry::Get().Emit(nullptr, entry.second, scriptName, values);
    }
}

}
