#pragma once
#include <string>

class Actor;

namespace Starscript {

struct InputReading {
    bool held = false;
    float axis = 0.0f;
    float x = 0.0f;
    float y = 0.0f;
};

bool IsKnownInputName(const std::string& name);
constexpr int AnyPlayer = -2;

InputReading SampleInput(Actor* owner, const std::string& name, bool widgetScope = false, int playerId = AnyPlayer);

}
