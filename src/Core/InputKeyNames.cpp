#include "InputKeyNames.h"
#include "raylib.h"
#include <cmath>
#include <cstdlib>
#include <utility>
#include <vector>

namespace {

const std::vector<std::pair<std::string, int>>& Table() {
    static const std::vector<std::pair<std::string, int>> table = {
        {"ANY", -41},
        {"A", KEY_A}, {"B", KEY_B}, {"C", KEY_C}, {"D", KEY_D}, {"E", KEY_E},
        {"F", KEY_F}, {"G", KEY_G}, {"H", KEY_H}, {"I", KEY_I}, {"J", KEY_J},
        {"K", KEY_K}, {"L", KEY_L}, {"M", KEY_M}, {"N", KEY_N}, {"O", KEY_O},
        {"P", KEY_P}, {"Q", KEY_Q}, {"R", KEY_R}, {"S", KEY_S}, {"T", KEY_T},
        {"U", KEY_U}, {"V", KEY_V}, {"W", KEY_W}, {"X", KEY_X}, {"Y", KEY_Y},
        {"Z", KEY_Z},
        {"0", KEY_ZERO}, {"1", KEY_ONE}, {"2", KEY_TWO}, {"3", KEY_THREE},
        {"4", KEY_FOUR}, {"5", KEY_FIVE}, {"6", KEY_SIX}, {"7", KEY_SEVEN},
        {"8", KEY_EIGHT}, {"9", KEY_NINE},
        {"SPACE", KEY_SPACE}, {"ENTER", KEY_ENTER}, {"ESCAPE", KEY_ESCAPE},
        {"TAB", KEY_TAB}, {"BACKSPACE", KEY_BACKSPACE},
        {"LEFT_SHIFT", KEY_LEFT_SHIFT}, {"RIGHT_SHIFT", KEY_RIGHT_SHIFT},
        {"LEFT_CTRL", KEY_LEFT_CONTROL}, {"RIGHT_CTRL", KEY_RIGHT_CONTROL},
        {"LEFT_ALT", KEY_LEFT_ALT}, {"RIGHT_ALT", KEY_RIGHT_ALT},
        {"UP", KEY_UP}, {"DOWN", KEY_DOWN}, {"LEFT", KEY_LEFT}, {"RIGHT", KEY_RIGHT},
        {"F1", KEY_F1}, {"F2", KEY_F2}, {"F3", KEY_F3}, {"F4", KEY_F4},
        {"F5", KEY_F5}, {"F6", KEY_F6}, {"F7", KEY_F7}, {"F8", KEY_F8},
        {"F9", KEY_F9}, {"F10", KEY_F10}, {"F11", KEY_F11}, {"F12", KEY_F12},
        {"LEFT_MOUSE", -1}, {"RIGHT_MOUSE", -2}, {"MIDDLE_MOUSE", -3},
        {"MOUSE_WHEEL", -4}, {"MOUSE_X", -5}, {"MOUSE_Y", -6},
        {"GAMEPAD_FACE_UP", -7}, {"GAMEPAD_FACE_DOWN", -8},
        {"GAMEPAD_FACE_LEFT", -9}, {"GAMEPAD_FACE_RIGHT", -10},
        {"GAMEPAD_DPAD_UP", -11}, {"GAMEPAD_DPAD_DOWN", -12},
        {"GAMEPAD_DPAD_LEFT", -13}, {"GAMEPAD_DPAD_RIGHT", -14},
        {"GAMEPAD_SHOULDER_L", -15}, {"GAMEPAD_SHOULDER_R", -16},
        {"GAMEPAD_TRIGGER_L", -17}, {"GAMEPAD_TRIGGER_R", -18},
        {"GAMEPAD_SPECIAL_L", -19}, {"GAMEPAD_SPECIAL_R", -20},
        {"GAMEPAD_LEFT_THUMB", -21}, {"GAMEPAD_RIGHT_THUMB", -22},
        {"GAMEPAD_LEFT_STICK_X", -23}, {"GAMEPAD_LEFT_STICK_Y", -24},
        {"GAMEPAD_RIGHT_STICK_X", -25}, {"GAMEPAD_RIGHT_STICK_Y", -26},
        {"GAMEPAD_LEFT_STICK_UP", -27}, {"GAMEPAD_LEFT_STICK_DOWN", -28},
        {"GAMEPAD_LEFT_STICK_LEFT", -29}, {"GAMEPAD_LEFT_STICK_RIGHT", -30},
        {"GAMEPAD_RIGHT_STICK_UP", -31}, {"GAMEPAD_RIGHT_STICK_DOWN", -32},
        {"GAMEPAD_RIGHT_STICK_LEFT", -33}, {"GAMEPAD_RIGHT_STICK_RIGHT", -34},
        {"MOUSE_UP", -35}, {"MOUSE_DOWN", -36}, {"MOUSE_LEFT", -37}, {"MOUSE_RIGHT", -38},
        {"MOUSE_WHEEL_UP", -39}, {"MOUSE_WHEEL_DOWN", -40},
    };
    return table;
}

const std::pair<std::string, int>* FindEntry(const std::string& name) {
    for (const auto& entry : Table()) {
        if (entry.first == name) return &entry;
    }
    return nullptr;
}

}

