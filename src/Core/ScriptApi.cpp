#include "ScriptApi.h"
#include "Core/ObjectRefRegistry.h"
#include "Core/StringArrayText.h"
#include <cstdlib>
#include <utility>

namespace ScriptApi {

namespace {

bool IsIdentifier(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (size_t i = 0; i < name.size(); i++) {
        const char c = name[i];
        const bool letter = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
        if (!letter && !(i > 0 && c >= '0' && c <= '9')) return false;
    }
    return true;
}

bool SameFields(const std::vector<Field>& a, const std::vector<Field>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); i++) {
        if (a[i].pin != b[i].pin || a[i].type.kind != b[i].type.kind || a[i].type.isArray != b[i].type.isArray) return false;
    }
    return true;
}

}

Value Value::Bool(bool value) {
    Value out;
    out.kind = SigKind::Bool;
    out.b = value;
    return out;
}

Value Value::Int(long long value) {
    Value out;
    out.kind = SigKind::Int;
    out.i = value;
    return out;
}

Value Value::Float(double value) {
    Value out;
    out.kind = SigKind::Float;
    out.f = value;
    return out;
}

Value Value::String(std::string value) {
    Value out;
    out.kind = SigKind::String;
    out.s = std::move(value);
    return out;
}

Value Value::Object(unsigned id, std::string objectKind) {
    Value out;
    out.kind = SigKind::Object;
    out.object = id;
    out.objectKind = std::move(objectKind);
    return out;
}

Value Value::Array(SigKind element, std::vector<Value> items) {
    Value out;
    out.kind = element;
    out.isArray = true;
    out.items = std::move(items);
    return out;
}

Value Value::FromText(SigKind kind, const std::string& text) {
    switch (kind) {
    case SigKind::Bool: return Bool(text == "true" || text == "1");
    case SigKind::Int: return Int(std::strtoll(text.c_str(), nullptr, 10));
    case SigKind::Float: return Float(std::strtod(text.c_str(), nullptr));
    case SigKind::String: return String(text);
    default: break;
    }
    Value out;
    out.kind = kind;
    return out;
}

std::string Value::Text() const {
    if (isArray) {
        std::vector<std::string> texts;
        for (const Value& item : items) texts.push_back(item.Text());
        return StarArray::Encode(texts);
    }
    switch (kind) {
    case SigKind::Object: return ObjectRefRegistry::Encode(objectKind, object);
    case SigKind::Bool: return b ? "true" : "false";
    case SigKind::Int: return std::to_string(i);
    case SigKind::Float: return std::to_string(f);
    default: return s;
    }
}

bool IsTaken(const std::vector<Surface>& surfaces, const std::string& interfaceName, Take take) {
    for (const Surface& surface : surfaces) {
        if (surface.interfaceName == interfaceName && surface.take == take) return true;
    }
    return false;
}

bool IsSkipped(const std::vector<Surface>& surfaces, const std::string& interfaceName) {
    return IsTaken(surfaces, interfaceName, Take::Hide) || IsTaken(surfaces, interfaceName, Take::Replace);
}

Registry& Registry::Get() {
    static Registry* registry = new Registry();
    return *registry;
}

