#include "LevelItems.h"

#include <cctype>

#include "Runtime/ActorClassCache.h"
#include "Runtime/ComponentEvents.h"
#include "Runtime/LevelReferences.h"

namespace LevelItems {

namespace {

std::vector<std::string> Split(const std::string& text) {
    std::vector<std::string> parts(1);
    for (char c : text) {
        if (c == '|') parts.emplace_back();
        else parts.back() += c;
    }
    return parts;
}

std::string Words(const std::string& name, bool snake) {
    std::string out;
    for (char c : name) {
        if (c == ' ') {
            if (snake) out += '_';
        } else {
            out += snake ? (char)tolower((unsigned char)c) : c;
        }
    }
    return out;
}

const char* ScriptType(EventValueType type) {
    switch (type) {
        case EventValueType::Bool: return "bool";
        case EventValueType::Int: return "int";
        case EventValueType::Float: return "float";
        case EventValueType::Vec3: return "Vector3";
        case EventValueType::Rotator: return "Rotator";
        case EventValueType::Object: return "Actor";
        default: return "string";
    }
}

}

std::vector<TreeListElement::Entry> Entries() {
    std::vector<TreeListElement::Entry> entries;
    for (const LevelReferences::LevelActor& actor : LevelReferences::Actors()) {
        TreeListElement::Entry entry;
        entry.id = "actor|" + actor.name;
        entry.label = actor.name;
        entry.iconColor = { 90, 150, 210, 255 };
        entries.push_back(entry);

        const std::string prefix = "level/" + actor.persistentId + "/";
        for (const ComponentDecl& component : LevelReferences::Components()) {
            if (component.id.rfind(prefix, 0) != 0) continue;
            for (const ComponentEventDecl& event : ComponentEventRegistry::Get().GetAll()) {
                if (event.componentType != component.componentType) continue;
                TreeListElement::Entry child;
                child.id = "event|" + component.name + "|" + component.componentType + "|" + event.name;
                child.label = component.name == actor.name ? event.name : component.name + ": " + event.name;
                child.parentId = entry.id;
                child.iconColor = { 200, 90, 90, 255 };
                child.dimmed = true;
                entries.push_back(child);
            }
        }
    }
    return entries;
}

bool Parse(const std::string& payload, Item& out) {
    const std::vector<std::string> parts = Split(payload);
    out = Item();
    if (parts.size() == 2 && parts[0] == "actor") {
        const LevelReferences::LevelActor* actor = LevelReferences::Find(parts[1]);
        if (!actor) return false;
        out.actorName = actor->name;
        if (ActorClassCache::IsClassPath(actor->classPath)) out.actorClass = actor->classPath;
        return true;
    }
    if (parts.size() != 4 || parts[0] != "event") return false;
    out.isEvent = true;
    out.componentName = parts[1];
    out.componentType = parts[2];
    out.eventName = parts[3];
    return true;
}

std::string ScriptReference(const Item& item) {
    return "get_level_actor(\"" + item.actorName + "\")";
}

std::string EventHeader(const Item& item) {
    return "event " + item.componentName + "." + Words(item.eventName, false) + "(";
}

std::string ScriptEvent(const Item& item) {
    std::string parameters;
    for (const ComponentEventDecl& event : ComponentEventRegistry::Get().GetAll()) {
        if (event.componentType != item.componentType || event.name != item.eventName) continue;
        for (const ComponentEventParam& param : event.params) {
            if (!parameters.empty()) parameters += ", ";
            parameters += Words(param.name, true) + ": " + ScriptType(param.type);
        }
    }
    return EventHeader(item) + parameters + "):\n    pass\n";
}

}
