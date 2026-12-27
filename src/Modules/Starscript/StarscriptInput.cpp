#include "Runtime/Players.h"
#include "StarscriptInput.h"
#include "Core/InputKeyNames.h"
#include "Core/InputMappingRegistry.h"
#include "Runtime/Actor.h"
#include "Runtime/Components/InputComponent.h"
#include "Runtime/World.h"
#include <algorithm>

namespace Starscript {

namespace {

std::string UpperKey(const std::string& name) {
    std::string out = name;
    for (char& c : out) c = (char)toupper((unsigned char)c);
    return out;
}

bool IsKeyName(const std::string& name) {
    std::string upper = UpperKey(name);
    for (const std::string& k : GetInputKeyNames()) if (k == upper) return true;
    return false;
}

}

bool IsKnownInputName(const std::string& name) {
    if (InputMappingRegistry::Get().Find(name)) return true;
    return IsKeyName(name);
}

InputReading SampleInput(Actor* owner, const std::string& name, bool widgetScope, int playerId) {
    InputReading reading;
    if (widgetScope) owner = World::Get().GetInputFocus();
    else if (!owner) return reading;

    std::vector<std::string> devices;
    for (const Players::InputSource& source : Players::InputSources(owner)) {
        if (playerId != AnyPlayer && source.id != playerId) continue;
        if (source.devices.empty()) {
            const InputComponent* ic = owner ? owner->GetInputComponent() : nullptr;
            devices.push_back(ic ? ic->device : std::string("Keyboard+Mouse"));
        } else {
            devices.insert(devices.end(), source.devices.begin(), source.devices.end());
        }
    }
    if (devices.empty()) return reading;

    const InputMapping* mapping = InputMappingRegistry::Get().Find(name);
    if (mapping) {
        for (const InputMappingBinding& binding : mapping->bindings) {
            if (binding.requireCtrl && !IsCtrlKeyDown()) continue;
            if (binding.requireAlt && !IsAltKeyDown()) continue;
            if (binding.requireShift && !IsShiftKeyDown()) continue;

            float raw = 0.0f;
            if (!PollInputKeyOnDevices(binding.key, devices, raw)) continue;

            if (mapping->type == InputMappingType::Bool) reading.held = true;
            else if (mapping->type == InputMappingType::Axis) reading.axis += raw * binding.scale;
            else if (binding.axis == 0) reading.x += raw * binding.scale;
            else reading.y += raw * binding.scale;
        }
        if (mapping->type == InputMappingType::Bool) reading.axis = reading.held ? 1.0f : 0.0f;
        if (mapping->type == InputMappingType::Axis) reading.held = reading.axis != 0.0f;
        if (mapping->type == InputMappingType::Axis2D) {
            reading.held = reading.x != 0.0f || reading.y != 0.0f;
            reading.axis = reading.held ? 1.0f : 0.0f;
        }
        return reading;
    }

    std::string key = UpperKey(name);
    float raw = 0.0f;
    if (PollInputKeyOnDevices(key, devices, raw)) {
        reading.held = true;
        reading.axis = raw;
    }
    return reading;
}

}