bool Registry::Register(const Library& library, std::string& outError) {
    outError.clear();
    if (library.moduleName.empty()) {
        outError = "module name is empty";
        return false;
    }
    std::set<std::string> scripts;
    std::set<std::string> nodes;
    auto claim = [&](const Names& names) {
        if (!IsIdentifier(names.script) || !IsIdentifier(names.node)) {
            outError = "'" + names.script + "' is not a valid name";
            return false;
        }
        if (!scripts.insert(names.script).second || !nodes.insert(names.node).second
            || FindByScript(names.script) || FindByNode(names.node) || FindEventByScript(names.script)) {
            outError = "'" + names.script + "' is declared twice";
            return false;
        }
        return true;
    };
    for (const Function& function : library.functions) {
        if (!claim(function.names)) return false;
        if (!function.call) {
            outError = "'" + function.names.script + "' has no implementation";
            return false;
        }
        if (function.flow == Flow::Latent && function.channel.empty()) {
            outError = "'" + function.names.script + "' is latent and has no channel";
            return false;
        }
        for (const Function& other : library.functions) {
            if (function.flow == Flow::Latent && other.channel == function.channel && !SameFields(other.completion, function.completion)) {
                outError = "'" + function.names.script + "' shares a channel with different outputs";
                return false;
            }
        }
    }
    for (const Event& event : library.events) {
        if (!claim(event.names)) return false;
    }

    libraries.push_back({ library, true });
    for (const auto& listener : listeners) {
        if (listener.second.added) listener.second.added(libraries.back().library);
    }
    return true;
}

void Registry::Unregister(const std::string& moduleName) {
    for (Stored& stored : libraries) {
        if (!stored.active || stored.library.moduleName != moduleName) continue;
        stored.active = false;
        for (const auto& listener : listeners) {
            if (listener.second.removed) listener.second.removed(stored.library);
        }
    }
}

void Registry::Listen(const std::string& interfaceName, const Listener& listener) {
    for (const auto& existing : listeners) {
        if (existing.first == interfaceName) return;
    }
    listeners.emplace_back(interfaceName, listener);
    for (const Stored& stored : libraries) {
        if (stored.active && listener.added) listener.added(stored.library);
    }
}

const Function* Registry::FindByScript(const std::string& name) const {
    for (const Stored& stored : libraries) {
        if (!stored.active) continue;
        for (const Function& function : stored.library.functions) {
            if (function.names.script == name) return &function;
        }
    }
    return nullptr;
}

const Function* Registry::FindByNode(const std::string& name) const {
    for (const Stored& stored : libraries) {
        if (!stored.active) continue;
        for (const Function& function : stored.library.functions) {
            if (function.names.node == name) return &function;
        }
    }
    return nullptr;
}

const Event* Registry::FindEventByScript(const std::string& name) const {
    for (const Stored& stored : libraries) {
        if (!stored.active) continue;
        for (const Event& event : stored.library.events) {
            if (event.names.script == name) return &event;
        }
    }
    return nullptr;
}

std::vector<const Library*> Registry::Libraries() const {
    std::vector<const Library*> out;
    for (const Stored& stored : libraries) {
        if (stored.active) out.push_back(&stored.library);
    }
    return out;
}

void Registry::MarkBound(const std::string& interfaceName, const std::string& scriptName) {
    bound.insert({ interfaceName, scriptName });
}

std::vector<std::string> Registry::Missing(const std::string& interfaceName) const {
    std::vector<std::string> missing;
    auto check = [&](const Names& names, const std::vector<Surface>& surfaces) {
        if (IsTaken(surfaces, interfaceName, Take::Hide)) return;
        if (!bound.count({ interfaceName, names.script })) missing.push_back(names.script);
    };
    for (const Library* library : Libraries()) {
        for (const Function& function : library->functions) check(function.names, function.surfaces);
        for (const Event& event : library->events) check(event.names, event.surfaces);
    }
    return missing;
}

void Registry::Complete(const std::string& channel, const std::string& error, const std::vector<Value>& values) {
    for (size_t i = 0; i < listeners.size(); i++) {
        if (listeners[i].second.completed) listeners[i].second.completed(channel, error, values);
    }
}

void Registry::Emit(Actor* actor, Widget* widget, const std::string& scriptName, const std::vector<Value>& values) {
    const Event* event = FindEventByScript(scriptName);
    if (!event) return;
    for (size_t i = 0; i < listeners.size(); i++) {
        if (!IsSkipped(event->surfaces, listeners[i].first) && listeners[i].second.event) listeners[i].second.event(actor, widget, *event, values);
    }
}

}