int InputKeyNameToCode(const std::string& name) {
    for (const auto& entry : Table()) {
        if (entry.first == name) return entry.second;
    }
    return -1;
}

std::string InputKeyCodeToName(int code) {
    for (const auto& entry : Table()) {
        if (entry.second == code) return entry.first;
    }
    return "";
}

std::vector<std::string> GetInputKeyNames() {
    std::vector<std::string> names;
    for (const auto& entry : Table()) names.push_back(entry.first);
    return names;
}

bool InputKeyIsAnalog(const std::string& name) {
    static const std::vector<std::string> analogKeys = {
        "MOUSE_WHEEL", "MOUSE_X", "MOUSE_Y",
        "GAMEPAD_LEFT_STICK_X", "GAMEPAD_LEFT_STICK_Y",
        "GAMEPAD_RIGHT_STICK_X", "GAMEPAD_RIGHT_STICK_Y",
        "GAMEPAD_TRIGGER_L", "GAMEPAD_TRIGGER_R",
    };
    for (const std::string& k : analogKeys) if (k == name) return true;
    return false;
}

bool InputKeyIsButton(const std::string& name) {
    const auto* entry = FindEntry(name);
    if (!entry) return false;
    if (InputKeyIsAnalog(name)) return false;
    const int code = entry->second;
    return code >= 0 || (code <= -1 && code >= -3) || (code <= -7 && code >= -22);
}

bool InputKeyClaimsDevice(const std::string& name) {
    if (name == "ANY" || name == "MOUSE_WHEEL_UP" || name == "MOUSE_WHEEL_DOWN") return false;
    return !InputKeyIsAnalog(name);
}

void CollectDownInputButtons(std::vector<std::string>& out) {
    out.clear();
    float axis = 0.0f;
    for (const auto& entry : Table()) {
        if (!InputKeyIsButton(entry.first)) continue;
        if (entry.first.rfind("GAMEPAD_", 0) == 0) continue;
        if (PollInputKey(entry.first, axis)) out.push_back(entry.first);
    }
    for (int pad = 0; pad < 4; pad++) {
        if (!IsGamepadAvailable(pad)) continue;
        for (const auto& entry : Table()) {
            if (!InputKeyIsButton(entry.first)) continue;
            if (entry.first.rfind("GAMEPAD_", 0) != 0) continue;
            if (!PollInputKey(entry.first, axis, pad)) continue;
            bool known = false;
            for (const std::string& name : out) if (name == entry.first) { known = true; break; }
            if (!known) out.push_back(entry.first);
        }
    }
}

bool PollInputKeyOnDevices(const std::string& keyName, const std::vector<std::string>& devices, float& outAxis) {
    outAxis = 0.0f;
    if (keyName == "ANY") {
        std::vector<std::string> down;
        CollectDownInputButtons(down, devices);
        if (!down.empty()) outAxis = 1.0f;
        return !down.empty();
    }
    bool held = false;
    for (const std::string& device : devices) {
        int gamepadIndex = 0;
        if (!InputKeyBelongsToDevice(keyName, device, gamepadIndex)) continue;
        float raw = 0.0f;
        if (!PollInputKey(keyName, raw, gamepadIndex)) continue;
        held = true;
        if (std::fabs(raw) > std::fabs(outAxis)) outAxis = raw;
    }
    return held;
}

