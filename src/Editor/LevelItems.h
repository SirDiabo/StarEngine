#pragma once

#include <string>
#include <vector>

#include "Core/Widgets/TreeListElement.h"

namespace LevelItems {

constexpr const char* DragKind = "LevelItem";

struct Item {
    bool isEvent = false;
    std::string actorName;
    std::string actorClass;
    std::string componentName;
    std::string componentType;
    std::string eventName;
};

std::vector<TreeListElement::Entry> Entries();
bool Parse(const std::string& payload, Item& out);
std::string ScriptReference(const Item& item);
std::string ScriptEvent(const Item& item);
std::string EventHeader(const Item& item);

}
