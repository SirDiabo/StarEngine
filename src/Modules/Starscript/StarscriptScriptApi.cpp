#include "StarscriptScriptApi.h"
#include "Core/ScriptApi.h"
#include "Runtime/Actor.h"
#include "StarscriptBuiltins.h"
#include "raylib.h"

namespace Starscript {

namespace {

constexpr const char* kInterface = "Starscript";

Kind KindOf(SigKind kind) {
    switch (kind) {
    case SigKind::Bool: return Kind::Bool;
    case SigKind::Int: return Kind::Int;
    case SigKind::Float: return Kind::Float;
    case SigKind::String: return Kind::String;
    case SigKind::Vec3: return Kind::Vec3;
    case SigKind::Rotator: return Kind::Rotator;
    case SigKind::Object: return Kind::Actor;
    default: return Kind::Void;
    }
}

SType TypeOf(const SigType& type) {
    return type.isArray ? MakeArrayType(KindOf(type.kind)) : MakeType(KindOf(type.kind));
}

Value FromApi(const ScriptApi::Value& value) {
    if (value.isArray) {
        Value out = Value::Array();
        for (const ScriptApi::Value& item : value.items) out.arr->push_back(FromApi(item));
        return out;
    }
    switch (value.kind) {
    case SigKind::Bool: return Value::Bool(value.b);
    case SigKind::Int: return Value::Int(value.i);
    case SigKind::Float: return Value::Float(value.f);
    case SigKind::String: return Value::String(value.s);
    case SigKind::Object: return Value::Object(Kind::Actor, value.object);
    default: return Value::Void();
    }
}

ScriptApi::Value ToApi(const ScriptApi::Field& field, const Value* value) {
    if (!value) {
        ScriptApi::Value fallback = ScriptApi::Value::FromText(field.type.kind, field.def);
        fallback.objectKind = field.type.objectKind;
        return fallback;
    }
    switch (field.type.kind) {
    case SigKind::Bool: return ScriptApi::Value::Bool(value->b);
    case SigKind::Int: return ScriptApi::Value::Int((long long)value->AsNumber());
    case SigKind::Float: return ScriptApi::Value::Float(value->AsNumber());
    case SigKind::Object: return ScriptApi::Value::Object(value->objectId, field.type.objectKind);
    default: return ScriptApi::Value::String(value->s);
    }
}

Value Unused(Runtime&, std::vector<Value>&) {
    return Value::Void();
}

void Added(const ScriptApi::Library& library) {
    std::vector<BuiltinDef> defs;
    for (const ScriptApi::Function& function : library.functions) {
        if (ScriptApi::IsSkipped(function.surfaces, kInterface)) continue;
        BuiltinDef def{ function.names.script.c_str(), {}, 0, MakeType(Kind::Void), RetRule::Fixed, false, Unused };
        for (const ScriptApi::Field& field : function.params) {
            def.params.push_back(TypeOf(field.type));
            def.paramNames.push_back(field.pin);
            if (field.required) def.minArgs = def.params.size();
        }
        if (function.flow == ScriptApi::Flow::Latent) def.ret = MakeType(Kind::Bool);
        else if (!function.returns.empty()) def.ret = TypeOf(function.returns.front().type);
        def.description = function.description;
        def.api = std::make_shared<const ScriptApi::Function>(function);
        defs.push_back(def);
    }

    std::string error;
    if (!RegisterModuleBuiltins(library.moduleName, defs, error)) {
        TraceLog(LOG_WARNING, "Starscript: could not add the functions of %s: %s", library.moduleName.c_str(), error.c_str());
        return;
    }
    ScriptApi::Registry& api = ScriptApi::Registry::Get();
    for (const BuiltinDef& def : defs) api.MarkBound(kInterface, def.name);
    for (const ScriptApi::Event& event : library.events) {
        if (!ScriptApi::IsSkipped(event.surfaces, kInterface)) api.MarkBound(kInterface, event.names.script);
    }
}

void Removed(const ScriptApi::Library& library) {
    UnregisterModuleBuiltins(library.moduleName);
}

}

void RegisterScriptApiBuiltins() {
    ScriptApi::Registry::Get().Listen(kInterface, { Added, Removed, nullptr, nullptr });
}

Value CallScriptApi(Runtime& rt, const ScriptApi::Function& function, std::vector<Value>& args) {
    ScriptApi::Call call;
    call.self = rt.owner;
    for (size_t i = 0; i < function.params.size(); i++) {
        call.args.push_back(ToApi(function.params[i], i < args.size() ? &args[i] : nullptr));
    }
    const ScriptApi::Result result = function.call(call);
    if (function.flow == ScriptApi::Flow::Latent) {
        if (!result.error.empty()) TraceLog(LOG_WARNING, "%s: %s", function.channel.substr(0, function.channel.find('.')).c_str(), result.error.c_str());
        return Value::Bool(result.error.empty());
    }
    if (function.returns.empty()) return Value::Void();
    if (result.values.empty()) return Value::Default(TypeOf(function.returns.front().type));
    return FromApi(result.values.front());
}

std::string ScriptSignature(const std::vector<SType>& params, const std::vector<std::string>& names, size_t minArgs, const SType& ret) {
    std::string out = "(";
    for (size_t i = 0; i < params.size(); i++) {
        if (i) out += ", ";
        if (i < names.size()) out += names[i] + ": ";
        out += params[i].ToString();
        if (i >= minArgs) out += "?";
    }
    out += ")";
    if (ret.kind != Kind::Void) out += " -> " + ret.ToString();
    return out;
}

std::string DescribeScriptName(const std::string& name) {
    for (const BuiltinDef* builtin : AllBuiltinPointers()) {
        if (name != builtin->name) continue;
        std::string out = name + ScriptSignature(builtin->params, builtin->paramNames, builtin->minArgs, builtin->ret);
        if (!builtin->description.empty()) out += "\n" + builtin->description;
        return out;
    }
    if (const ScriptApi::Event* event = ScriptApi::Registry::Get().FindEventByScript(name)) {
        std::string out = "event " + name + "(";
        for (size_t i = 0; i < event->params.size(); i++) {
            if (i) out += ", ";
            out += event->params[i].key + ": " + TypeOf(event->params[i].type).ToString();
        }
        out += ")";
        if (!event->description.empty()) out += "\n" + event->description;
        return out;
    }
    return std::string();
}

}
