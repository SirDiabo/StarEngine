#include "ExposedPins.h"
#include "Stargraph.h"
#include "StargraphArray.h"

namespace ExposedPins {

namespace {

PinType PinTypeFor(ExposedType type) {
    switch (type) {
        case ExposedType::Bool: return PinType::Boolean;
        case ExposedType::Int: return PinType::Integer;
        case ExposedType::Float: return PinType::Float;
        case ExposedType::String: return PinType::String;
        case ExposedType::Vec3: return PinType::Vec3;
        case ExposedType::Rotator: return PinType::Rotator;
        case ExposedType::Object: return PinType::Object;
    }
    return PinType::String;
}

bool Matches(const Pin& pin, const ExposedVariable& exposed) {
    const PinType element = PinTypeFor(exposed.type);
    const bool kindOk = element != PinType::Object || pin.objectKind == exposed.objectKind;
    if (exposed.isArray) return pin.type == PinType::Array && pin.elementType == element && kindOk;
    return pin.type == element && kindOk;
}

}

void Sync(Stargraph& graph, Node& node, const std::vector<ExposedVariable>& exposed, const std::set<std::string>& fixedPins) {
    std::vector<const ExposedVariable*> wanted;
    for (const ExposedVariable& variable : exposed) {
        if (!variable.name.empty() && !fixedPins.count(variable.name)) wanted.push_back(&variable);
    }

    std::vector<std::string> stale;
    for (const Pin& pin : node.inputs) {
        if (fixedPins.count(pin.name)) continue;
        const ExposedVariable* match = nullptr;
        for (const ExposedVariable* candidate : wanted) {
            if (candidate->name == pin.name) match = candidate;
        }
        if (!match || !Matches(pin, *match)) stale.push_back(pin.name);
    }
    for (const std::string& name : stale) graph.RemoveDynamicPin(node, false, name);

    for (const ExposedVariable* variable : wanted) {
        bool present = false;
        for (const Pin& pin : node.inputs) {
            if (pin.name == variable->name) present = true;
        }
        if (present) continue;
        const PinType element = PinTypeFor(variable->type);
        Pin* pin = graph.AddDynamicPin(node, false, variable->name, variable->isArray ? PinType::Array : element);
        if (!pin) continue;
        if (variable->isArray) pin->elementType = element;
        if (element == PinType::Object) pin->objectKind = variable->objectKind;
        pin->defaultValue = variable->isArray ? StarArray::Encode(variable->arrayDefaults) : variable->defaultValue;
    }
}

std::vector<SpawnVariable> Collect(const Node& node, const std::set<std::string>& fixedPins) {
    std::vector<SpawnVariable> variables;
    for (const Pin& pin : node.inputs) {
        if (fixedPins.count(pin.name)) continue;
        SpawnVariable variable;
        variable.name = pin.name;
        if (pin.type == PinType::Array) {
            variable.isArray = true;
            variable.arrayValues = StarArray::Decode(pin.defaultValue);
        } else {
            variable.value = pin.defaultValue;
        }
        variables.push_back(std::move(variable));
    }
    return variables;
}

}