void CollectDownInputButtons(std::vector<std::string>& out, const std::vector<std::string>& devices) {
    out.clear();
    float axis = 0.0f;
    for (const auto& entry : Table()) {
        if (entry.first == "ANY" || !InputKeyIsButton(entry.first)) continue;
        if (PollInputKeyOnDevices(entry.first, devices, axis)) out.push_back(entry.first);
    }
}

bool PollInputKey(const std::string& keyName, float& outAxis, int gamepadIndex) {
    outAxis = 0.0f;
    bool held = false;

    if (keyName == "ANY") {
        std::vector<std::string> down;
        CollectDownInputButtons(down);
        held = !down.empty();
        outAxis = held ? 1.0f : 0.0f;
    } else if (keyName == "LEFT_MOUSE") {
        held = IsMouseButtonDown(MOUSE_BUTTON_LEFT);
        outAxis = held ? 1.0f : 0.0f;
    } else if (keyName == "RIGHT_MOUSE") {
        held = IsMouseButtonDown(MOUSE_BUTTON_RIGHT);
        outAxis = held ? 1.0f : 0.0f;
    } else if (keyName == "MIDDLE_MOUSE") {
        held = IsMouseButtonDown(MOUSE_BUTTON_MIDDLE);
        outAxis = held ? 1.0f : 0.0f;
    } else if (keyName == "MOUSE_WHEEL") {
        outAxis = GetMouseWheelMove();
        if (outAxis > 1.0f) outAxis = 1.0f;
        if (outAxis < -1.0f) outAxis = -1.0f;
        held = outAxis != 0.0f;
    } else if (keyName == "MOUSE_WHEEL_UP") {
        float wheel = GetMouseWheelMove();
        outAxis = wheel > 0.0f ? (wheel > 1.0f ? 1.0f : wheel) : 0.0f;
        held = outAxis > 0.0f;
    } else if (keyName == "MOUSE_WHEEL_DOWN") {
        float wheel = GetMouseWheelMove();
        outAxis = wheel < 0.0f ? (wheel < -1.0f ? 1.0f : -wheel) : 0.0f;
        held = outAxis > 0.0f;
    } else if (keyName == "MOUSE_X") {
        outAxis = GetMouseDelta().x * -1.0f;
        held = outAxis != 0.0f;
    } else if (keyName == "MOUSE_Y") {
        outAxis = GetMouseDelta().y * -1.0f;
        held = outAxis != 0.0f;
    } else if (keyName == "MOUSE_UP") {
        float dy = GetMouseDelta().y;
        outAxis = dy < 0.0f ? -dy : 0.0f;
        held = outAxis > 0.0f;
    } else if (keyName == "MOUSE_DOWN") {
        float dy = GetMouseDelta().y;
        outAxis = dy > 0.0f ? dy : 0.0f;
        held = outAxis > 0.0f;
    } else if (keyName == "MOUSE_LEFT") {
        float dx = GetMouseDelta().x;
        outAxis = dx < 0.0f ? -dx : 0.0f;
        held = outAxis > 0.0f;
    } else if (keyName == "MOUSE_RIGHT") {
        float dx = GetMouseDelta().x;
        outAxis = dx > 0.0f ? dx : 0.0f;
        held = outAxis > 0.0f;
    } else if (keyName.rfind("GAMEPAD_", 0) == 0) {
        const int pad = gamepadIndex;
        bool avail = IsGamepadAvailable(pad);
        if (keyName == "GAMEPAD_FACE_UP")         { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_UP); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_FACE_DOWN")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_DOWN); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_FACE_LEFT")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_LEFT); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_FACE_RIGHT") { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_FACE_RIGHT); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_DPAD_UP")    { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_UP); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_DPAD_DOWN")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_DOWN); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_DPAD_LEFT")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_LEFT); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_DPAD_RIGHT") { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_FACE_RIGHT); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_SHOULDER_L") { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_TRIGGER_1); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_SHOULDER_R") { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_TRIGGER_1); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_SPECIAL_L")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_MIDDLE_LEFT); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_SPECIAL_R")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_MIDDLE_RIGHT); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_LEFT_THUMB")  { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_LEFT_THUMB); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_RIGHT_THUMB") { held = avail && IsGamepadButtonDown(pad, GAMEPAD_BUTTON_RIGHT_THUMB); outAxis = held ? 1.0f : 0.0f; }
        else if (keyName == "GAMEPAD_LEFT_STICK_X")  { outAxis = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X)  : 0.0f; held = fabsf(outAxis) > 0.1f; }
        else if (keyName == "GAMEPAD_LEFT_STICK_Y")  { outAxis = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y)  : 0.0f; held = fabsf(outAxis) > 0.1f; }
        else if (keyName == "GAMEPAD_RIGHT_STICK_X") { outAxis = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_X) : 0.0f; held = fabsf(outAxis) > 0.1f; }
        else if (keyName == "GAMEPAD_RIGHT_STICK_Y") { outAxis = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_Y) : 0.0f; held = fabsf(outAxis) > 0.1f; }
        else if (keyName == "GAMEPAD_TRIGGER_L") { outAxis = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_TRIGGER)  : 0.0f; held = outAxis > 0.1f; }
        else if (keyName == "GAMEPAD_TRIGGER_R") { outAxis = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_TRIGGER) : 0.0f; held = outAxis > 0.1f; }
        else if (keyName == "GAMEPAD_LEFT_STICK_UP")     { float y = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y)  : 0.0f; outAxis = y < -0.1f ? -y : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_LEFT_STICK_DOWN")   { float y = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_Y)  : 0.0f; outAxis = y > 0.1f ? y : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_LEFT_STICK_LEFT")   { float x = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X)  : 0.0f; outAxis = x < -0.1f ? -x : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_LEFT_STICK_RIGHT")  { float x = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_LEFT_X)  : 0.0f; outAxis = x > 0.1f ? x : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_RIGHT_STICK_UP")    { float y = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_Y) : 0.0f; outAxis = y < -0.1f ? -y : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_RIGHT_STICK_DOWN")  { float y = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_Y) : 0.0f; outAxis = y > 0.1f ? y : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_RIGHT_STICK_LEFT")  { float x = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_X) : 0.0f; outAxis = x < -0.1f ? -x : 0.0f; held = outAxis > 0.0f; }
        else if (keyName == "GAMEPAD_RIGHT_STICK_RIGHT") { float x = avail ? GetGamepadAxisMovement(pad, GAMEPAD_AXIS_RIGHT_X) : 0.0f; outAxis = x > 0.1f ? x : 0.0f; held = outAxis > 0.0f; }
    } else {
        int key = InputKeyNameToCode(keyName);
        held = key != 0 && IsKeyDown(key);
        outAxis = held ? 1.0f : 0.0f;
    }

    return held;
}

bool IsCtrlKeyDown() {
    return IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
}

bool IsAltKeyDown() {
    return IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
}

bool IsShiftKeyDown() {
    return IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
}

bool InputKeyCodeIsModifier(int keyCode) {
    return keyCode == KEY_LEFT_CONTROL || keyCode == KEY_RIGHT_CONTROL ||
           keyCode == KEY_LEFT_ALT || keyCode == KEY_RIGHT_ALT ||
           keyCode == KEY_LEFT_SHIFT || keyCode == KEY_RIGHT_SHIFT;
}

bool InputKeyBelongsToDevice(const std::string& keyName, const std::string& device, int& outGamepadIndex) {
    if (keyName == "ANY") return device == "Keyboard+Mouse" || device.rfind("Gamepad ", 0) == 0;

    bool isGamepadKey = keyName.rfind("GAMEPAD_", 0) == 0;

    if (device == "Keyboard+Mouse") return !isGamepadKey;

    if (device.rfind("Gamepad ", 0) == 0) {
        if (!isGamepadKey) return false;
        outGamepadIndex = atoi(device.c_str() + 8);
        return true;
    }

    return false; // Unclaimed, or unrecognized device: no input
}
