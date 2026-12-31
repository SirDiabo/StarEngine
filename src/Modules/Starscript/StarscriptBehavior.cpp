#include "StarscriptBehavior.h"
#include "Core/ObjectRefRegistry.h"
#include "Runtime/Object.h"
#include "Runtime/PrintMessageLog.h"
#include "raylib.h"

namespace Starscript {

StarscriptBehavior::StarscriptBehavior(std::shared_ptr<Program> programToRun)
    : program(programToRun), instance(programToRun) {}

void StarscriptBehavior::ReportCompileErrors() {
    if (reportedCompileErrors) return;
    reportedCompileErrors = true;
    if (!program) return;
    for (const Diagnostic& d : program->diagnostics) {
        std::string text = "Starscript compile error (line " + std::to_string(d.line) + "): " + d.message;
        TraceLog(LOG_ERROR, "%s", text.c_str());
        PrintMessageLog::Get().Add(PrintMessageType::Error, text, 8.0f);
    }
}

void StarscriptBehavior::OnBeginPlay(Actor* owner) {
    instance.SetOwner(owner);
    if (!program || !program->valid) { ReportCompileErrors(); return; }
    instance.RunBeginPlay();
}

void StarscriptBehavior::OnTick(Actor* owner, float deltaTime) {
    instance.SetOwner(owner);
    instance.RunTick(deltaTime);
}

void StarscriptBehavior::OnEndPlay(Actor* owner) {
    instance.SetOwner(owner);
    instance.RunEndPlay();
}

void StarscriptBehavior::OnDestroyed(Actor* owner) {
    instance.SetOwner(owner);
    instance.RunDestroyed();
}

void StarscriptBehavior::OnCustomEvent(Actor* owner, const std::string& eventName,
                                       const std::vector<std::pair<std::string, std::string>>& params) {
    instance.SetOwner(owner);
    instance.RunCustomEvent(eventName, params);
}

void StarscriptBehavior::OnComponentEvent(Actor* owner, Component* component, const std::string& eventName,
                                          const std::vector<std::pair<std::string, std::string>>& params) {
    instance.SetOwner(owner);
    instance.RunComponentEvent(component, eventName, params);
}

bool StarscriptBehavior::DefinesEvent(const std::string& eventName) const {
    if (!program || !program->valid) return false;
    EventKind wanted = EventKind::Custom;
    bool lifecycle = true;
    if (eventName == "BeginPlay") wanted = EventKind::BeginPlay;
    else if (eventName == "Tick") wanted = EventKind::Tick;
    else if (eventName == "EndPlay") wanted = EventKind::EndPlay;
    else if (eventName == "Destroyed") wanted = EventKind::Destroyed;
    else lifecycle = false;
    for (const auto& def : program->events) {
        if (lifecycle ? def->kind == wanted : (def->kind == EventKind::Custom && def->name == eventName)) return true;
    }
    return false;
}

bool StarscriptBehavior::CallActorFunction(Actor* owner, const std::string& name, const BehaviorCallParams& args, std::string& result) {
    if (!program || !program->valid) return false;
    instance.SetOwner(owner);
    return instance.CallFunctionByName(name, args, result);
}

void StarscriptBehavior::OnLatentUpdate(Actor* owner, float deltaTime) {
    instance.SetOwner(owner);
    instance.RunUpdate(deltaTime);
}

void StarscriptBehavior::OnTickEvent(Actor* owner, float deltaTime) {
    instance.SetOwner(owner);
    instance.RunTickEvent(deltaTime);
}

bool StarscriptBehavior::DefinesFunction(const std::string& name) const {
    return program && program->valid && program->funcIndex.count(name) > 0;
}

static std::string SerializeShared(const Value& value) {
    if (value.kind == Kind::Actor || value.kind == Kind::Component || value.kind == Kind::Element) {
        const Object* object = value.objectId == 0 ? nullptr : ObjectRefRegistry::Get().Resolve(value.objectId);
        return object ? ObjectRefRegistry::Encode(object->GetObjectKind(), value.objectId) : std::string();
    }
    return Serialize(value);
}

bool StarscriptBehavior::GetActorArray(const std::string& name, std::vector<std::string>& values) {
    if (!program || !program->valid) return false;
    int index = instance.FindVariable(name);
    if (index < 0 || (size_t)index >= instance.GlobalCount() || program->vars[(size_t)index]->type.kind != Kind::Array) return false;
    values.clear();
    const Value& value = instance.GlobalAt(index);
    if (value.arr) for (const Value& element : *value.arr) values.push_back(SerializeShared(element));
    return true;
}

bool StarscriptBehavior::SetActorArray(const std::string& name, const std::vector<std::string>& values) {
    if (!program || !program->valid) return false;
    int index = instance.FindVariable(name);
    if (index < 0 || (size_t)index >= instance.GlobalCount() || program->vars[(size_t)index]->type.kind != Kind::Array) return false;
    Value array = Value::Array();
    const Kind elem = program->vars[(size_t)index]->type.elem;
    for (const std::string& text : values) array.arr->push_back(Deserialize(MakeType(elem), text));
    instance.GlobalAt(index) = array;
    return true;
}

bool StarscriptBehavior::GetActorVariable(const std::string& name, std::string& value) {
    if (!program || !program->valid) return false;
    int index = instance.FindVariable(name);
    if (index < 0 || (size_t)index >= instance.GlobalCount()) return false;
    value = SerializeShared(instance.GlobalAt(index));
    return true;
}

bool StarscriptBehavior::SetActorVariable(const std::string& name, const std::string& value) {
    if (!program || !program->valid) return false;
    int index = instance.FindVariable(name);
    if (index < 0 || (size_t)index >= instance.GlobalCount()) return false;
    instance.GlobalAt(index) = Deserialize(program->vars[(size_t)index]->type, value);
    return true;
}

void StarscriptBehavior::CollectSavableVariables(std::vector<SavableVariable>& out) {
    if (!program || !program->valid) return;
    for (size_t n = 0; n < program->vars.size(); n++) {
        const VarDef& def = *program->vars[n];
        if (def.saveFile.empty() || n >= instance.GlobalCount()) continue;
        const Value& value = instance.GlobalAt((int)n);
        SavableVariable saved;
        saved.name = def.name;
        saved.saveFile = def.saveFile;
        if (def.type.kind == Kind::Array) {
            saved.isArray = true;
            if (value.arr) for (const Value& e : *value.arr) saved.arrayValues.push_back(Serialize(e));
        } else {
            saved.value = Serialize(value);
        }
        out.push_back(std::move(saved));
    }
}

void StarscriptBehavior::ApplySavedVariable(const SavableVariable& saved) {
    int index = instance.FindVariable(saved.name);
    if (index < 0 || (size_t)index >= instance.GlobalCount()) return;
    const VarDef& def = *program->vars[(size_t)index];
    if (def.saveFile.empty()) return;
    if (def.type.kind == Kind::Array) {
        Value arr = Value::Array();
        for (const std::string& text : saved.arrayValues) arr.arr->push_back(Deserialize(MakeType(def.type.elem), text));
        instance.GlobalAt(index) = arr;
    } else {
        instance.GlobalAt(index) = Deserialize(def.type, saved.value);
    }
}

void StarscriptBehavior::ApplyExposedVariable(const SavableVariable& value) {
    if (!program || !program->valid) return;
    int index = instance.FindVariable(value.name);
    if (index < 0 || (size_t)index >= instance.GlobalCount()) return;
    const VarDef& def = *program->vars[(size_t)index];
    if (!def.exposeOnSpawn) return;
    if (def.type.kind == Kind::Array) {
        if (!value.isArray) return;
        Value arr = Value::Array();
        for (const std::string& text : value.arrayValues) arr.arr->push_back(Deserialize(MakeType(def.type.elem), text));
        instance.GlobalAt(index) = arr;
    } else if (!value.isArray) {
        instance.GlobalAt(index) = Deserialize(def.type, value.value);
    }
}

void StarscriptBehavior::VisitReplicatedVariables(const ReplicatedVariableVisitor& visitor) {
    if (!program || !program->valid) return;
    for (size_t n = 0; n < program->vars.size() && n < instance.GlobalCount(); n++) {
        const VarDef& def = *program->vars[n];
        if (def.replication == ReplicationMode::Local) continue;
        visitor(def.name, Serialize(instance.GlobalAt((int)n)), def.replication);
    }
}

bool StarscriptBehavior::FindReplicatedVariable(const std::string& name, ReplicationMode& outMode) {
    int index = instance.FindVariable(name);
    if (index < 0) return false;
    outMode = program->vars[(size_t)index]->replication;
    return true;
}

void StarscriptBehavior::SetReplicatedVariable(const std::string& name, const std::string& value) {
    int index = instance.FindVariable(name);
    if (index < 0 || (size_t)index >= instance.GlobalCount()) return;
    instance.GlobalAt(index) = Deserialize(program->vars[(size_t)index]->type, value);
}

bool StarscriptBehavior::FindEventReplication(const std::string& eventName, ReplicationMode& outMode) {
    return instance.FindCustomEvent(eventName, outMode);
}

bool StarscriptBehavior::IsEventUnreliable(const std::string& eventName) {
    return instance.IsCustomEventUnreliable(eventName);
}

bool StarscriptBehavior::IsEventAnyone(const std::string& eventName) {
    return instance.IsCustomEventAnyone(eventName);
}

bool StarscriptBehavior::HasNetworkMembers() {
    return instance.HasNetworkMembers();
}

std::vector<EventParamKind> StarscriptBehavior::DescribeEventParams(const std::string& eventName,
                                                                    const std::vector<std::pair<std::string, std::string>>& params) {
    std::vector<EventParamKind> kinds(params.size(), EventParamKind::Value);
    for (size_t n : instance.FindObjectParams(eventName, params, false)) kinds[n] = EventParamKind::Object;
    for (size_t n : instance.FindObjectParams(eventName, params, true)) kinds[n] = EventParamKind::ObjectList;
    return kinds;
}

}
