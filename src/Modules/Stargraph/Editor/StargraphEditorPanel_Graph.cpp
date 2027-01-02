#include "Runtime/EngineClasses.h"
#include "Modules/Stargraph/ObjectPinRef.h"
#include "Runtime/ActorClassCache.h"
#include "Editor/LevelItems.h"
#include "Core/KeyLayout.h"
#include "NodeTooltip.h"
#include "StargraphEditorPanel.h"
#include "Modules/Stargraph/NodeRegistry.h"
#include "Modules/Stargraph/ComponentRefs.h"
#include "Modules/Stargraph/ObjectEvents.h"
#include "Core/InputKeyNames.h"
#include "Modules/Stargraph/StargraphAssetCache.h"
#include "Core/ObjectKindRegistry.h"
#include "Core/SafeParse.h"
#include "Editor/UITheme.h"
#include "Editor/BasicActorDefs.h"
#include "Core/Widgets/DragDropController.h"
#include "Core/Widgets/WidgetInput.h"
#include "Core/Widgets/Widget.h"
#include "Core/Widgets/WidgetElement.h"
#include "Core/Widgets/TextElement.h"
#include "raymath.h"
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <sstream>

static const std::vector<std::pair<std::string, std::string>>& BasicActorClassPickerEntries() {
    static const std::vector<std::pair<std::string, std::string>> entries = [] {
        std::vector<std::pair<std::string, std::string>> list;
        for (const BasicActorDef& def : GetBasicActorDefs()) list.emplace_back(def.label, def.kindName);
        return list;
    }();
    return entries;
}

static bool IsTimerFunctionNameNode(const std::string& type) {
    return type == "Timer_By_Function_Name" || type == "Pause_Timer_By_Function_Name" ||
           type == "Resume_Timer_By_Function_Name" || type == "Clear_Timer_By_Function_Name";
}

static const std::string kBoundElementEventPrefix = "Bound_Element_Event:";

static std::string NodeMenuDisplayLabel(const std::string& rawType) {
    if (rawType.rfind(kBoundElementEventPrefix, 0) == 0) {
        std::string rest = rawType.substr(kBoundElementEventPrefix.size());
        size_t separator = rest.find(':');
        if (separator != std::string::npos) {
            std::string classLabel = "Element";
            if (const NodeTemplate* boundTemplate = NodeRegistry::Get().GetTemplate(rest.substr(0, separator))) {
                classLabel = boundTemplate->boundElementClass;
                const std::string suffix = "Element";
                if (classLabel.size() > suffix.size() &&
                    classLabel.compare(classLabel.size() - suffix.size(), suffix.size(), suffix) == 0) {
                    classLabel.resize(classLabel.size() - suffix.size());
                }
            }
            return classLabel + " Event " + rest.substr(separator + 1);
        }
    }
    if (const NodeTemplate* labelTemplate = NodeRegistry::Get().GetTemplate(rawType)) {
        if (!labelTemplate->menuLabel.empty()) return labelTemplate->menuLabel;
    }
    std::string display = rawType;
    if (display.rfind("Call_Custom_Event:", 0) == 0) {
        display = "Event " + display.substr(18);
    } else if (display.rfind("Call_Function:", 0) == 0) {
        display = "Function " + display.substr(14);
    } else if (display.rfind("Call_Actor_Function:", 0) == 0) {
        display = "Function " + display.substr(20);
    } else if (display.rfind("Input_Mapping:", 0) == 0) {
        display = "Key " + display.substr(14);
    } else if (display.rfind("Get_External_Var:", 0) == 0) {
        display = "Get " + display.substr(17);
    } else if (display.rfind("Set_External_Var:", 0) == 0) {
        display = "Set " + display.substr(17);
    } else if (display.rfind("Get_External_Component:", 0) == 0) {
        display = "Get " + display.substr(23);
    }
    for (char& c : display) if (c == '_') c = ' ';
    return display;
}

static bool IsActorOnlyNode(const NodeTemplate& t) {
    if (t.category == "Physics" || t.category == "Collision" || t.category == "Mesh") return true;
    if (t.category != "Actor") return false;
    for (const char* word : { "Position", "Location", "Rotation", "Scale", "Velocity", "Movement", "Impulse", "Attach", "Detach",
                              "Forward", "Right_Vector", "Up_Vector", "Control", "Mass", "Acceleration", "Braking", "Destroy" }) {
        if (t.type.find(word) != std::string::npos) return true;
    }
    return false;
}

static std::vector<ComponentDecl> InheritedComponentsOf(const std::string& parentClass) {
    std::vector<ComponentDecl> out;
    if (!ActorClassCache::IsClassPath(parentClass)) return ActorClassCache::Get().InheritedComponents(parentClass);
    for (const ActorAssetData* level : ActorClassCache::Get().ResolveChain(parentClass).levels)
        out.insert(out.end(), level->components.begin(), level->components.end());
    return out;
}

static ClassSignature InheritedSignatureOf(const std::string& parentClass) {
    if (!ActorClassCache::IsClassPath(parentClass)) return ClassSignature();
    return ActorClassCache::Get().GetSignature(parentClass);
}

static PinType PinTypeOf(const SigType& type) {
    switch (type.kind) {
        case SigKind::Bool: return PinType::Boolean;
        case SigKind::Int: return PinType::Integer;
        case SigKind::Float: return PinType::Float;
        case SigKind::String: return PinType::String;
        case SigKind::Vec3: return PinType::Vec3;
        case SigKind::Rotator: return PinType::Rotator;
        case SigKind::Object: return PinType::Object;
        default: return PinType::None;
    }
}

static void AddSignaturePins(Stargraph& graph, Node& node, bool isOutput, const std::vector<SigParam>& params) {
    int index = 0;
    for (const SigParam& param : params) {
        const std::string name = param.name.empty() ? "Return Value " + std::to_string(++index) : param.name;
        const PinType type = PinTypeOf(param.type);
        if (type == PinType::None || param.type.isArray) continue;
        graph.AddDynamicPin(node, isOutput, name, type);
        for (Pin& p : isOutput ? node.outputs : node.inputs)
            if (p.name == name) p.objectKind = param.type.objectKind;
    }
}

static const std::vector<std::pair<std::string, std::string>>& QueryClassPickerEntries() {
    static const std::vector<std::pair<std::string, std::string>> entries = [] {
        std::vector<std::pair<std::string, std::string>> list = BasicActorClassPickerEntries();
        for (const char* base : { "Actor", "Player" }) {
            const bool listed = std::any_of(list.begin(), list.end(), [base](const auto& entry) { return entry.second == base; });
            if (!listed) list.emplace_back(base, base);
        }
        return list;
    }();
    return entries;
}

static std::string EffectivePinObjectKind(const Node* node, const Pin& pin) {
    if (!node) return pin.objectKind;
    if (pin.isOutput && !node->componentClass.empty()) return node->componentClass;
    if ((pin.type == PinType::Object || pin.type == PinType::Array) && pin.isOutput && Stargraph::IsClassTypedNode(node->type) &&
        (pin.name == "As" || pin.name == "Out" || pin.name == "Current Actor" || pin.name == "Spawned Actor" || pin.name == "Actors")) {
        for (const Pin& in : node->inputs) {
            if (in.name == "Class" && !in.defaultValue.empty()) return in.defaultValue;
        }
    }
    return pin.objectKind;
}

Color StargraphEditorPanel::GetPinColor(PinType type) const {
    switch (type) {
        case PinType::Exec:    return {255, 255, 255, 255};
        case PinType::Boolean: return {140,  20,  20, 255};
        case PinType::Integer: return {  0, 189, 189, 255};
        case PinType::Float:   return { 90, 195,  90, 255};
        case PinType::String:  return {200,   0, 200, 255};
        case PinType::Vec3:    return {231, 191,  18, 255};
        case PinType::Rotator: return {172,  89, 227, 255};
        case PinType::Object:  return {  0, 140, 255, 255};
        case PinType::Wildcard: return {180, 180, 180, 255};
        default:               return {120, 120, 120, 255};
    }
}

Color StargraphEditorPanel::GetPinColor(const Pin& pin) const {
    if (pin.type == PinType::Array) return GetPinColor(pin.elementType == PinType::None ? PinType::Wildcard : pin.elementType);
    return GetPinColor(pin.type);
}

static const float kCollapseBarHeight = 10.0f;
static const float kRerouteWidth = 40.0f;
static const float kRerouteHeight = 24.0f;

static bool IsRerouteNode(const Node& node) {
    return node.type == "Reroute";
}

static int ScaledTextSize(float baseSize, float zoom) {
    return (int)roundf(baseSize * zoom);
}

static void DrawNodeText(const char* text, float x, float y, int baseSize, float zoom, Color color) {
    int size = ScaledTextSize((float)baseSize, zoom);
    if (size < 4) return;
    DrawText(text, (int)roundf(x), (int)roundf(y), size, color);
}

static void DrawPinShape(Vector2 center, float radius, Color color, bool filled, bool isArray) {
    if (isArray) {
        Rectangle box = {center.x - radius, center.y - radius, radius * 2.0f, radius * 2.0f};
        if (filled) {
            DrawRectangleRec(box, color);
        } else {
            DrawRectangleRec(box, {40, 40, 42, 255});
            DrawRectangleLinesEx(box, 1.0f, color);
        }
    } else if (filled) {
        DrawCircleV(center, radius, color);
    } else {
        DrawCircleV(center, radius, {40, 40, 42, 255});
        DrawCircleLinesV(center, radius, color);
    }
}

static void ApplyVariableToPin(Pin& pin, const Variable& var) {
    if (var.isArray) {
        pin.type = PinType::Array;
        pin.elementType = var.type;
    } else {
        pin.type = var.type;
    }
    pin.objectKind = var.objectKind;
}

static bool ArrayElementsCompatible(const Pin& a, const Pin& b) {
    if (a.elementType == PinType::Wildcard || b.elementType == PinType::Wildcard) return true;
    return a.elementType == b.elementType;
}

namespace {

bool HidesNamePin(const Node& node, const Pin& pin) {
    return pin.name == "Variable_Name" && node.type != "Set_Widget_Variable";
}

}

Color StargraphEditorPanel::GetNodeHeaderColor(const Node& node) const {
    const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate(node.type);
    if (tmpl && tmpl->isEvent) return {130, 20, 20, 255};
    return {15, 60, 120, 255};
}

float StargraphEditorPanel::GetNodeHeight(const Node& node) const {
    if (IsRerouteNode(node)) return kRerouteHeight;
    if (IsPrimitiveNode(node)) return GetPrimitiveNodeHeight();
    size_t visibleInputs = 0;
    for (const Pin& pin : node.inputs) {
        if (HidesNamePin(node, pin)) continue;
        if (pin.name == "Component_Name") continue;
        if (ActiveGraph().IsPinHidden(node, pin)) continue;
        visibleInputs++;
    }
    size_t visibleOutputs = 0;
    for (const Pin& pin : node.outputs) {
        if (ActiveGraph().IsPinHidden(node, pin)) continue;
        visibleOutputs++;
    }
    size_t rows = std::max(visibleInputs, visibleOutputs);
    for (const Pin& pin : node.inputs) {
        if (HidesNamePin(node, pin)) continue;
        if (pin.name == "Component_Name") continue;
        if (ActiveGraph().IsPinHidden(node, pin)) continue;
        if (pin.type != PinType::Exec && pin.type != PinType::Array) {
            bool linked = false;
            for (const Link& lk : ActiveGraph().GetLinks()) {
                if (lk.inputPinId == pin.id) { linked = true; break; }
            }
            if (!linked) rows++;
        }
    }
    float collapseBar = ActiveGraph().HasCollapsiblePins(node) ? kCollapseBarHeight : 0.0f;
    return headerHeight + rows * pinHeight + 6 + collapseBar;
}

float StargraphEditorPanel::GetNodeWidth(const Node& node) const {
    std::string displayTitle = node.title;
    for (char& c : displayTitle) if (c == '_') c = ' ';
    float titleW = (float)MeasureText(displayTitle.c_str(), 13);

    if (IsRerouteNode(node)) return kRerouteWidth;

    if (IsPrimitiveNode(node)) {
        float needed = 16.0f + titleW + pinRadius * 2.0f + 16.0f;
        return minNodeWidth > needed ? minNodeWidth : needed;
    }

    float maxInputLabelW = 0.0f;
    for (const Pin& pin : node.inputs) {
        if (HidesNamePin(node, pin)) continue;
        if (pin.name == "Component_Name") continue;
        if (pin.type == PinType::Exec) continue;
        if (ActiveGraph().IsPinHidden(node, pin)) continue;
        float w = (float)MeasureText(pin.name.c_str(), 12);
        if (w > maxInputLabelW) maxInputLabelW = w;
    }

    float maxOutputLabelW = 0.0f;
    for (const Pin& pin : node.outputs) {
        if (ActiveGraph().IsPinHidden(node, pin)) continue;
        float w = (float)MeasureText(pin.name.c_str(), 12);
        if (w > maxOutputLabelW) maxOutputLabelW = w;
    }

    float rowNeeded = 0.0f;
    if (maxInputLabelW > 0.0f || maxOutputLabelW > 0.0f) {
        rowNeeded = (pinRadius * 2.0f + 20.0f) + maxInputLabelW + 24.0f +
                    maxOutputLabelW + (pinRadius * 2.0f + 12.0f);
    }

    float titleNeeded = 16.0f + titleW;

    float needed = rowNeeded > titleNeeded ? rowNeeded : titleNeeded;
    return minNodeWidth > needed ? minNodeWidth : needed;
}

bool StargraphEditorPanel::IsPrimitiveNode(const Node& node) const {
    return node.type == "Get_Variable" || node.type == "Get_Component" || node.type == "Get_Saved_Variable";
}

float StargraphEditorPanel::GetPrimitiveNodeHeight() const {
    return primitiveNodeHeight;
}

Vector2 StargraphEditorPanel::GetPinPos(const Node& node, const Pin& pin) const {
    float nodeX = graphArea.x + node.posX * canvasState.zoom + canvasState.scroll.x;
    float nodeY = graphArea.y + node.posY * canvasState.zoom + canvasState.scroll.y;
    float nodeH = GetNodeHeight(node) * canvasState.zoom;

    if (IsRerouteNode(node)) {
        return {nodeX + GetNodeWidth(node) * canvasState.zoom * 0.5f, nodeY + nodeH * 0.5f};
    }

    if (IsPrimitiveNode(node)) {
        float scaledRadius = pinRadius * canvasState.zoom;
        if (pin.isInput) {
            return {nodeX + scaledRadius + 2, nodeY + nodeH * 0.5f};
        } else {
            return {nodeX + GetNodeWidth(node) * canvasState.zoom - scaledRadius - 6, nodeY + nodeH * 0.5f};
        }
    }

    float scaledPinHeight = pinHeight * canvasState.zoom;
    float y = nodeY + headerHeight * canvasState.zoom + scaledPinHeight * 0.5f;
    for (const Pin& p : node.inputs) {
        if (HidesNamePin(node, p)) continue;
        if (p.name == "Component_Name") continue;
        if (ActiveGraph().IsPinHidden(node, p)) continue;
        if (p.id == pin.id) return {nodeX + pinRadius * canvasState.zoom + 2, y};
        y += scaledPinHeight;
        if (p.type != PinType::Exec && p.type != PinType::Array) {
            bool linked = false;
            for (const Link& lk : ActiveGraph().GetLinks()) {
                if (lk.inputPinId == p.id) { linked = true; break; }
            }
            if (!linked) y += scaledPinHeight;
        }
    }
    y = nodeY + headerHeight * canvasState.zoom + scaledPinHeight * 0.5f;
    for (const Pin& p : node.outputs) {
        if (ActiveGraph().IsPinHidden(node, p)) continue;
        if (p.id == pin.id) return {nodeX + GetNodeWidth(node) * canvasState.zoom - pinRadius * canvasState.zoom - 2, y};
        y += scaledPinHeight;
    }
    return {0, 0};
}

bool StargraphEditorPanel::PinsCompatible(int outputPinId, int inputPinId) const {
    const Pin* out = nullptr;
    const Pin* in = nullptr;
    const Node* outNode = nullptr;
    const Node* inNode = nullptr;
    for (const Node& node : ActiveGraph().GetNodes()) {
        for (const Pin& pin : node.outputs) if (pin.id == outputPinId) { out = &pin; outNode = &node; }
        for (const Pin& pin : node.inputs)  if (pin.id == inputPinId)  { in  = &pin; inNode = &node; }
    }
    if (!out || !in) return false;
    if (out->fieldOnly || in->fieldOnly) return false;
    if (outNode == inNode && IsRerouteNode(*outNode)) return false;
    if ((IsRerouteNode(*outNode) && out->type == PinType::Wildcard) || (IsRerouteNode(*inNode) && in->type == PinType::Wildcard)) return true;
    if (out->type == PinType::Array || in->type == PinType::Array) {
        if (out->type != PinType::Array || in->type != PinType::Array) return false;
        if (out->elementType == PinType::Wildcard || in->elementType == PinType::Wildcard) return true;
        if (out->elementType != in->elementType) return false;
        if (out->elementType == PinType::Object) {
            return ObjectKindRegistry::Get().IsCompatible(EffectivePinObjectKind(outNode, *out), EffectivePinObjectKind(inNode, *in));
        }
        return true;
    }
    if (out->type == PinType::Wildcard || in->type == PinType::Wildcard) return true;
    if (out->type != in->type) return false;
    if (out->type == PinType::Object) {
        if (ObjectPinRef::IsMemberTarget(inNode->type, in->name) && EngineClasses::IsObjectKind(EffectivePinObjectKind(outNode, *out))) return true;
        return ObjectKindRegistry::Get().IsCompatible(EffectivePinObjectKind(outNode, *out), EffectivePinObjectKind(inNode, *in));
    }
    return true;
}

static const char* StringConversionNodeType(PinType from) {
    switch (from) {
        case PinType::Float:   return "Float_To_String";
        case PinType::Integer: return "Int_To_String";
        case PinType::Boolean: return "Bool_To_String";
        case PinType::Vec3:    return "Vec3_To_String";
        case PinType::Rotator: return "Rotator_To_String";
        default: return nullptr;
    }
}

bool StargraphEditorPanel::ConnectPins(int outputPinId, int inputPinId) {
    if (ActiveGraph().HasLink(outputPinId, inputPinId)) return false;

    if (PinsCompatible(outputPinId, inputPinId)) {
        for (int other : ActiveGraph().ReplaceLinksForConnection(outputPinId, inputPinId)) {
            RefreshWildcardPins(ActiveGraph().FindNodeByPinId(other));
        }
        ActiveGraph().AddLink({outputPinId, inputPinId});
        RefreshWildcardPins(ActiveGraph().FindNodeByPinId(outputPinId));
        RefreshWildcardPins(ActiveGraph().FindNodeByPinId(inputPinId));
        return true;
    }

    Node* outNode = ActiveGraph().FindNodeByPinId(outputPinId);
    Node* inNode = ActiveGraph().FindNodeByPinId(inputPinId);
    if (!outNode || !inNode) return false;
    Pin* outPin = nullptr;
    Pin* inPin = nullptr;
    for (Pin& p : outNode->outputs) if (p.id == outputPinId) { outPin = &p; break; }
    for (Pin& p : inNode->inputs) if (p.id == inputPinId) { inPin = &p; break; }
    if (!outPin || !inPin || inPin->type != PinType::String) return false;

    const char* conversionType = StringConversionNodeType(outPin->type);
    if (!conversionType || !NodeRegistry::Get().GetTemplate(conversionType)) return false;

    Vector2 inputPinWorld = GraphCanvas::ScreenToWorld(canvasState, graphArea, GetPinPos(*inNode, *inPin));
    const float inNodeX = inNode->posX;

    Node* conversion = ActiveGraph().CreateNode(conversionType);
    if (!conversion) return false;

    int valuePinId = -1, resultPinId = -1;
    for (const Pin& p : conversion->inputs) if (p.name == "Value") { valuePinId = p.id; break; }
    for (const Pin& p : conversion->outputs) if (p.name == "Result") { resultPinId = p.id; break; }
    if (valuePinId == -1 || resultPinId == -1) {
        ActiveGraph().RemoveNode(std::stoi(conversion->id));
        return false;
    }

    Vector2 position = GraphCanvas::SnapToGrid({
        inNodeX - GetNodeWidth(*conversion) - 48.0f,
        inputPinWorld.y - headerHeight - pinHeight * 0.5f
    });
    conversion->posX = position.x;
    conversion->posY = position.y;

    for (int other : ActiveGraph().ReplaceLinksForConnection(resultPinId, inputPinId)) {
        RefreshWildcardPins(ActiveGraph().FindNodeByPinId(other));
    }
    ActiveGraph().AddLink({outputPinId, valuePinId});
    ActiveGraph().AddLink({resultPinId, inputPinId});
    RefreshWildcardPins(ActiveGraph().FindNodeByPinId(outputPinId));
    return true;
}

void StargraphEditorPanel::TryCompleteLink(int pinId, bool onInput) {
    if (linkFromPin == -1) return;

    int outputPinId = linkFromIsOutput ? linkFromPin : pinId;
    int inputPinId  = linkFromIsOutput ? pinId       : linkFromPin;

    if (!ConnectPins(outputPinId, inputPinId)) { CancelLink(); return; }
    isDirty = true;

    for (int extraPinId : rerouteExtraPins) {
        int extraOutputPinId = linkFromIsOutput ? extraPinId : pinId;
        int extraInputPinId  = linkFromIsOutput ? pinId       : extraPinId;
        ConnectPins(extraOutputPinId, extraInputPinId);
    }

    CancelLink();
}

void StargraphEditorPanel::CloseNodeMenu() {
    nodeMenuOpen = false;
    filterCompatibleWithPin = -1;
    if (nodeMenuSearchField && nodeMenuSearchField->isEditing) nodeMenuSearchField->OnDeselected();
}

void StargraphEditorPanel::CancelLink() {
    linkFromPin = -1;
    linkFromIsOutput = false;
    rerouteExtraPins.clear();
}

void StargraphEditorPanel::RemoveLinkFromPin(int pinId) {
    std::vector<int> otherPinIds;
    for (const Link& lk : ActiveGraph().GetLinks()) {
        if (lk.inputPinId == pinId) otherPinIds.push_back(lk.outputPinId);
        else if (lk.outputPinId == pinId) otherPinIds.push_back(lk.inputPinId);
    }
    ActiveGraph().RemoveLink(pinId);
    isDirty = true;
    RefreshWildcardPins(ActiveGraph().FindNodeByPinId(pinId));
    for (int otherPinId : otherPinIds) RefreshWildcardPins(ActiveGraph().FindNodeByPinId(otherPinId));
}

void StargraphEditorPanel::OpenNodeContextMenu(Node& node) {
    int id = std::stoi(node.id);
    bool inSelection = id == selectedNodeId || std::find(selectedNodeIds.begin(), selectedNodeIds.end(), id) != selectedNodeIds.end();
    if (!inSelection) {
        selectedNodeIds.clear();
        selectedNodeId = id;
    }
    selectedVariableIndex = -1;
    lastValidVariableIndex = -1;
    selectedFunctionIndex = -1;
    lastValidFunctionIndex = -1;
    selectedLocalVariableIndex = -1;
    lastValidLocalVariableIndex = -1;
    actorEditor.ClearSelection();
    nodeContextNodeId = id;

    std::vector<int> targets = selectedNodeIds;
    if (selectedNodeId != -1 && std::find(targets.begin(), targets.end(), selectedNodeId) == targets.end()) targets.push_back(selectedNodeId);

    bool onlyEntry = true;
    bool anyLink = false;
    for (int targetId : targets) {
        Node* target = ActiveGraph().FindNodeById(targetId);
        if (!target) continue;
        if (target->type != "Function_Entry") onlyEntry = false;
        for (const Link& lk : ActiveGraph().GetLinks()) {
            for (const Pin& p : target->inputs)  if (p.id == lk.inputPinId) anyLink = true;
            for (const Pin& p : target->outputs) if (p.id == lk.outputPinId) anyLink = true;
        }
    }

    std::vector<ChoiceOption> choices;
    nodeContextActions.clear();
    auto add = [&](const std::string& label, bool enabled, const std::string& reason) {
        ChoiceOption option;
        option.label = label;
        option.enabled = enabled;
        option.disabledReason = reason;
        choices.push_back(option);
        nodeContextActions.push_back(label);
    };
    add("Copy", true, "");
    add("Duplicate", true, "");
    add("Delete", !onlyEntry, "The entry node can't be deleted");
    add("Break Links", anyLink, "");
    if (node.type == "Call_Custom_Event" || node.type == "Call_Function") {
        bool found = false;
        const std::string pinName = node.type == "Call_Function" ? "Function Name" : "Event Name";
        for (const Pin& p : node.inputs) {
            if (p.name != pinName) continue;
            std::string target = p.defaultValue.c_str();
            found = node.type == "Call_Function" ? graph.FindFunction(target) != nullptr : graph.FindCustomEventByName(target) != nullptr;
        }
        add("Refresh Pins", found, node.type == "Call_Function" ? "Function not found" : "Event not found");
    }
    nodeContextMenu.Open(GetMousePosition(), 130.0f, choices);
}

void StargraphEditorPanel::RefreshCallEventPins(Node& n) {
    graph.RefreshCallEventPins(n, ActiveGraph());
    isDirty = true;
}

void StargraphEditorPanel::RefreshCallFunctionPins(Node& n) {
    graph.RefreshCallFunctionPins(n, ActiveGraph());
    isDirty = true;
}

void StargraphEditorPanel::BreakNodeLinks(Node& node) {
    std::vector<int> pinIds;
    for (const Pin& p : node.inputs) pinIds.push_back(p.id);
    for (const Pin& p : node.outputs) pinIds.push_back(p.id);

    std::vector<int> otherPins;
    for (const Link& lk : ActiveGraph().GetLinks()) {
        for (int id : pinIds) {
            if (lk.inputPinId == id) otherPins.push_back(lk.outputPinId);
            if (lk.outputPinId == id) otherPins.push_back(lk.inputPinId);
        }
    }
    for (int id : pinIds) ActiveGraph().RemoveLink(id);
    isDirty = true;
    RefreshWildcardPins(&node);
    for (int other : otherPins) RefreshWildcardPins(ActiveGraph().FindNodeByPinId(other));
}

void StargraphEditorPanel::RemoveSpecificLink(int outputPinId, int inputPinId) {
    ActiveGraph().RemoveSpecificLink(outputPinId, inputPinId);
    isDirty = true;
    RefreshWildcardPins(ActiveGraph().FindNodeByPinId(outputPinId));
    RefreshWildcardPins(ActiveGraph().FindNodeByPinId(inputPinId));
}

void StargraphEditorPanel::BeginReroute(int pinId) {
    std::vector<int> otherPinIds;
    for (const Link& lk : ActiveGraph().GetLinks()) {
        if (lk.outputPinId == pinId) otherPinIds.push_back(lk.inputPinId);
        else if (lk.inputPinId == pinId) otherPinIds.push_back(lk.outputPinId);
    }
    if (otherPinIds.empty()) return;

    RemoveLinkFromPin(pinId);

    linkFromPin = otherPinIds[0];
    linkFromIsOutput = false;
    for (const Node& n : ActiveGraph().GetNodes()) {
        for (const Pin& p : n.outputs) if (p.id == linkFromPin) { linkFromIsOutput = true; break; }
        for (const Pin& p : n.inputs)  if (p.id == linkFromPin) { linkFromIsOutput = false; break; }
    }

    rerouteExtraPins.assign(otherPinIds.begin() + 1, otherPinIds.end());
}

void StargraphEditorPanel::RefreshWildcardPins(Node* node) {
    if (!node) return;
    ActiveGraph().RefreshWildcardPins(node);
}

namespace {

struct ClipPin {
    std::string name;
    bool isInput = true;
    bool hasType = false;
    PinType type = PinType::None;
    std::string kind;
    bool hasElementType = false;
    PinType elementType = PinType::None;
    bool hasValue = false;
    std::string value;
};

struct ClipNode {
    std::string type;
    std::string title;
    float posX = 0, posY = 0;
    std::string componentClass;
    ReplicationMode replication = ReplicationMode::Local;
    bool unreliable = false;
    bool anyone = false;
    bool hasExecCases = false;
    std::vector<std::string> execCases;
    std::vector<ClipPin> pins;
};

struct ClipLink {
    int fromNode = -1;
    std::string fromPin;
    int toNode = -1;
    std::string toPin;
};

struct PinLocation {
    const Node* node = nullptr;
    const Pin* pin = nullptr;
};

std::string EscapeClipValue(const std::string& text) {
    std::string out;
    for (char c : text) {
        if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else out += c;
    }
    return out;
}

std::string UnescapeClipValue(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '\\' && i + 1 < text.size()) {
            char next = text[++i];
            if (next == 'n') out += '\n';
            else if (next == 'r') out += '\r';
            else out += next;
        } else {
            out += text[i];
        }
    }
    return out;
}

std::string ClipPinTypeToString(PinType type) {
    return type == PinType::Wildcard ? "Wildcard" : PinTypeToString(type);
}

PinType ClipPinTypeFromString(const std::string& text) {
    return text == "Wildcard" ? PinType::Wildcard : PinTypeFromString(text);
}

PinLocation LocatePin(const Stargraph& graph, int pinId, bool isOutput) {
    for (const Node& node : graph.GetNodes()) {
        const std::vector<Pin>& pins = isOutput ? node.outputs : node.inputs;
        for (const Pin& pin : pins) {
            if (pin.id == pinId) return {&node, &pin};
        }
    }
    return {};
}

ClipNode CaptureNode(const Node& node) {
    ClipNode clip;
    clip.type = node.type;
    clip.title = node.title;
    clip.posX = node.posX;
    clip.posY = node.posY;
    clip.componentClass = node.componentClass;
    clip.replication = node.eventReplication;
    clip.unreliable = node.eventUnreliable;
    clip.anyone = node.eventAnyone;
    const NodeTemplate* captureTemplate = NodeRegistry::Get().GetTemplate(node.type);
    if (captureTemplate && captureTemplate->dynamicExecOutputs) {
        clip.hasExecCases = true;
        clip.execCases = node.execCases;
    }
    for (int side = 0; side < 2; side++) {
        const bool isInput = (side == 0);
        for (const Pin& pin : (isInput ? node.inputs : node.outputs)) {
            if (pin.type == PinType::Exec && node.type != "Reroute") continue;
            ClipPin cp;
            cp.name = pin.name;
            cp.isInput = isInput;
            cp.hasType = true;
            cp.type = pin.type;
            cp.kind = pin.objectKind;
            if (pin.type == PinType::Array) {
                cp.hasElementType = true;
                cp.elementType = pin.elementType;
            }
            if (isInput) {
                cp.hasValue = true;
                cp.value = (const std::string&)pin.defaultValue;
            }
            clip.pins.push_back(cp);
        }
    }
    return clip;
}

Node* InstantiateNode(Stargraph& graph, const ClipNode& clip) {
    Node* node = graph.CreateNode(clip.type);
    if (!node) return nullptr;
    node->title = clip.title;
    node->componentClass = clip.componentClass;
    node->eventReplication = clip.replication;
    node->eventUnreliable = clip.unreliable;
    node->eventAnyone = clip.anyone;
    if (clip.hasExecCases) {
        node->execCases = clip.execCases;
        graph.RebuildDynamicExecOutputs(*node);
    }

    for (const ClipPin& cp : clip.pins) {
        std::vector<Pin>& pins = cp.isInput ? node->inputs : node->outputs;
        Pin* target = nullptr;
        for (Pin& pin : pins) {
            if (pin.name == cp.name && pin.type != PinType::Exec) { target = &pin; break; }
        }
        if (!target) target = graph.AddDynamicPin(*node, !cp.isInput, cp.name, cp.hasType ? cp.type : PinType::None);
        if (!target) continue;
        if (cp.hasType && cp.type != PinType::Wildcard) target->type = cp.type;
        target->objectKind = cp.kind;
        if (cp.hasElementType) target->elementType = cp.elementType;
        if (cp.isInput && cp.hasValue) target->defaultValue = cp.value;
    }

    for (int side = 0; side < 2 && clip.type != "Reroute"; side++) {
        const bool isInput = (side == 0);
        std::vector<std::string> stale;
        for (const Pin& pin : (isInput ? node->inputs : node->outputs)) {
            if (pin.type == PinType::Exec) continue;
            bool present = false;
            for (const ClipPin& cp : clip.pins) {
                if (cp.isInput == isInput && cp.name == pin.name) { present = true; break; }
            }
            if (!present) stale.push_back(pin.name);
        }
        for (const std::string& name : stale) graph.RemoveDynamicPin(*node, !isInput, name);
    }
    graph.NormalizeNodePins(*node);
    return node;
}

std::vector<ClipLink> CollectInternalLinks(const Stargraph& graph, const std::vector<const Node*>& nodes) {
    std::vector<ClipLink> result;
    auto indexOf = [&](const Node* node) {
        for (size_t i = 0; i < nodes.size(); i++) if (nodes[i] == node) return (int)i;
        return -1;
    };
    for (const Link& link : graph.GetLinks()) {
        PinLocation from = LocatePin(graph, link.outputPinId, true);
        PinLocation to = LocatePin(graph, link.inputPinId, false);
        if (!from.node || !to.node) continue;
        int fromIdx = indexOf(from.node);
        int toIdx = indexOf(to.node);
        if (fromIdx < 0 || toIdx < 0) continue;
        ClipLink cl;
        cl.fromNode = fromIdx;
        cl.fromPin = from.pin->name;
        cl.toNode = toIdx;
        cl.toPin = to.pin->name;
        result.push_back(cl);
    }
    return result;
}

void LinkClonedNodes(Stargraph& graph, const std::vector<Node*>& created, const std::vector<ClipLink>& links) {
    for (const ClipLink& cl : links) {
        if (cl.fromNode < 0 || cl.fromNode >= (int)created.size()) continue;
        if (cl.toNode < 0 || cl.toNode >= (int)created.size()) continue;
        Node* fromNode = created[cl.fromNode];
        Node* toNode = created[cl.toNode];
        if (!fromNode || !toNode) continue;
        int outPinId = -1, inPinId = -1;
        for (const Pin& pin : fromNode->outputs) if (pin.name == cl.fromPin) { outPinId = pin.id; break; }
        for (const Pin& pin : toNode->inputs) if (pin.name == cl.toPin) { inPinId = pin.id; break; }
        if (outPinId != -1 && inPinId != -1) graph.AddLink({outPinId, inPinId});
    }
}

std::string SerializeClipNode(const ClipNode& clip, float originX, float originY) {
    std::string text = "[Node]\n";
    text += "Type=" + clip.type + "\n";
    text += "Title=" + EscapeClipValue(clip.title) + "\n";
    text += "PosX=" + std::to_string(clip.posX - originX) + "\n";
    text += "PosY=" + std::to_string(clip.posY - originY) + "\n";
    if (!clip.componentClass.empty()) text += "ComponentClass=" + clip.componentClass + "\n";
    if (clip.replication != ReplicationMode::Local) text += "Replication=" + ReplicationModeToString(clip.replication) + "\n";
    if (clip.unreliable) text += "Unreliable=true\n";
    if (clip.anyone) text += "Anyone=true\n";
    if (clip.hasExecCases) {
        text += "ExecCaseCount=" + std::to_string(clip.execCases.size()) + "\n";
        for (size_t i = 0; i < clip.execCases.size(); i++) {
            text += "ExecCase" + std::to_string(i) + "=" + EscapeClipValue(clip.execCases[i]) + "\n";
        }
    }
    for (const ClipPin& cp : clip.pins) {
        if (cp.isInput) {
            text += "Pin." + cp.name + "=" + EscapeClipValue(cp.value) + "\n";
            text += "PinType." + cp.name + "=" + ClipPinTypeToString(cp.type) + "\n";
            if (cp.hasElementType) text += "PinElem." + cp.name + "=" + ClipPinTypeToString(cp.elementType) + "\n";
            if (!cp.kind.empty()) text += "PinKind." + cp.name + "=" + cp.kind + "\n";
        } else {
            text += "OutPinType." + cp.name + "=" + ClipPinTypeToString(cp.type) + "\n";
            if (cp.hasElementType) text += "OutPinElem." + cp.name + "=" + ClipPinTypeToString(cp.elementType) + "\n";
            if (!cp.kind.empty()) text += "OutPinKind." + cp.name + "=" + cp.kind + "\n";
        }
    }
    text += "\n";
    return text;
}

std::string SerializeClipLink(const ClipLink& link) {
    std::string text = "[Link]\n";
    text += "FromNode=" + std::to_string(link.fromNode) + "\n";
    text += "FromPin=" + link.fromPin + "\n";
    text += "ToNode=" + std::to_string(link.toNode) + "\n";
    text += "ToPin=" + link.toPin + "\n";
    text += "\n";
    return text;
}

void ParseClipboardText(const std::string& text, std::vector<ClipNode>& nodes, std::vector<ClipLink>& links) {
    enum class Section { None, InNode, InLink };
    Section section = Section::None;
    ClipNode currentNode;
    ClipLink currentLink;

    auto flush = [&]() {
        if (section == Section::InNode) nodes.push_back(currentNode);
        else if (section == Section::InLink && currentLink.fromNode >= 0 && currentLink.toNode >= 0) links.push_back(currentLink);
        currentNode = ClipNode();
        currentLink = ClipLink();
        section = Section::None;
    };

    auto pinSlot = [&](bool isInput, const std::string& name) -> ClipPin& {
        for (ClipPin& cp : currentNode.pins) if (cp.isInput == isInput && cp.name == name) return cp;
        ClipPin cp;
        cp.name = name;
        cp.isInput = isInput;
        currentNode.pins.push_back(cp);
        return currentNode.pins.back();
    };

    std::istringstream stream(text);
    std::string line;
    while (std::getline(stream, line)) {
        if (line.empty()) { flush(); continue; }
        if (line == "[Node]") { flush(); section = Section::InNode; continue; }
        if (line == "[Link]") { flush(); section = Section::InLink; continue; }

        size_t eqPos = line.find('=');
        if (eqPos == std::string::npos) continue;
        std::string key = line.substr(0, eqPos);
        std::string value = line.substr(eqPos + 1);

        if (section == Section::InNode) {
            if (key == "Type") currentNode.type = value;
            else if (key == "Title") currentNode.title = UnescapeClipValue(value);
            else if (key == "PosX") currentNode.posX = SafeParse::ToFloat(value);
            else if (key == "PosY") currentNode.posY = SafeParse::ToFloat(value);
            else if (key == "ComponentClass") currentNode.componentClass = value;
            else if (key == "Replication") currentNode.replication = ReplicationModeFromString(value);
            else if (key == "Unreliable") currentNode.unreliable = (value == "true");
            else if (key == "Anyone") currentNode.anyone = (value == "true");
            else if (key == "ExecCaseCount") {
                currentNode.hasExecCases = true;
                currentNode.execCases.assign((size_t)std::max(0, std::min(SafeParse::ToInt(value, 0), 4096)), std::string());
            }
            else if (key.rfind("ExecCase", 0) == 0) {
                int index = SafeParse::ToInt(key.substr(8), -1);
                if (index >= 0 && index < (int)currentNode.execCases.size()) currentNode.execCases[index] = UnescapeClipValue(value);
            }
            else if (key.rfind("Pin.", 0) == 0) { ClipPin& cp = pinSlot(true, key.substr(4)); cp.hasValue = true; cp.value = UnescapeClipValue(value); }
            else if (key.rfind("PinType.", 0) == 0) { ClipPin& cp = pinSlot(true, key.substr(8)); cp.hasType = true; cp.type = ClipPinTypeFromString(value); }
            else if (key.rfind("PinKind.", 0) == 0) pinSlot(true, key.substr(8)).kind = value;
            else if (key.rfind("PinElem.", 0) == 0) { ClipPin& cp = pinSlot(true, key.substr(8)); cp.hasElementType = true; cp.elementType = ClipPinTypeFromString(value); }
            else if (key.rfind("OutPinType.", 0) == 0) { ClipPin& cp = pinSlot(false, key.substr(11)); cp.hasType = true; cp.type = ClipPinTypeFromString(value); }
            else if (key.rfind("OutPinKind.", 0) == 0) pinSlot(false, key.substr(11)).kind = value;
            else if (key.rfind("OutPinElem.", 0) == 0) { ClipPin& cp = pinSlot(false, key.substr(11)); cp.hasElementType = true; cp.elementType = ClipPinTypeFromString(value); }
        } else if (section == Section::InLink) {
            if (key == "FromNode") currentLink.fromNode = SafeParse::ToInt(value, -1);
            else if (key == "FromPin") currentLink.fromPin = value;
            else if (key == "ToNode") currentLink.toNode = SafeParse::ToInt(value, -1);
            else if (key == "ToPin") currentLink.toPin = value;
        }
    }
    flush();
}

}

void StargraphEditorPanel::ResolveClonedWildcards(const std::vector<Node*>& nodes) {
    auto snapshot = [](const Node& node) {
        std::vector<PinType> types;
        for (const Pin& pin : node.inputs) types.push_back(pin.type);
        for (const Pin& pin : node.outputs) types.push_back(pin.type);
        return types;
    };

    bool changed = true;
    for (size_t pass = 0; changed && pass <= nodes.size(); pass++) {
        changed = false;
        for (Node* node : nodes) {
            if (!node) continue;
            std::vector<PinType> before = snapshot(*node);
            RefreshWildcardPins(node);
            if (before != snapshot(*node)) changed = true;
        }
    }
}

void StargraphEditorPanel::CopySelectedNodes() {
    std::vector<int> nodesToCopy = selectedNodeIds;
    if (selectedNodeId != -1 && std::find(selectedNodeIds.begin(), selectedNodeIds.end(), selectedNodeId) == selectedNodeIds.end()) {
        nodesToCopy.push_back(selectedNodeId);
    }

    std::vector<const Node*> sources;
    for (int nodeId : nodesToCopy) {
        const Node* node = ActiveGraph().FindNodeById(nodeId);
        if (node) sources.push_back(node);
    }
    if (sources.empty()) return;

    float minX = FLT_MAX, minY = FLT_MAX;
    for (const Node* node : sources) {
        if (node->posX < minX) minX = node->posX;
        if (node->posY < minY) minY = node->posY;
    }

    std::string clipText = "[StargraphCopy]\n";
    for (const Node* node : sources) clipText += SerializeClipNode(CaptureNode(*node), minX, minY);
    for (const ClipLink& link : CollectInternalLinks(ActiveGraph(), sources)) clipText += SerializeClipLink(link);

    SetClipboardText(clipText.c_str());
}

static Node* FinishPastedNode(Stargraph& classGraph, Stargraph& active, Node* node, bool activeIsPure) {
    if (!node) return nullptr;
    const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate(node->type);
    if (activeIsPure && tmpl && tmpl->latent) {
        TraceLog(LOG_WARNING, "Stargraph: %s is latent and cannot be used inside a pure function", node->type.c_str());
        active.RemoveNode(std::stoi(node->id));
        return nullptr;
    }
    if (node->type == "Call_Function") {
        std::string name;
        for (const Pin& p : node->inputs) if (p.name == "Function Name") name = p.defaultValue.c_str();
        if (const FunctionDef* fn = classGraph.FindFunction(name)) active.ApplyCallFunctionPurity(*node, fn->pure);
    }
    return node;
}

void StargraphEditorPanel::PasteNodes() {
    const char* clipText = GetClipboardText();
    if (!clipText || clipText[0] == '\0') return;

    std::string clipboard = clipText;
    if (clipboard.find("[StargraphCopy]\n") == std::string::npos) return;

    std::vector<ClipNode> parsedNodes;
    std::vector<ClipLink> parsedLinks;
    ParseClipboardText(clipboard, parsedNodes, parsedLinks);
    if (parsedNodes.empty()) return;

    Vector2 rawWorld = GraphCanvas::ScreenToWorld(canvasState, graphArea, GetMousePosition());
    const float gridSnap = 8.0f;

    std::vector<Node*> createdNodes;
    for (const ClipNode& clip : parsedNodes) {
        Node* node = FinishPastedNode(graph, ActiveGraph(), InstantiateNode(ActiveGraph(), clip), ActiveGraphIsPure());
        if (node) {
            node->posX = roundf((rawWorld.x + clip.posX) / gridSnap) * gridSnap;
            node->posY = roundf((rawWorld.y + clip.posY) / gridSnap) * gridSnap;
        }
        createdNodes.push_back(node);
    }

    LinkClonedNodes(ActiveGraph(), createdNodes, parsedLinks);
    ResolveClonedWildcards(createdNodes);

    isDirty = true;
}

void StargraphEditorPanel::DuplicateSelected() {
    std::vector<int> nodesToDup = selectedNodeIds;
    if (selectedNodeId != -1 && std::find(selectedNodeIds.begin(), selectedNodeIds.end(), selectedNodeId) == selectedNodeIds.end()) {
        nodesToDup.push_back(selectedNodeId);
    }
    if (nodesToDup.empty()) return;

    const float offset = 32.0f;
    std::vector<const Node*> sources;
    for (int nodeId : nodesToDup) {
        const Node* src = ActiveGraph().FindNodeById(nodeId);
        if (src) sources.push_back(src);
    }
    if (sources.empty()) return;

    std::vector<ClipLink> internalLinks = CollectInternalLinks(ActiveGraph(), sources);

    std::vector<Node*> newNodes;
    for (const Node* src : sources) {
        Node* node = FinishPastedNode(graph, ActiveGraph(), InstantiateNode(ActiveGraph(), CaptureNode(*src)), ActiveGraphIsPure());
        if (node) {
            node->posX = src->posX + offset;
            node->posY = src->posY + offset;
        }
        newNodes.push_back(node);
    }

    LinkClonedNodes(ActiveGraph(), newNodes, internalLinks);
    ResolveClonedWildcards(newNodes);

    selectedNodeIds.clear();
    for (Node* n : newNodes) if (n) selectedNodeIds.push_back(std::stoi(n->id));
    selectedNodeId = selectedNodeIds.empty() ? -1 : selectedNodeIds.back();

    isDirty = true;
}

static void WarnAboutOrphanedEventCallers(Stargraph& graph, const std::vector<std::string>& removedEvents) {
    for (const std::string& eventName : removedEvents) {
        if (graph.FindCustomEventByName(eventName)) continue;

        int callCount = 0;
        int timerCount = 0;
        for (const Node& node : graph.GetNodes()) {
            const char* pinName = nullptr;
            if (node.type == "Call_Custom_Event") pinName = "Event Name";
            else if (node.type == "Timer_By_Function_Name") pinName = "Function Name";
            if (!pinName) continue;

            for (const Pin& pin : node.inputs) {
                if (pin.name != pinName || pin.defaultValue != eventName) continue;
                if (node.type == "Call_Custom_Event") callCount++;
                else timerCount++;
                break;
            }
        }

        if (callCount + timerCount == 0) continue;
        TraceLog(LOG_WARNING, "Stargraph: deleted Custom Event '%s' but %d Call Event and %d Timer node(s) in this graph still reference it by name",
                 eventName.c_str(), callCount, timerCount);
    }
}

void StargraphEditorPanel::DeleteSelected() {
    if (selectedNodeId == -1 && selectedNodeIds.empty()) return;

    std::vector<int> ids = selectedNodeIds;
    if (ids.empty()) ids.push_back(selectedNodeId);

    Stargraph& active = ActiveGraph();
    std::vector<std::string> removedEvents;
    for (int id : ids) {
        Node* n = active.FindNodeById(id);
        if (n && n->type == "Function_Entry") continue;
        if (n && n->type == "Custom_Event" && !n->title.empty()) removedEvents.push_back(n->title);
        active.RemoveNode(id);
    }

    selectedNodeIds.clear();
    selectedNodeId = -1;
    isDirty = true;

    WarnAboutOrphanedEventCallers(active, removedEvents);
}

Node* StargraphEditorPanel::GetNodeAtPos(Vector2 pos) {
    for (Node& node : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
        float nx = graphArea.x + node.posX * canvasState.zoom + canvasState.scroll.x;
        float ny = graphArea.y + node.posY * canvasState.zoom + canvasState.scroll.y;
        if (CheckCollisionPointRec(pos, {nx, ny, GetNodeWidth(node) * canvasState.zoom, GetNodeHeight(node) * canvasState.zoom})) return &node;
    }
    return nullptr;
}

void StargraphEditorPanel::RenderWireInProgress() {
    if (linkFromPin == -1) return;

    Vector2 mousePos = GetMousePosition();

    std::vector<int> dragPins = {linkFromPin};
    dragPins.insert(dragPins.end(), rerouteExtraPins.begin(), rerouteExtraPins.end());

    for (int dragPinId : dragPins) {
        Vector2 fromPos = {0, 0};
        Color wireColor = {180, 180, 180, 200};

        for (const Node& node : ActiveGraph().GetNodes()) {
            for (const Pin& pin : node.outputs) {
                if (pin.id == dragPinId) { fromPos = GetPinPos(node, pin); wireColor = GetPinColor(pin); }
            }
            for (const Pin& pin : node.inputs) {
                if (pin.id == dragPinId) { fromPos = GetPinPos(node, pin); wireColor = GetPinColor(pin); }
            }
        }

        GraphCanvas::DrawWire(fromPos, mousePos, 2.0f, wireColor);
    }

    if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT)) CancelLink();
}

void StargraphEditorPanel::RenderGraph(Rectangle area) {
    for (const Node& listed : ActiveGraph().GetNodes()) {
        const NodeTemplate* nodeTemplate = NodeRegistry::Get().GetTemplate(listed.type);
        if (!nodeTemplate || !nodeTemplate->normalizeWhileEditing || !nodeTemplate->normalizePins) continue;
        Node* editable = ActiveGraph().FindNodeById(listed.id.empty() ? 0 : std::atoi(listed.id.c_str()));
        if (!editable) continue;
        std::string before;
        for (const Pin& pin : editable->inputs) before += pin.name + "|";
        ActiveGraph().NormalizeNodePins(*editable);
        std::string after;
        for (const Pin& pin : editable->inputs) after += pin.name + "|";
        if (before != after) isDirty = true;
    }

    if (graphThemeStamp.Outdated()) {
        delete pinEditChrome;
        pinEditChrome = nullptr;
        pinEditField = nullptr;
        delete nodeMenuChrome;
        nodeMenuChrome = nullptr;
        nodeMenuSearchField = nullptr;
        graphThemeStamp.Mark();
    }
    const UIPalette& theme = UITheme::Get();
    actorEditor.ResetGizmoHover();

    if (openFunctionIndex >= 0 && openFunctionIndex < (int)graph.GetFunctions().size()) {
        Rectangle bar = {area.x, area.y, area.width, 22};
        DrawRectangleRec(bar, theme.tabBar);
        DrawLine((int)bar.x, (int)(bar.y + bar.height), (int)(bar.x + bar.width), (int)(bar.y + bar.height), theme.panelBorder);

        std::string functionName = graph.GetFunctions()[openFunctionIndex].name;

        const int crumbFontSize = 12;
        float cursorX = bar.x + 6;

        {
            int labelW = MeasureText(graph.assetName.c_str(), crumbFontSize);
            Rectangle crumbRect = {cursorX, bar.y + 2, (float)labelW, 18};
            Color crumbColor = theme.textPrimary;
            bool crumbHovered = !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(GetMousePosition(), crumbRect);
            if (crumbHovered) crumbColor = theme.accent;
            if (crumbHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) CloseFunctionGraph();
            DrawText(graph.assetName.c_str(), (int)cursorX, (int)bar.y + 4, crumbFontSize, crumbColor);
            cursorX += (float)labelW;
        }

        {
            const char* separator = " / ";
            int sepW = MeasureText(separator, crumbFontSize);
            DrawText(separator, (int)cursorX, (int)bar.y + 4, crumbFontSize, theme.textSecondary);
            cursorX += (float)sepW;
        }

        DrawText(functionName.c_str(), (int)cursorX, (int)bar.y + 4, crumbFontSize, theme.textPrimary);

        area.y += bar.height;
        area.height -= bar.height;
    }

    graphArea = area;
    Vector2 mousePos = GetMousePosition();
    const bool mouseInGraph = CheckCollisionPointRec(mousePos, area) && !WidgetInput::IsMouseBlocked();
    auto pressedInGraph = [&](int button) { return mouseInGraph && IsMouseButtonPressed(button); };

    if (keyPickerOpen) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            keyPickerOpen = false;
            keyPickerPinId = 0;
        }
    } else if (listeningForKeyPinId != 0) {
        if (IsKeyPressed(KEY_ESCAPE)) {
            listeningForKeyPinId = 0;
        } else {
            int keyCode = GetKeyPressed();
            while (keyCode != 0 && InputKeyCodeIsModifier(keyCode)) keyCode = GetKeyPressed();
            if (keyCode != 0) {
                std::string keyName = InputKeyCodeToName(keyCode);
                if (!keyName.empty()) {
                    for (Node& n : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
                        bool ownsPin = false;
                        for (Pin& p : n.inputs) {
                            if (p.id == listeningForKeyPinId) { p.defaultValue = keyName; ownsPin = true; isDirty = true; }
                        }
                        if (ownsPin && n.type == "Input_Key") {
                            for (Pin& p : n.inputs) {
                                if (p.name == "Ctrl")       p.defaultValue = IsCtrlKeyDown()  ? "true" : "false";
                                else if (p.name == "Alt")   p.defaultValue = IsAltKeyDown()   ? "true" : "false";
                                else if (p.name == "Shift") p.defaultValue = IsShiftKeyDown() ? "true" : "false";
                            }
                        }
                    }
                }
                listeningForKeyPinId = 0;
            } else if (pressedInGraph(MOUSE_BUTTON_LEFT)) {
                listeningForKeyPinId = 0;
            }
        }
    }

    GraphCanvas::UpdatePanZoom(canvasState, graphArea, mousePos, !nodeMenuOpen && !keyPickerOpen);

    GraphCanvas::DrawGrid(graphArea, canvasState.scroll, canvasState.zoom);

    BeginScissorMode((int)graphArea.x, (int)graphArea.y, (int)graphArea.width, (int)graphArea.height);

    static double lastWireClickTime = -10.0;
    static Vector2 lastWireClickPos = {0.0f, 0.0f};

    for (const Link& link : ActiveGraph().GetLinks()) {
        const Pin* outPin = nullptr; const Node* outNode = nullptr;
        const Pin* inPin  = nullptr; const Node* inNode  = nullptr;
        for (const Node& node : ActiveGraph().GetNodes()) {
            for (const Pin& pin : node.outputs) if (pin.id == link.outputPinId) { outPin = &pin; outNode = &node; }
            for (const Pin& pin : node.inputs)  if (pin.id == link.inputPinId)  { inPin  = &pin; inNode  = &node; }
        }
        if (!outPin || !inPin || !outNode || !inNode) continue;

        if (!IsKeyDown(KEY_LEFT_ALT) && pressedInGraph(MOUSE_BUTTON_LEFT) && linkFromPin == -1 && !keyPickerOpen && !nodeMenuOpen &&
            !actorClassPicker.IsOpen() && !nodeContextMenu.IsOpen() && !GetNodeAtPos(mousePos) &&
            GraphCanvas::IsPointNearWire(mousePos, GetPinPos(*outNode, *outPin), GetPinPos(*inNode, *inPin))) {
            const double now = GetTime();
            const float dx = mousePos.x - lastWireClickPos.x;
            const float dy = mousePos.y - lastWireClickPos.y;
            if (now - lastWireClickTime < 0.35 && dx * dx + dy * dy < 36.0f) {
                Vector2 world = GraphCanvas::ScreenToWorld(canvasState, graphArea, mousePos);
                Vector2 position = GraphCanvas::SnapToGrid({world.x - kRerouteWidth * 0.5f, world.y - kRerouteHeight * 0.5f});
                int outId = link.outputPinId;
                int inId = link.inputPinId;
                Node* created = ActiveGraph().InsertRerouteOnLink(outId, inId, position.x, position.y);
                lastWireClickTime = -10.0;
                if (created) {
                    isDirty = true;
                    RefreshWildcardPins(created);
                    break;
                }
            } else {
                lastWireClickTime = now;
                lastWireClickPos = mousePos;
            }
        }

        Vector2 from = GetPinPos(*outNode, *outPin);
        Vector2 to   = GetPinPos(*inNode, *inPin);
        Color wireColor = GetPinColor(*outPin);

        bool hovered = IsKeyDown(KEY_LEFT_ALT) && GraphCanvas::IsPointNearWire(mousePos, from, to);

        if (hovered) {
            GraphCanvas::DrawWire(from, to, 3.0f, {255, 80, 80, 255});
            if (pressedInGraph(MOUSE_BUTTON_LEFT)) {
                RemoveSpecificLink(link.outputPinId, link.inputPinId);
                break;
            }
        } else {
            GraphCanvas::DrawWire(from, to, 2.0f, wireColor);
        }
    }

    RenderWireInProgress();

    static NodeTooltip tooltip;
    tooltip.Begin();
    for (Node& node : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
        int nodeIdInt = std::stoi(node.id);
        float nx = graphArea.x + node.posX * canvasState.zoom + canvasState.scroll.x;
        float ny = graphArea.y + node.posY * canvasState.zoom + canvasState.scroll.y;
        float scaledNodeWidth = GetNodeWidth(node) * canvasState.zoom;
        float scaledHeaderHeight = headerHeight * canvasState.zoom;
        float scaledPinHeight = pinHeight * canvasState.zoom;
        float nh = GetNodeHeight(node) * canvasState.zoom;
        bool inMulti = false;
        for (int sid : selectedNodeIds) if (sid == nodeIdInt) { inMulti = true; break; }
        bool isSelected = (selectedNodeId == nodeIdInt) || inMulti;

        Rectangle nodeBounds = {nx, ny, scaledNodeWidth, nh};
        Rectangle headerBounds = {nx, ny, scaledNodeWidth, scaledHeaderHeight};
        
        if (mouseInGraph && CheckCollisionPointRec(mousePos, headerBounds)) {
            const NodeTemplate* described = NodeRegistry::Get().GetTemplate(node.type);
            tooltip.Hover(node.id, described ? described->description : std::string());
        }

        const bool isReroute = IsRerouteNode(node);
        if (IsPrimitiveNode(node) || isReroute) {
            float scaledHeight = (isReroute ? GetNodeHeight(node) : GetPrimitiveNodeHeight()) * canvasState.zoom;
            nodeBounds = {nx, ny, scaledNodeWidth, scaledHeight};
            headerBounds = nodeBounds;
            
            float scaledRadius = pinRadius * canvasState.zoom;
            const Pin* outputPin = nullptr;
            for (const Pin& p : node.outputs) {
                if (isReroute ? p.name == "Out" : (p.name == "Value" || p.name == "Component")) { outputPin = &p; break; }
            }
            const Pin* targetPin = nullptr;
            for (const Pin& p : node.inputs) {
                if (p.name == (isReroute ? "In" : "Target")) { targetPin = &p; break; }
            }
            bool targetLinked = false;
            if (targetPin) {
                for (const Link& lk : ActiveGraph().GetLinks()) if (lk.inputPinId == targetPin->id) { targetLinked = true; break; }
            }
            bool showTargetPin = targetPin && (isReroute || targetLinked || linkFromPin != -1 || CheckCollisionPointRec(mousePos, nodeBounds));

            const Vector2 rerouteCenter = {nx + scaledNodeWidth * 0.5f, ny + scaledHeight * 0.5f};
            const Vector2 targetPinHitPos = isReroute ? rerouteCenter : Vector2{nx + scaledRadius + 2, ny + scaledHeight * 0.5f};
            const Vector2 outputPinHitPos = isReroute ? rerouteCenter : Vector2{nx + scaledNodeWidth - scaledRadius - 2, ny + scaledHeight * 0.5f};
            bool overTargetPin = false;
            bool overOutputPin = false;
            if (isReroute) {
                if (linkFromPin != -1) {
                    bool insideNode = CheckCollisionPointRec(mousePos, nodeBounds);
                    overTargetPin = insideNode && linkFromIsOutput;
                    overOutputPin = insideNode && !linkFromIsOutput;
                } else if (CheckCollisionPointCircle(mousePos, rerouteCenter, scaledRadius + 4)) {
                    overTargetPin = mousePos.x < rerouteCenter.x;
                    overOutputPin = !overTargetPin;
                }
            } else {
                overTargetPin = CheckCollisionPointCircle(mousePos, targetPinHitPos, scaledRadius + 4);
                overOutputPin = CheckCollisionPointCircle(mousePos, outputPinHitPos, scaledRadius + 4);
            }

            if (showTargetPin && overTargetPin && CheckCollisionPointRec(mousePos, graphArea)) {
                DrawCircleV(targetPinHitPos, scaledRadius + 2, {255, 255, 255, 60});
                if (pressedInGraph(MOUSE_BUTTON_LEFT) && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                    if (targetLinked && IsKeyDown(KEY_LEFT_ALT)) {
                        RemoveLinkFromPin(targetPin->id);
                    } else if (linkFromPin == -1) {
                        linkFromPin = targetPin->id; linkFromIsOutput = false;
                    }
                } else if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && linkFromPin != -1) {
                    TryCompleteLink(targetPin->id, true);
                }
            }

            if (outputPin && overOutputPin && CheckCollisionPointRec(mousePos, graphArea)) {
                bool linked = false;
                for (const Link& lk : ActiveGraph().GetLinks()) if (lk.outputPinId == outputPin->id) { linked = true; break; }
                DrawCircleV(outputPinHitPos, scaledRadius + 2, {255, 255, 255, 60});
                if (pressedInGraph(MOUSE_BUTTON_LEFT) && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                    if (linked && IsKeyDown(KEY_LEFT_ALT)) {
                        RemoveLinkFromPin(outputPin->id);
                    } else if (linked && IsKeyDown(KEY_LEFT_CONTROL)) {
                        BeginReroute(outputPin->id);
                    } else if (linkFromPin == -1) {
                        linkFromPin = outputPin->id; linkFromIsOutput = true;
                    }
                } else if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && linkFromPin != -1) {
                    TryCompleteLink(outputPin->id, false);
                }
            }
            
            if (isReroute) {
                if (isSelected) DrawRectangleLinesEx(nodeBounds, 2.0f, Color{100, 160, 230, 255});
            } else {
                DrawRectangleRec(nodeBounds, {38, 40, 45, 255});
                DrawRectangleLinesEx(nodeBounds, isSelected ? 2.0f : 1.0f,
                                     isSelected ? Color{100, 160, 230, 255} : (outputPin ? GetPinColor(*outputPin) : GetPinColor(PinType::Object)));
            }

            if (isReroute && outputPin) {
                bool anyLinked = false;
                for (const Link& lk : ActiveGraph().GetLinks()) {
                    if (lk.outputPinId == outputPin->id || (targetPin && lk.inputPinId == targetPin->id)) { anyLinked = true; break; }
                }
                DrawPinShape(rerouteCenter, scaledRadius, GetPinColor(*outputPin), anyLinked, outputPin->type == PinType::Array);
            }

            if (showTargetPin && !isReroute) {
                Vector2 pinPos = {nx + scaledRadius + 2, ny + scaledHeight * 0.5f};
                Color pinColor = GetPinColor(*targetPin);
                DrawPinShape(pinPos, scaledRadius, pinColor, targetLinked, targetPin->type == PinType::Array);
            }

            if (outputPin && !isReroute) {
                Vector2 pinPos = {nx + scaledNodeWidth - scaledRadius - 6, ny + scaledHeight * 0.5f};
                Color pinColor = GetPinColor(*outputPin);
                bool linked = false;
                for (const Link& lk : ActiveGraph().GetLinks()) if (lk.outputPinId == outputPin->id) { linked = true; break; }
                DrawPinShape(pinPos, scaledRadius, pinColor, linked, outputPin->type == PinType::Array);
            }
            
            if (!isReroute) {
                std::string displayTitle = node.title;
                for (char& c : displayTitle) if (c == '_') c = ' ';
                DrawNodeText(displayTitle.c_str(), nx + (targetPin ? 16 : 8) * canvasState.zoom, ny + 6 * canvasState.zoom, 13, canvasState.zoom, WHITE);
            }
            
            if (CheckCollisionPointRec(mousePos, nodeBounds) && CheckCollisionPointRec(mousePos, graphArea)) {
                if (mouseInGraph && IsMouseButtonReleased(MOUSE_BUTTON_RIGHT) && !canvasState.didPan && linkFromPin == -1 && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen() && !nodeContextMenu.IsOpen()) {
                    OpenNodeContextMenu(node);
                }
                if (pressedInGraph(MOUSE_BUTTON_LEFT) && linkFromPin == -1 && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                    if (IsKeyDown(KEY_LEFT_CONTROL)) {
                        bool found = false;
                        for (int sid : selectedNodeIds) if (sid == nodeIdInt) { found = true; break; }
                        if (found) {
                            selectedNodeIds.erase(std::remove(selectedNodeIds.begin(), selectedNodeIds.end(), nodeIdInt), selectedNodeIds.end());
                        } else {
                            if (selectedNodeId != -1 && selectedNodeId != nodeIdInt) {
                                bool already = false;
                                for (int sid : selectedNodeIds) if (sid == selectedNodeId) { already = true; break; }
                                if (!already) selectedNodeIds.push_back(selectedNodeId);
                            }
                            selectedNodeIds.push_back(nodeIdInt);
                            selectedNodeId = nodeIdInt;
                        }
                    } else {
                        bool inMulti = false;
                        for (int sid : selectedNodeIds) if (sid == nodeIdInt) { inMulti = true; break; }
                        if (!inMulti) {
                            selectedNodeIds.clear();
                        }
                        selectedNodeId = nodeIdInt;
                    }
                    selectedVariableIndex = -1;
                    lastValidVariableIndex = -1;
                    selectedFunctionIndex = -1;
                    lastValidFunctionIndex = -1;
                    actorEditor.ClearSelection();
                    selectedLocalVariableIndex = -1;
                    lastValidLocalVariableIndex = -1;
                    draggingNode = true;
                    nodeDragOffset = {mousePos.x - nx, mousePos.y - ny};
                    break;
                }
            }
            
            if (draggingNode && selectedNodeId == nodeIdInt && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !pressedInGraph(MOUSE_BUTTON_LEFT)) {
                Vector2 rawWorld = GraphCanvas::ScreenToWorld(canvasState, graphArea,
                    {mousePos.x - nodeDragOffset.x, mousePos.y - nodeDragOffset.y});
                Vector2 snapped = GraphCanvas::SnapToGrid(rawWorld);
                float snappedX = snapped.x;
                float snappedY = snapped.y;
                float deltaX = snappedX - node.posX;
                float deltaY = snappedY - node.posY;
                node.posX = snappedX;
                node.posY = snappedY;
                
                if (!selectedNodeIds.empty()) {
                    for (Node& other : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
                        int oid = std::stoi(other.id);
                        if (oid == nodeIdInt) continue;
                        for (int sid : selectedNodeIds) {
                            if (sid == oid) {
                                Vector2 otherSnapped = GraphCanvas::SnapToGrid({other.posX + deltaX, other.posY + deltaY});
                                other.posX = otherSnapped.x;
                                other.posY = otherSnapped.y;
                                break;
                            }
                        }
                    }
                }
                isDirty = true;
            }
            
            continue;
        }

        DrawRectangleRec({nx, ny, scaledNodeWidth, scaledHeaderHeight}, GetNodeHeaderColor(node));
        DrawRectangleRec({nx, ny + scaledHeaderHeight, scaledNodeWidth, nh - scaledHeaderHeight}, {38, 40, 45, 255});
        DrawRectangleLinesEx({nx, ny, scaledNodeWidth, nh}, isSelected ? 2.0f : 1.0f,
                             isSelected ? Color{100, 160, 230, 255} : Color{65, 65, 75, 255});
        std::string displayTitle = node.title;
        for (char& c : displayTitle) if (c == '_') c = ' ';
        DrawNodeText(displayTitle.c_str(), nx + 8 * canvasState.zoom, ny + 6 * canvasState.zoom, 13, canvasState.zoom, WHITE);

        float inputY = ny + scaledHeaderHeight + scaledPinHeight * 0.5f;
        for (size_t i = 0; i < node.inputs.size(); i++) {
            Pin& pin = node.inputs[i];
            if (HidesNamePin(node, pin)) continue;
            if (pin.name == "Component_Name") continue;
            if (ActiveGraph().IsPinHidden(node, pin)) continue;
            Vector2 pinPos = {nx + pinRadius * canvasState.zoom + 2, inputY};
            Color pinColor = GetPinColor(pin);

            bool linked = false;
            for (const Link& lk : ActiveGraph().GetLinks()) if (lk.inputPinId == pin.id) { linked = true; break; }

            float scaledRadius = pinRadius * canvasState.zoom;

            if (!pin.fieldOnly) DrawPinShape(pinPos, scaledRadius, pinColor, linked, pin.type == PinType::Array);

            if (HidesNamePin(node, pin)) {
                inputY += scaledPinHeight;
                continue;
            }
            if (pin.name == "Component_Name") {
                inputY += scaledPinHeight;
                continue;
            }

            if (pin.type == PinType::Exec) {
                inputY += scaledPinHeight;
                bool isDraggingLink = linkFromPin != -1;
                if (CheckCollisionPointCircle(mousePos, pinPos, scaledRadius + 4) && CheckCollisionPointRec(mousePos, graphArea)) {
                    DrawCircleV(pinPos, scaledRadius + 2, {255, 255, 255, 60});
                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                        if (linked && IsKeyDown(KEY_LEFT_ALT)) {
                            RemoveLinkFromPin(pin.id);
                        } else if (linked && IsKeyDown(KEY_LEFT_CONTROL)) {
                            BeginReroute(pin.id);
                        } else if (!isDraggingLink) {
                            linkFromPin = pin.id; linkFromIsOutput = false;
                        }
                    } else if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && isDraggingLink) {
                        TryCompleteLink(pin.id, true);
                    }
                }
                continue;
            }

            DrawNodeText(pin.name.c_str(), pinPos.x + 12 * canvasState.zoom, inputY - 8 * canvasState.zoom, 12, canvasState.zoom, LIGHTGRAY);
            inputY += scaledPinHeight;

            if (!linked && pin.type != PinType::Array) {
                float fieldX = nx + pinRadius * canvasState.zoom + 18;
                float fieldRightMax = nx + scaledNodeWidth * 0.62f;
                float fieldW = fieldRightMax - fieldX;
                if (fieldW < 40 * canvasState.zoom) fieldW = 40 * canvasState.zoom;
                Rectangle fieldRect = {fieldX, inputY - scaledPinHeight * 0.5f, fieldW, scaledPinHeight - 2};

                if (pin.type == PinType::Boolean) {
                    bool bval = (pin.defaultValue == "true" || pin.defaultValue == "1");
                    Rectangle boolRect = {fieldRect.x, fieldRect.y + 1, fieldRect.height - 2, fieldRect.height - 2};
                    bool boolHovered = !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(mousePos, boolRect);
                    DrawRectangleRec(boolRect, boolHovered ? Color{55,55,60,255} : Color{40,40,45,255});
                    DrawRectangleLinesEx(boolRect, 1, {90,90,95,255});
                    if (bval) {
                        float pad = boolRect.width * 0.22f;
                        DrawRectangleRec({boolRect.x+pad, boolRect.y+pad, boolRect.width-pad*2, boolRect.height-pad*2}, {90,140,220,255});
                    }
                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && boolHovered) {
                        pin.defaultValue = !bval ? "true" : "false";
                        isDirty = true;
                    }
                } else if (pin.fieldOnly) {
                    if (!keyPickerOpen || keyPickerPinId != pin.id) {
                        DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                        DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                        DrawNodeText(pin.defaultValue.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, WHITE);
                        DrawNodeText("v", fieldRect.x + fieldRect.width - 14 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, LIGHTGRAY);
                    }
                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !keyPickerOpen && !nodeMenuOpen) {
                        keyPickerKind = PinPickerKind::NodeMode;
                        keyPickerPinId = pin.id;
                        keyPickerPos = {fieldRect.x, fieldRect.y + fieldRect.height};
                        keyPickerWidth = fieldRect.width;
                        keyPickerJustOpened = true;
                        keyPickerOpen = true;
                        editingPinId = 0;
                        listeningForKeyPinId = 0;
                    }
                } else if ((node.type == "Input_Key" && pin.name == "Key") ||
                           (node.type == "Override_Input" && pin.name == "New Key")) {
                    float listenBtnW = 22;
                    Rectangle textRect = {fieldRect.x, fieldRect.y, fieldRect.width - listenBtnW - 4, fieldRect.height};
                    Rectangle listenBtn = {fieldRect.x + fieldRect.width - listenBtnW, fieldRect.y, listenBtnW, fieldRect.height};
                    bool listening = (listeningForKeyPinId == pin.id);

                    if (!keyPickerOpen || keyPickerPinId != pin.id) {
                        std::string display = pin.defaultValue;
                        for (char& c : display) if (c == '_') c = ' ';
                        DrawRectangleRec(textRect, {35, 35, 40, 255});
                        DrawRectangleLinesEx(textRect, 1, {60, 60, 70, 255});
                        DrawNodeText(display.c_str(), textRect.x + 6 * canvasState.zoom, textRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, WHITE);
                    }

                    DrawRectangleRec(listenBtn, listening ? Color{160, 90, 30, 255} : Color{50, 50, 56, 255});
                    DrawRectangleLinesEx(listenBtn, 1, {80, 80, 90, 255});
                    DrawNodeText(listening ? "?" : "...", listenBtn.x + 5 * canvasState.zoom, listenBtn.y + 3 * canvasState.zoom, 11, canvasState.zoom,
                             listening ? WHITE : LIGHTGRAY);

                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && !nodeMenuOpen) {
                        if (CheckCollisionPointRec(mousePos, listenBtn)) {
                            listeningForKeyPinId = pin.id;
                            editingPinId = 0;
                            keyPickerOpen = false;
                            keyPickerPinId = 0;
                        } else if (CheckCollisionPointRec(mousePos, textRect)) {
                            keyPickerKind = PinPickerKind::Key;
                            keyPickerPinId = pin.id;
                            keyPickerPos = {textRect.x, textRect.y + textRect.height};
                            keyPickerWidth = fieldRect.width;
                            keyPickerJustOpened = true;
                            keyPickerOpen = true;
                            editingPinId = 0;
                            listeningForKeyPinId = 0;
                        }
                    }
                } else if (pin.name == "Function Name" && IsTimerFunctionNameNode(node.type)) {
                    if (!keyPickerOpen || keyPickerPinId != pin.id) {
                        DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                        DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                        DrawNodeText(pin.defaultValue.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, WHITE);
                    }

                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !nodeMenuOpen) {
                        keyPickerKind = PinPickerKind::FunctionName;
                        keyPickerPinId = pin.id;
                        keyPickerPos = {fieldRect.x, fieldRect.y + fieldRect.height};
                        keyPickerWidth = fieldRect.width;
                        keyPickerJustOpened = true;
                        keyPickerOpen = true;
                        editingPinId = 0;
                        listeningForKeyPinId = 0;
                    }
                } else if (pin.name == "Component" && pin.type == PinType::Object) {
                    if (!keyPickerOpen || keyPickerPinId != pin.id) {
                        std::string display = pin.defaultValue.empty() ? std::string("Auto") : ComponentRefs::Label(ActiveGraph().GetComponents(), pin.defaultValue);
                        for (char& c : display) if (c == '_') c = ' ';
                        DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                        DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                        DrawNodeText(display.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, WHITE);
                    }

                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !nodeMenuOpen) {
                        keyPickerKind = PinPickerKind::ComponentRef;
                        keyPickerPinId = pin.id;
                        keyPickerPos = {fieldRect.x, fieldRect.y + fieldRect.height};
                        keyPickerWidth = fieldRect.width;
                        keyPickerJustOpened = true;
                        keyPickerOpen = true;
                        editingPinId = 0;
                        listeningForKeyPinId = 0;
                    }
                } else if (pin.name == "Class" && Stargraph::IsClassTypedNode(node.type)) {
                    std::string classPath = pin.defaultValue.c_str();
                    std::string display = "None";
                    if (!classPath.empty()) {
                        size_t slash = classPath.find_last_of("/\\");
                        std::string filename = (slash == std::string::npos) ? classPath : classPath.substr(slash + 1);
                        size_t dot = filename.find_last_of('.');
                        display = (dot == std::string::npos) ? filename : filename.substr(0, dot);
                    }
                    DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                    DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                    DrawNodeText(display.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, WHITE);

                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !nodeMenuOpen) {
                        actorClassPickerPinId = pin.id;
                        actorClassPicker.OpenWithExtras({fieldRect.x, fieldRect.y + fieldRect.height}, ".staractor",
                                                         node.type == "Spawn_Actor" ? BasicActorClassPickerEntries() : QueryClassPickerEntries());
                        editingPinId = 0;
                    }
                    if (actorClassPickerPinId == pin.id) {
                        std::string pickedClass;
                        if (actorClassPicker.Render(pickedClass)) {
                            pin.defaultValue = pickedClass;
                            if (!pickedClass.empty()) {
                                ActorClassCache::Get().GetOrLoad(pickedClass);
                                ObjectKindRegistry::Get().RegisterKindIfUnknown(pickedClass, "Actor");
                            }
                            ActiveGraph().ApplyClassPin(node);
                            isDirty = true;
                            actorClassPickerPinId = 0;
                        }
                    }
                } else if (!StargraphPinAssetExtension(pin).empty()) {
                    std::string assetPath = pin.defaultValue.c_str();
                    std::string display = "None";
                    if (!assetPath.empty()) {
                        size_t slash = assetPath.find_last_of("/\\");
                        std::string filename = (slash == std::string::npos) ? assetPath : assetPath.substr(slash + 1);
                        size_t dot = filename.find_last_of('.');
                        display = (dot == std::string::npos) ? filename : filename.substr(0, dot);
                    }
                    DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                    DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                    DrawNodeText(display.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom,
                             assetPath.empty() ? Color{140,140,150,255} : WHITE);

                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !nodeMenuOpen) {
                        actorClassPickerPinId = pin.id;
                        actorClassPicker.Open({fieldRect.x, fieldRect.y + fieldRect.height}, StargraphPinAssetExtension(pin));
                        editingPinId = 0;
                    }
                    if (actorClassPickerPinId == pin.id) {
                        std::string pickedAsset;
                        if (actorClassPicker.Render(pickedAsset)) {
                            pin.defaultValue = pickedAsset;
                            isDirty = true;
                            actorClassPickerPinId = 0;
                        }
                    }
                } else if (node.type == "Override_Input" && pin.name == "Mapping") {
                    if (!keyPickerOpen || keyPickerPinId != pin.id) {
                        std::string display = pin.defaultValue;
                        for (char& c : display) if (c == '_') c = ' ';
                        DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                        DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                        DrawNodeText(display.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom, WHITE);
                    }

                    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !nodeMenuOpen) {
                        keyPickerKind = PinPickerKind::MappingName;
                        keyPickerPinId = pin.id;
                        keyPickerPos = {fieldRect.x, fieldRect.y + fieldRect.height};
                        keyPickerWidth = fieldRect.width;
                        keyPickerJustOpened = true;
                        keyPickerOpen = true;
                        editingPinId = 0;
                        listeningForKeyPinId = 0;
                    }
                } else {
                    bool allowActivate = (linkFromPin == -1);
                    const char* targetPlaceholder = nullptr;
                    if (pin.name == "Target" && pin.defaultValue.empty()) {
                        const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate(node.type);
                        if (tmpl && (tmpl->category == "Actor" || tmpl->category == "Timers")) targetPlaceholder = "self";
                    }

                    if (!pinEditChrome) {
                        pinEditChrome = new Widget();
                        auto* root = new WidgetElement();
                        pinEditChrome->SetRoot(root);
                        pinEditField = new TextElement();
                        pinEditField->editable = true;
                        pinEditField->allowNewlines = false;
                        pinEditField->color = UITheme::Get().textPrimary;
                        pinEditField->fontSize = 11.0f;
                        pinEditField->backgroundColor = UITheme::Get().fieldBg;
                        pinEditField->borderColor = UITheme::Get().fieldBorder;
                        pinEditField->editingBorderColor = UITheme::Get().accent;
                        pinEditField->onTextCommitted = [this](const std::string& text) {
                            Pin* p = ActiveGraph().FindPin(editingPinId);
                            if (p) { p->defaultValue = text; isDirty = true; }
                            editingPinId = 0;
                        };
                        root->AddChild(pinEditField);
                    }

                    if (allowActivate && editingPinId == pin.id) {
                        pinEditField->fontSize = 11.0f * canvasState.zoom;
                        pinEditField->size = { fieldRect.width, fieldRect.height };
                        pinEditField->offset = { fieldRect.x, fieldRect.y };
                        pinEditField->placeholder = targetPlaceholder ? targetPlaceholder : "";
                        pinEditActiveThisFrame = true;
                        if (!pinEditField->isEditing) {
                            pinEditField->text = pin.defaultValue;
                            pinEditField->StartEditing();
                        }
                    } else {
                        std::string display = (pin.defaultValue.empty() && targetPlaceholder) ? targetPlaceholder : pin.defaultValue;
                        DrawRectangleRec(fieldRect, {35, 35, 40, 255});
                        DrawRectangleLinesEx(fieldRect, 1, {60, 60, 70, 255});
                        DrawNodeText(display.c_str(), fieldRect.x + 6 * canvasState.zoom, fieldRect.y + 5 * canvasState.zoom, 11, canvasState.zoom,
                                 pin.defaultValue.empty() ? Color{140,140,150,255} : WHITE);
                        if (allowActivate && pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, fieldRect) && !nodeMenuOpen) {
                            editingPinId = pin.id;
                            keyPickerOpen = false;
                            keyPickerPinId = 0;
                            listeningForKeyPinId = 0;
                        }
                    }
                }
                inputY += scaledPinHeight;
            }

            if (!pin.fieldOnly && CheckCollisionPointCircle(mousePos, pinPos, scaledRadius + 4) && CheckCollisionPointRec(mousePos, graphArea)) {
                DrawCircleV(pinPos, scaledRadius + 2, {255, 255, 255, 60});
                if (pressedInGraph(MOUSE_BUTTON_LEFT)) {
                    if (linked && IsKeyDown(KEY_LEFT_ALT)) {
                        RemoveLinkFromPin(pin.id);
                    } else if (linked && IsKeyDown(KEY_LEFT_CONTROL)) {
                        BeginReroute(pin.id);
                    } else if (linkFromPin == -1) {
                        linkFromPin = pin.id; linkFromIsOutput = false;
                    }
                } else if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && linkFromPin != -1) {
                    TryCompleteLink(pin.id, true);
                }
            }
        }

        float outputY = ny + scaledHeaderHeight + scaledPinHeight * 0.5f;
        for (size_t i = 0; i < node.outputs.size(); i++) {
            const Pin& pin = node.outputs[i];
            if (ActiveGraph().IsPinHidden(node, pin)) continue;
            Vector2 pinPos = {nx + scaledNodeWidth - pinRadius * canvasState.zoom - 2, outputY};
            Color pinColor = GetPinColor(pin);

            bool linked = false;
            for (const Link& lk : ActiveGraph().GetLinks()) if (lk.outputPinId == pin.id) { linked = true; break; }

            float scaledRadius = pinRadius * canvasState.zoom;

            DrawPinShape(pinPos, scaledRadius, pinColor, linked, pin.type == PinType::Array);

            if (pin.name != "Out") {
                int labelSize = ScaledTextSize(12.0f, canvasState.zoom);
                float textW = labelSize >= 4 ? (float)MeasureText(pin.name.c_str(), labelSize) : 0.0f;
                DrawNodeText(pin.name.c_str(), pinPos.x - textW - 12 * canvasState.zoom, outputY - 8 * canvasState.zoom, 12, canvasState.zoom, LIGHTGRAY);
            }
            outputY += pinHeight * canvasState.zoom;

if (CheckCollisionPointCircle(mousePos, pinPos, scaledRadius + 4) && CheckCollisionPointRec(mousePos, graphArea)) {
                DrawCircleV(pinPos, scaledRadius + 2, {255, 255, 255, 60});
                if (pressedInGraph(MOUSE_BUTTON_LEFT) && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                    if (linked && IsKeyDown(KEY_LEFT_ALT)) {
                        RemoveLinkFromPin(pin.id);
                    } else if (linked && IsKeyDown(KEY_LEFT_CONTROL)) {
                        BeginReroute(pin.id);
                    } else if (linkFromPin == -1) {
                        linkFromPin = pin.id; linkFromIsOutput = true;
                    }
                } else if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT) && linkFromPin != -1) {
                    TryCompleteLink(pin.id, false);
                }
            }
        }

        if (ActiveGraph().HasCollapsiblePins(node)) {
            float barHeight = kCollapseBarHeight * canvasState.zoom;
            Rectangle collapseBar = {nx + 1, ny + nh - barHeight, scaledNodeWidth - 2, barHeight - 1};
            bool barHovered = !WidgetInput::IsMouseBlocked() && CheckCollisionPointRec(mousePos, collapseBar) && CheckCollisionPointRec(mousePos, graphArea);
            DrawRectangleRec(collapseBar, barHovered ? Color{58, 62, 72, 255} : Color{46, 49, 56, 255});
            float arrowX = collapseBar.x + collapseBar.width * 0.5f;
            float arrowY = collapseBar.y + collapseBar.height * 0.5f;
            float arrowHalfWidth = 4.0f * canvasState.zoom;
            float arrowHalfHeight = 2.5f * canvasState.zoom;
            Color arrowColor = barHovered ? Color{220, 220, 225, 255} : Color{150, 152, 160, 255};
            if (node.expanded) {
                DrawTriangle({arrowX, arrowY - arrowHalfHeight}, {arrowX - arrowHalfWidth, arrowY + arrowHalfHeight}, {arrowX + arrowHalfWidth, arrowY + arrowHalfHeight}, arrowColor);
            } else {
                DrawTriangle({arrowX, arrowY + arrowHalfHeight}, {arrowX + arrowHalfWidth, arrowY - arrowHalfHeight}, {arrowX - arrowHalfWidth, arrowY - arrowHalfHeight}, arrowColor);
            }
            if (barHovered && pressedInGraph(MOUSE_BUTTON_LEFT) && linkFromPin == -1 && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                node.expanded = !node.expanded;
                continue;
            }
        }

        if (CheckCollisionPointRec(mousePos, {nx, ny, scaledNodeWidth, scaledHeaderHeight}) && CheckCollisionPointRec(mousePos, graphArea)) {
            if (pressedInGraph(MOUSE_BUTTON_LEFT) && linkFromPin == -1 && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
                if (IsKeyDown(KEY_LEFT_CONTROL)) {
                    bool found = false;
                    for (int sid : selectedNodeIds) if (sid == nodeIdInt) { found = true; break; }
                    if (found) {
                        selectedNodeIds.erase(std::remove(selectedNodeIds.begin(), selectedNodeIds.end(), nodeIdInt), selectedNodeIds.end());
                    } else {
                        if (selectedNodeId != -1 && selectedNodeId != nodeIdInt) {
                            bool already = false;
                            for (int sid : selectedNodeIds) if (sid == selectedNodeId) { already = true; break; }
                            if (!already) selectedNodeIds.push_back(selectedNodeId);
                        }
                        selectedNodeIds.push_back(nodeIdInt);
                        selectedNodeId = nodeIdInt;
                    }
                } else {
                    bool inMulti = false;
                    for (int sid : selectedNodeIds) if (sid == nodeIdInt) { inMulti = true; break; }
                    if (!inMulti) {
                        selectedNodeIds.clear();
                    }
                    selectedNodeId = nodeIdInt;
                }
                selectedVariableIndex = -1;
                lastValidVariableIndex = -1;
                selectedFunctionIndex = -1;
                lastValidFunctionIndex = -1;
                actorEditor.ClearSelection();
                selectedLocalVariableIndex = -1;
                lastValidLocalVariableIndex = -1;
                draggingNode = true;
                nodeDragOffset = {mousePos.x - nx, mousePos.y - ny};
                break;
            }
        }

        if (draggingNode && selectedNodeId == nodeIdInt && IsMouseButtonDown(MOUSE_BUTTON_LEFT) && !pressedInGraph(MOUSE_BUTTON_LEFT)) {
            Vector2 rawWorld = GraphCanvas::ScreenToWorld(canvasState, graphArea,
                {mousePos.x - nodeDragOffset.x, mousePos.y - nodeDragOffset.y});
            Vector2 snapped = GraphCanvas::SnapToGrid(rawWorld);
            float snappedX = snapped.x;
            float snappedY = snapped.y;
            float deltaX = snappedX - node.posX;
            float deltaY = snappedY - node.posY;
            node.posX = snappedX;
            node.posY = snappedY;

            if (!selectedNodeIds.empty()) {
                for (Node& other : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
                    int oid = std::stoi(other.id);
                    if (oid == nodeIdInt) continue;
                    for (int sid : selectedNodeIds) {
                        if (sid == oid) {
                            Vector2 otherSnapped = GraphCanvas::SnapToGrid({other.posX + deltaX, other.posY + deltaY});
                            other.posX = otherSnapped.x;
                            other.posY = otherSnapped.y;
                            break;
                        }
                    }
                }
            }
            isDirty = true;
        }
    }

    if (boxSelecting) {
        Rectangle box = GraphCanvas::NormalizeBox(boxSelectStart, boxSelectEnd);
        DrawRectangleLinesEx(box, 1, {100, 160, 230, 200});
        DrawRectangleRec(box, {100, 160, 230, 30});
    }

    if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
        draggingNode = false;
        if (linkFromPin != -1) {
            bool hitPin = false;
            for (const Node& node : ActiveGraph().GetNodes()) {
                for (const Pin& pin : node.inputs) {
                    if (ActiveGraph().IsPinHidden(node, pin)) continue;
                    if (CheckCollisionPointCircle(mousePos, GetPinPos(node, pin), pinRadius * canvasState.zoom + 4)) { hitPin = true; break; }
                }
                for (const Pin& pin : node.outputs) {
                    if (ActiveGraph().IsPinHidden(node, pin)) continue;
                    if (CheckCollisionPointCircle(mousePos, GetPinPos(node, pin), pinRadius * canvasState.zoom + 4)) { hitPin = true; break; }
                }
                if (hitPin) break;
            }
            if (!hitPin && CheckCollisionPointRec(mousePos, graphArea)) {
                filterCompatibleWithPin = linkFromPin;
                nodeMenuOpen = true;
                nodeMenuJustOpened = true;
                nodeMenuPos = mousePos;
                nodeMenuScrollOffset = 0;
                nodeMenuSearch.clear();
                nodeMenuHighlighted = 0;
            }
            CancelLink();
        }
    }

    if (keyPickerOpen) {
        RenderKeyPickerPopup();
    }

    if (draggingNode || linkFromPin != -1 || keyPickerOpen || IsMouseButtonDown(MOUSE_BUTTON_LEFT) || IsMouseButtonDown(MOUSE_BUTTON_RIGHT)) tooltip.Begin();
    tooltip.Draw(graphArea, mousePos);

    EndScissorMode();

    bool varDragIsLocal = DragDrop::Matches("StargraphLocalVariable");
    if (DragDrop::Matches("StargraphVariable") || varDragIsLocal) {
        Vector2 mp = GetMousePosition();
        Stargraph& sourceGraph = varDragIsLocal ? ActiveGraph() : graph;
        int varIndex = atoi(DragDrop::Payload().c_str());
        if (varIndex >= 0 && varIndex < (int)sourceGraph.GetVariables().size()) {
            const Variable& var = sourceGraph.GetVariables()[varIndex];
            bool ctrl = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL);
            bool alt  = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
            bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
            std::string hint = "  (Alt=Set, Ctrl=Save, Ctrl+Alt=Load Saved, Shift=Get Saved)";
            DrawText(hint.c_str(), (int)(mp.x + 18), (int)(mp.y + 18), 12, {130, 130, 140, 255});

            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (CheckCollisionPointRec(mp, graphArea)) {
                    Node* node = nullptr;
                    if (ctrl && alt) {
                        node = ActiveGraph().CreateNode("Load_Saved_Variable");
                        node->title = "Load Saved: " + var.name;
                        for (Pin& p : node->inputs) {
                            if (p.name == "Variable_Name") p.defaultValue = var.name;
                        }
                        for (Pin& p : node->outputs) {
                            if (p.name == "Value") { ApplyVariableToPin(p, var); }
                        }
                    } else if (ctrl) {
                        node = ActiveGraph().CreateNode("Save_Variable");
                        node->title = "Save: " + var.name;
                        for (Pin& p : node->inputs) {
                            if (p.name == "Variable_Name") p.defaultValue = var.name;
                        }
                    } else if (shift) {
                        node = ActiveGraph().CreateNode("Get_Saved_Variable");
                        node->title = "Get Saved: " + var.name;
                        for (Pin& p : node->inputs) {
                            if (p.name == "Variable_Name") p.defaultValue = var.name;
                        }
                        for (Pin& p : node->outputs) {
                            if (p.name == "Value") { ApplyVariableToPin(p, var); }
                        }
                    } else if (alt) {
                        node = ActiveGraph().CreateNode("Set_Variable");
                        node->title = "Set: " + var.name;
                        for (Pin& p : node->inputs) {
                            if (p.name == "Variable_Name") p.defaultValue = var.name;
                            if (p.name == "Value")         { ApplyVariableToPin(p, var); }
                        }
                    } else {
                        node = ActiveGraph().CreateNode("Get_Variable");
                        node->title = "Get: " + var.name;
                        for (Pin& p : node->inputs) {
                            if (p.name == "Variable_Name") p.defaultValue = var.name;
                        }
                        for (Pin& p : node->outputs) {
                            if (p.name == "Value") { ApplyVariableToPin(p, var); }
                        }
                    }

                    Vector2 snapped = GraphCanvas::SnapToGrid(GraphCanvas::ScreenToWorld(canvasState, graphArea, mp));
                    node->posX = snapped.x;
                    node->posY = snapped.y;
                    isDirty = true;
                }
                DragDrop::Consume();
            }
        }
    }

    if (DragDrop::Matches("StargraphInherited")) {
        const Vector2 mp = GetMousePosition();
        std::string nodeId = DragDrop::Payload();
        const bool alt = IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT);
        const bool variable = nodeId.rfind("Get_External_Var:", 0) == 0;
        if (variable) DrawText("(Alt=Set)", (int)(mp.x + 18), (int)(mp.y + 18), 12, { 130, 130, 140, 255 });
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, graphArea)) {
                if (variable && alt) nodeId = "Set_External_Var:" + nodeId.substr(17);
                nodeMenuPos = mp;
                filterCompatibleWithPin = -1;
                SpawnNodeFromMenu(nodeId, "");
                isDirty = true;
            }
            DragDrop::Consume();
        }
    }

    if (DragDrop::Matches("StargraphFunction")) {
        Vector2 mp = GetMousePosition();
        int funcIndex = atoi(DragDrop::Payload().c_str());
        if (funcIndex >= 0 && funcIndex < (int)graph.GetFunctions().size()) {
            if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
                if (CheckCollisionPointRec(mp, graphArea)) {
                    const FunctionDef& func = graph.GetFunctions()[funcIndex];
                    Node* node = ActiveGraph().CreateNode("Call_Function");
                    node->title = "Call: " + func.name;
                    for (Pin& p : node->inputs) {
                        if (p.name == "Function Name") p.defaultValue = func.name;
                    }
                    graph.RefreshCallFunctionPins(*node, ActiveGraph());
                    Vector2 snapped = GraphCanvas::SnapToGrid(GraphCanvas::ScreenToWorld(canvasState, graphArea, mp));
                    node->posX = snapped.x;
                    node->posY = snapped.y;
                    isDirty = true;
                }
                DragDrop::Consume();
            }
        }
    }

    if (DragDrop::Matches(LevelItems::DragKind) && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)
        && CheckCollisionPointRec(GetMousePosition(), graphArea)) {
        LevelItems::Item item;
        if (LevelItems::Parse(DragDrop::Payload(), item)) {
            std::string type = item.isEvent ? std::string() : std::string("Get_Level_Actor");
            if (item.isEvent) {
                for (const auto& [key, candidate] : NodeRegistry::Get().GetAllTemplates()) {
                    if (candidate.boundComponentType == item.componentType && candidate.boundComponentEvent == item.eventName)
                        type = candidate.type;
                }
            }
            auto& target = item.isEvent ? graph : ActiveGraph();
            Node* node = type.empty() ? nullptr : target.CreateNode(type);
            if (node) {
                for (Pin& p : node->inputs) {
                    if (p.name == "Component") p.defaultValue = item.componentName;
                    if (p.name == "Actor") p.defaultValue = item.actorName;
                }
                if (!item.isEvent) {
                    node->title = "Get: " + item.actorName;
                    node->componentClass = item.actorClass;
                    for (Pin& p : node->outputs) {
                        if (p.name == "Out" && !item.actorClass.empty()) p.objectKind = item.actorClass;
                    }
                }
                const Vector2 snapped = GraphCanvas::SnapToGrid(GraphCanvas::ScreenToWorld(canvasState, graphArea, GetMousePosition()));
                node->posX = snapped.x;
                node->posY = snapped.y;
                isDirty = true;
            }
        }
        DragDrop::Consume();
    }

    if (DragDrop::Matches("StargraphComponent")) {
        Vector2 mp = GetMousePosition();
        const std::string& compId = DragDrop::Payload();
        const ComponentDecl* comp = nullptr;
        std::vector<ComponentDecl> droppable = InheritedComponentsOf(graph.parentClass);
        droppable.insert(droppable.end(), graph.GetComponents().begin(), graph.GetComponents().end());
        for (const ComponentDecl& c : droppable) {
            if (c.id == compId) { comp = &c; break; }
        }
        if (comp && IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, graphArea)) {
                Node* node = ActiveGraph().CreateNode("Get_Component");
                node->title = "Get: " + comp->name;
                node->componentClass = comp->componentType;
                for (Pin& p : node->inputs) {
                    if (p.name == "Component_Name") p.defaultValue = comp->name;
                }
                Vector2 snapped = GraphCanvas::SnapToGrid(GraphCanvas::ScreenToWorld(canvasState, graphArea, mp));
                node->posX = snapped.x;
                node->posY = snapped.y;
                isDirty = true;
            }
            DragDrop::Consume();
        }
    }

    if (elementDragActive) {
        Vector2 mp = GetMousePosition();
        std::string label = "Get: " + elementDragName;
        int w = (int)MeasureText(label.c_str(), 12) + 12;
        DrawRectangleRec({mp.x + 12, mp.y - 4, (float)w, 20}, {60, 60, 65, 255});
        DrawRectangleLinesEx({mp.x + 12, mp.y - 4, (float)w, 20}, 1, {100, 100, 110, 255});
        DrawText(label.c_str(), (int)(mp.x + 18), (int)(mp.y), 12, WHITE);

        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            if (CheckCollisionPointRec(mp, graphArea)) {
                Node* node = ActiveGraph().CreateNode("Get_Widget_Element");
                node->title = "Get: " + elementDragName;
                node->componentClass = elementDragClass;
                for (Pin& p : node->inputs) {
                    if (p.name == "Element_Name") p.defaultValue = elementDragName;
                }
                for (Pin& p : node->outputs) {
                    if (p.name == "Element") p.objectKind = elementDragClass;
                }
                Vector2 snapped = GraphCanvas::SnapToGrid(GraphCanvas::ScreenToWorld(canvasState, graphArea, mp));
                node->posX = snapped.x;
                node->posY = snapped.y;
                isDirty = true;
            }
            elementDragActive = false;
        }
    }

    if (pressedInGraph(MOUSE_BUTTON_LEFT) && CheckCollisionPointRec(mousePos, graphArea) && linkFromPin == -1 && !draggingNode && editingPinId == 0 && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen()) {
        if (!GetNodeAtPos(mousePos)) {
            if (!IsKeyDown(KEY_LEFT_CONTROL)) {
                selectedNodeId = -1;
                selectedNodeIds.clear();
            }
            boxSelecting = true;
            boxSelectStart = mousePos;
            boxSelectEnd = mousePos;
        }
    }

    if (boxSelecting) {
        boxSelectEnd = mousePos;
        if (IsMouseButtonReleased(MOUSE_BUTTON_LEFT)) {
            boxSelecting = false;
            Rectangle sel = GraphCanvas::NormalizeBox(boxSelectStart, boxSelectEnd);
            if (sel.width > 4 || sel.height > 4) {
                if (!IsKeyDown(KEY_LEFT_CONTROL)) selectedNodeIds.clear();
                for (const Node& node : ActiveGraph().GetNodes()) {
                    float nx2 = graphArea.x + node.posX * canvasState.zoom + canvasState.scroll.x;
                    float ny2 = graphArea.y + node.posY * canvasState.zoom + canvasState.scroll.y;
                    float nw2 = GetNodeWidth(node) * canvasState.zoom;
                    float nh2 = GetNodeHeight(node) * canvasState.zoom;
                    if (CheckCollisionRecs(sel, {nx2, ny2, nw2, nh2})) {
                        int nid = std::stoi(node.id);
                        bool found = false;
                        for (int sid : selectedNodeIds) if (sid == nid) { found = true; break; }
                        if (!found) selectedNodeIds.push_back(nid);
                    }
                }
                if (!selectedNodeIds.empty()) selectedNodeId = selectedNodeIds.back();
            }
        }
    }

    if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT) && CheckCollisionPointRec(mousePos, graphArea) && linkFromPin == -1 && !keyPickerOpen && !nodeMenuOpen && !actorClassPicker.IsOpen() && !nodeContextMenu.IsOpen()) {
        if (!canvasState.didPan) {
        filterCompatibleWithPin = -1;
        nodeMenuOpen = true;
        nodeMenuJustOpened = true;
        nodeMenuPos = mousePos;
        nodeMenuScrollOffset = 0;
        nodeMenuSearch.clear();
        nodeMenuHighlighted = 0;
        }
    }

    if (pinEditChrome) {
        if (!pinEditActiveThisFrame && pinEditField->isEditing) {
            pinEditField->OnDeselected();
        }
        Rectangle pinEditBounds = { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() };
        float pinEditDt = GetFrameTime();
        pinEditChrome->Tick(pinEditDt, pinEditBounds, 1.0f);
        if (pinEditActiveThisFrame) {
            WidgetInput::ProcessInput(pinEditChrome, WidgetInput::kEditorDevice, pinEditDt, GetMousePosition(), 1.0f);
            pinEditChrome->Draw(pinEditBounds, 1.0f);
        }
    }
    pinEditActiveThisFrame = false;

    const bool graphKeys = WidgetInput::ScopeHasKeyboard();

    if (graphKeys && IsKeyPressed(KEY_DELETE) && selectedNodeId != -1) DeleteSelected();

    if (graphKeys && IsKeyDown(KEY_LEFT_CONTROL) && editingPinId == 0) {
        if (KeyLayout::Pressed('c')) CopySelectedNodes();
        else if (KeyLayout::Pressed('v')) PasteNodes();
        else if (KeyLayout::Pressed('d')) DuplicateSelected();
    }

    if (graphKeys && IsKeyDown(KEY_LEFT_CONTROL) && IsKeyPressed(KEY_S) && isDirty) {
        SaveGraph();
    }
}

void StargraphEditorPanel::SpawnNodeFromMenu(const std::string& nodeTypeIdIn, const std::string& sourceKind) {
    std::string nodeTypeId = nodeTypeIdIn;
    std::string nodeType = nodeTypeId;
    std::string eventName;
    std::string functionName;
    std::string mappingName;
    std::string externalVarName;
    std::string externalCompName;
    std::string boundElementId;
    bool isExternalSet = false;
    if (nodeType.rfind(kBoundElementEventPrefix, 0) == 0) {
        std::string rest = nodeType.substr(kBoundElementEventPrefix.size());
        size_t separator = rest.find(':');
        if (separator != std::string::npos) {
            boundElementId = rest.substr(separator + 1);
            nodeType = rest.substr(0, separator);
        }
    } else if (nodeType.rfind("Call_Custom_Event:", 0) == 0) {
        eventName = nodeType.substr(18);
        nodeType = "Call_Custom_Event";
    } else if (nodeType.rfind("Call_Function:", 0) == 0) {
        functionName = nodeType.substr(14);
        nodeType = "Call_Function";
    } else if (nodeType.rfind("Call_Actor_Function:", 0) == 0) {
        functionName = nodeType.substr(20);
        nodeType = "Call_Actor_Function";
    } else if (nodeType.rfind("Input_Mapping:", 0) == 0) {
        mappingName = nodeType.substr(14);
        nodeType = "Input_Mapping";
    } else if (nodeType.rfind("Get_External_Var:", 0) == 0) {
        externalVarName = nodeType.substr(17);
        nodeType = "Get_Variable";
    } else if (nodeType.rfind("Set_External_Var:", 0) == 0) {
        externalVarName = nodeType.substr(17);
        nodeType = "Set_Variable";
        isExternalSet = true;
    } else if (nodeType.rfind("Get_External_Component:", 0) == 0) {
        externalCompName = nodeType.substr(23);
        nodeType = "Get_Component";
    }
    Node* node = ActiveGraph().CreateNode(nodeType);
    if (!boundElementId.empty()) {
        for (Pin& p : node->inputs) {
            if (p.name == "Element") { p.defaultValue = boundElementId; break; }
        }
        node->title = NodeMenuDisplayLabel(nodeTypeId);
    } else if (const NodeTemplate* spawnedTemplate = NodeRegistry::Get().GetTemplate(nodeType)) {
        if (!spawnedTemplate->menuLabel.empty()) node->title = spawnedTemplate->menuLabel;
    }
    if (!mappingName.empty()) {
        for (Pin& p : node->inputs) {
            if (p.name == "Mapping") { p.defaultValue = mappingName; break; }
        }
    }
    if (!eventName.empty()) {
        for (Pin& p : node->inputs) {
            if (p.name == "Event Name") {
                p.defaultValue = eventName;
                break;
            }
        }
        const bool otherEvent = ActorClassCache::IsClassPath(sourceKind);
        Node* targetEvent = otherEvent ? nullptr : graph.FindCustomEventByName(eventName);
        if (!targetEvent && !otherEvent && !sourceKind.empty()) {
            if (const Stargraph* ext = StargraphAssetCache::Get().GetOrLoad(sourceKind)) {
                targetEvent = const_cast<Stargraph*>(ext)->FindCustomEventByName(eventName);
            }
        }
        if (!targetEvent && (sourceKind.empty() || otherEvent)) {
            const ClassSignature inherited = InheritedSignatureOf(otherEvent ? sourceKind : graph.parentClass);
            if (const SigEvent* ev = inherited.FindEvent(eventName)) {
                AddSignaturePins(ActiveGraph(), *node, false, ev->params);
                node->title = "Event " + eventName;
            }
        }
        if (targetEvent) {
            std::vector<std::string> keep = {"Target", "Event Name"};
            for (const Pin& srcPin : targetEvent->outputs) {
                if (srcPin.type == PinType::Exec) continue;
                ActiveGraph().AddDynamicPin(*node, false, srcPin.name, srcPin.type);
                keep.push_back(srcPin.name);
            }
            std::vector<std::string> toRemove;
            for (Pin& p : node->inputs) {
                if (p.type == PinType::Exec) continue;
                bool keepIt = false;
                for (const std::string& k : keep) if (k == p.name) { keepIt = true; break; }
                if (!keepIt) toRemove.push_back(p.name);
            }
            for (const std::string& n : toRemove) ActiveGraph().RemoveDynamicPin(*node, false, n);
        }
    }
    if (!functionName.empty()) {
        for (Pin& p : node->inputs) {
            if (p.name == "Function Name") {
                p.defaultValue = functionName;
                break;
            }
        }
        const bool onOther = nodeType == "Call_Actor_Function";
        if (!onOther) graph.RefreshCallFunctionPins(*node, ActiveGraph());
        if (onOther || !graph.FindFunction(functionName)) {
            const ClassSignature inherited = InheritedSignatureOf(onOther ? sourceKind : graph.parentClass);
            if (const SigFunction* fn = inherited.FindFunction(functionName)) {
                AddSignaturePins(ActiveGraph(), *node, false, fn->params);
                AddSignaturePins(ActiveGraph(), *node, true, fn->returns);
                node->title = "Function " + functionName;
            }
        }
    }
    if (!externalVarName.empty()) {
        for (Pin& p : node->inputs) {
            if (p.name == "Variable_Name") { p.defaultValue = externalVarName; break; }
        }
        if (const Stargraph* ext = StargraphAssetCache::Get().GetOrLoad(sourceKind)) {
            for (const Variable& var : ext->GetVariables()) {
                if (var.name != externalVarName) continue;
                if (isExternalSet) {
                    for (Pin& p : node->inputs) if (p.name == "Value") { ApplyVariableToPin(p, var); break; }
                } else {
                    for (Pin& p : node->outputs) if (p.name == "Value") { ApplyVariableToPin(p, var); break; }
                }
                break;
            }
        }
        if (sourceKind.empty() || ActorClassCache::IsClassPath(sourceKind)) {
            const ClassSignature inherited = InheritedSignatureOf(sourceKind.empty() ? graph.parentClass : sourceKind);
            if (const SigVariable* v = inherited.FindVariable(externalVarName)) {
                Variable typed;
                typed.type = PinTypeOf(v->type);
                typed.isArray = v->type.isArray;
                typed.objectKind = v->type.objectKind;
                for (Pin& p : isExternalSet ? node->inputs : node->outputs)
                    if (p.name == "Value") { ApplyVariableToPin(p, typed); break; }
            }
        }
        node->title = (isExternalSet ? "Set: " : "Get: ") + externalVarName;
    }
    if (!externalCompName.empty()) {
        for (Pin& p : node->inputs) {
            if (p.name == "Component_Name") { p.defaultValue = externalCompName; break; }
        }
        if (const Stargraph* ext = StargraphAssetCache::Get().GetOrLoad(sourceKind)) {
            for (const ComponentDecl& comp : ext->GetComponents()) {
                if (comp.name != externalCompName) continue;
                node->componentClass = comp.componentType;
                break;
            }
        }
        if (sourceKind.empty() || ActorClassCache::IsClassPath(sourceKind)) {
            for (const ComponentDecl& comp : InheritedComponentsOf(sourceKind.empty() ? graph.parentClass : sourceKind))
                if (comp.name == externalCompName) node->componentClass = comp.componentType;
        }
        if (node->componentClass.empty()) {
            for (const BasicActorDef& def : GetBasicActorDefs()) {
                if (def.kindName != sourceKind) continue;
                for (const ComponentDecl& comp : def.components) {
                    if (comp.name != externalCompName) continue;
                    node->componentClass = comp.componentType;
                    break;
                }
                if (!node->componentClass.empty()) break;
            }
        }
        node->title = "Get: " + externalCompName;
    }
    Vector2 snapped = GraphCanvas::SnapToGrid(GraphCanvas::ScreenToWorld(canvasState, graphArea, nodeMenuPos));
    node->posX = snapped.x;
    node->posY = snapped.y;

    if (filterCompatibleWithPin != -1) {
        const Pin* fromPin = nullptr;
        bool fromIsOutput = false;
        const Node* fromNode = nullptr;
        for (const Node& n : ActiveGraph().GetNodes()) {
            for (const Pin& pin : n.outputs) if (pin.id == filterCompatibleWithPin) { fromPin = &pin; fromIsOutput = true; fromNode = &n; }
            for (const Pin& pin : n.inputs)  if (pin.id == filterCompatibleWithPin) { fromPin = &pin; fromIsOutput = false; fromNode = &n; }
        }
        if (fromPin) {
            std::string sourceKind = EffectivePinObjectKind(fromNode, *fromPin);
            auto linkSpawned = [&](int spawnedOutputPinId, int spawnedInputPinId) {
                for (int other : ActiveGraph().ReplaceLinksForConnection(spawnedOutputPinId, spawnedInputPinId)) {
                    RefreshWildcardPins(ActiveGraph().FindNodeByPinId(other));
                }
                ActiveGraph().AddLink({spawnedOutputPinId, spawnedInputPinId});
            };
            if (IsRerouteNode(*node)) {
                if (fromIsOutput && !node->inputs.empty()) linkSpawned(filterCompatibleWithPin, node->inputs[0].id);
                else if (!fromIsOutput && !node->outputs.empty()) linkSpawned(node->outputs[0].id, filterCompatibleWithPin);
            } else if (fromIsOutput) {
                for (const Pin& p : node->inputs) {
                    if (p.collapsed) continue;
                    if (p.type == PinType::Wildcard) { if (fromPin->type == PinType::Array) continue; linkSpawned(filterCompatibleWithPin, p.id); break; }
                    if (p.type != fromPin->type) continue;
                    if (p.type == PinType::Array && !ArrayElementsCompatible(*fromPin, p)) continue;
                    if (p.type == PinType::Object) {
                        if (!ObjectKindRegistry::Get().IsCompatible(sourceKind, p.objectKind)) continue;
                    }
                    linkSpawned(filterCompatibleWithPin, p.id);
                    break;
                }
            } else {
                for (const Pin& p : node->outputs) {
                    if (p.collapsed) continue;
                    if (p.type == PinType::Wildcard) { if (fromPin->type == PinType::Array) continue; linkSpawned(p.id, filterCompatibleWithPin); break; }
                    if (p.type != fromPin->type) continue;
                    if (p.type == PinType::Array && !ArrayElementsCompatible(*fromPin, p)) continue;
                    if (p.type == PinType::Object) {
                        if (!ObjectKindRegistry::Get().IsCompatible(p.objectKind, sourceKind)) continue;
                    }
                    linkSpawned(p.id, filterCompatibleWithPin);
                    break;
                }
            }
            RefreshWildcardPins(node);
            RefreshWildcardPins(ActiveGraph().FindNodeByPinId(filterCompatibleWithPin));
        }
    }

    isDirty = true;
    CloseNodeMenu();
}

void StargraphEditorPanel::RenderNodeContextMenu() {
    if (!nodeMenuOpen) return;
    bool nodeMenuWasJustOpened = nodeMenuJustOpened;

    const auto& templates = NodeRegistry::Get().GetFilteredTemplates(filterCompatibleWithPin != -1);
    std::string searchLower = nodeMenuSearch;
    for (char& c : searchLower) c = (char)tolower(c);
    while (!searchLower.empty() && searchLower.back() == ' ') searchLower.pop_back();
    size_t searchStart = searchLower.find_first_not_of(' ');
    searchLower = (searchStart == std::string::npos) ? "" : searchLower.substr(searchStart);

    std::vector<std::pair<std::string, std::string>> entries;

    const Pin* dragFromPin = nullptr;
    bool dragFromIsOutput = false;
    Node* dragSourceNode = nullptr;
    std::string sourceKind;
    if (filterCompatibleWithPin != -1) {
        for (Node& node : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
            for (Pin& pin : node.outputs) if (pin.id == filterCompatibleWithPin) { dragFromPin = &pin; dragFromIsOutput = true; dragSourceNode = &node; break; }
            for (Pin& pin : node.inputs)  if (pin.id == filterCompatibleWithPin) { dragFromPin = &pin; dragFromIsOutput = false; dragSourceNode = &node; break; }
        }
        if (dragFromPin) sourceKind = EffectivePinObjectKind(dragSourceNode, *dragFromPin);
    }

    for (const auto& t : templates) {
        if (t.type == "Get_Variable" || t.type == "Set_Variable") continue;
        if (t.type == "Call_Custom_Event") continue;
        if (t.type == "Call_Function") continue;
        if (t.type == "Input_Mapping") continue;
        if (t.type == "Function_Entry") continue;
        if (t.type == "Return") continue;
        if (t.latent && ActiveGraphIsPure()) continue;
        if (!t.boundElementClass.empty()) continue;
        if (!t.engineBase.empty()) {
            const std::string base = ActorClassCache::Get().EngineBaseOf(graph.parentClass);
            if (t.engineBase != base && t.otherEngineBase != base) continue;
        }
        if (ActorClassCache::Get().EngineBaseOf(graph.parentClass) != "Actor" && IsActorOnlyNode(t)) continue;
        if (t.type == "Get_Parent_Actor_From_Widget" && !listWidgetElements) continue;
        if (!t.boundComponentType.empty()) {
            bool graphHasComponent = false;
            std::vector<ComponentDecl> usable = InheritedComponentsOf(graph.parentClass);
            usable.insert(usable.end(), graph.GetComponents().begin(), graph.GetComponents().end());
            for (const ComponentDecl& comp : usable) {
                if (comp.componentType == t.boundComponentType) { graphHasComponent = true; break; }
            }
            if (!graphHasComponent) continue;
        }

        if (!searchLower.empty()) {
            std::string typeLower = NodeMenuDisplayLabel(t.type);
            for (char& c : typeLower) c = (char)tolower(c);
            if (typeLower.find(searchLower) == std::string::npos) continue;
        }

        if (filterCompatibleWithPin != -1) {
            const Pin* fromPin = dragFromPin;
            bool fromIsOutput = dragFromIsOutput;
            if (fromPin) {
                bool hasCompatible = t.type == "Reroute";
                if (fromIsOutput) {
                    for (const Pin& p : t.createPins ? [&]() { Node tmp; t.createPins(&tmp); return tmp.inputs; }() : std::vector<Pin>{}) {
                        if (p.collapsed) continue;
                        if (p.type == PinType::Wildcard) { if (fromPin->type == PinType::Array) continue; hasCompatible = true; break; }
                        if (p.type != fromPin->type) continue;
                        if (p.type == PinType::Array && !ArrayElementsCompatible(*fromPin, p)) continue;
                        if (p.type == PinType::Object) {
                            if (ObjectKindRegistry::Get().IsCompatible(sourceKind, p.objectKind)) { hasCompatible = true; break; }
                        } else {
                            hasCompatible = true; break;
                        }
                    }
                } else {
                    for (const Pin& p : t.createPins ? [&]() { Node tmp; t.createPins(&tmp); return tmp.outputs; }() : std::vector<Pin>{}) {
                        if (p.collapsed) continue;
                        if (p.type == PinType::Wildcard) { if (fromPin->type == PinType::Array) continue; hasCompatible = true; break; }
                        if (p.type != fromPin->type) continue;
                        if (p.type == PinType::Array && !ArrayElementsCompatible(*fromPin, p)) continue;
                        if (p.type == PinType::Object) {
                            if (ObjectKindRegistry::Get().IsCompatible(p.objectKind, sourceKind)) { hasCompatible = true; break; }
                        } else {
                            hasCompatible = true; break;
                        }
                    }
                }

                if (!hasCompatible) continue;
            }
        }
        entries.push_back({t.category, t.type});
    }

    for (const Node& node : graph.GetNodes()) {
        if (node.type != "Custom_Event") continue;
        std::string eventName = node.title;
        if (eventName.empty()) continue;

        std::string typeLower = NodeMenuDisplayLabel("Call_Custom_Event:" + eventName);
        for (char& c : typeLower) c = (char)tolower(c);
        if (!searchLower.empty() && typeLower.find(searchLower) == std::string::npos) continue;

        entries.push_back({"Events", "Call_Custom_Event:" + eventName});
    }

    for (const FunctionDef& fn : graph.GetFunctions()) {
        if (fn.name.empty()) continue;

        std::string typeLower = NodeMenuDisplayLabel("Call_Function:" + fn.name);
        for (char& c : typeLower) c = (char)tolower(c);
        if (!searchLower.empty() && typeLower.find(searchLower) == std::string::npos) continue;

        entries.push_back({"Functions", "Call_Function:" + fn.name});
    }

    const bool otherClass = ActorClassCache::IsClassPath(sourceKind);
    if (sourceKind.empty() || otherClass || filterCompatibleWithPin == -1) {
        const std::string memberClass = otherClass ? sourceKind : graph.parentClass;
        auto offer = [&](const char* category, const std::string& id) {
            std::string label = NodeMenuDisplayLabel(id);
            for (char& c : label) c = (char)tolower(c);
            if (!searchLower.empty() && label.find(searchLower) == std::string::npos) return;
            for (const auto& e : entries) if (e.second == id) return;
            entries.push_back({category, id});
        };
        const ClassSignature inherited = InheritedSignatureOf(memberClass);
        for (const SigVariable& v : inherited.variables) {
            if (v.type.isArray || PinTypeOf(v.type) == PinType::None || (!otherClass && graph.FindVariable(v.name))) continue;
            offer("Variables", "Get_External_Var:" + v.name);
            offer("Variables", "Set_External_Var:" + v.name);
        }
        for (const SigFunction& fn : inherited.functions) offer("Functions", (otherClass ? "Call_Actor_Function:" : "Call_Function:") + fn.name);
        for (const SigEvent& ev : inherited.events) offer("Events", "Call_Custom_Event:" + ev.name);
        for (const ComponentDecl& comp : InheritedComponentsOf(memberClass)) offer("Components", "Get_External_Component:" + comp.name);
    }

    if (openFunctionIndex >= 0) {
        const NodeTemplate* tmpl = NodeRegistry::Get().GetTemplate("Return");
        if (tmpl) {
            std::string typeLower = NodeMenuDisplayLabel(tmpl->type);
            for (char& c : typeLower) c = (char)tolower(c);
            if (searchLower.empty() || typeLower.find(searchLower) != std::string::npos) {
                entries.push_back({"Functions", tmpl->type});
            }
        }
    }

    std::vector<ComponentDecl> inputSources = InheritedComponentsOf(graph.parentClass);
    inputSources.insert(inputSources.end(), graph.GetComponents().begin(), graph.GetComponents().end());
    for (const ComponentDecl& comp : inputSources) {
        if (comp.componentType != "InputComponent") continue;
        auto mappingIt = comp.arrayFields.find("InputMapping");
        if (mappingIt == comp.arrayFields.end()) continue;
        for (const std::string& mappingName : mappingIt->second) {
            if (mappingName.empty()) continue;

            std::string typeLower = NodeMenuDisplayLabel("Input_Mapping:" + mappingName);
            for (char& c : typeLower) c = (char)tolower(c);
            if (!searchLower.empty() && typeLower.find(searchLower) == std::string::npos) continue;

            std::string nodeId = "Input_Mapping:" + mappingName;
            bool alreadyListed = false;
            for (const auto& e : entries) if (e.second == nodeId) { alreadyListed = true; break; }
            if (alreadyListed) continue;

            entries.push_back({"Input", nodeId});
        }
    }

    if (listWidgetElements && filterCompatibleWithPin == -1) {
        for (const auto& element : listWidgetElements()) {
            if (!ObjectEvents::GetWidgetElementEvents(element.second)) continue;

            std::string nodeId = kBoundElementEventPrefix + ObjectEvents::WidgetElementEventNodeType(element.second) + ":" + element.first;
            std::string typeLower = NodeMenuDisplayLabel(nodeId);
            for (char& c : typeLower) c = (char)tolower(c);
            if (!searchLower.empty() && typeLower.find(searchLower) == std::string::npos) continue;

            bool alreadyListed = false;
            for (const auto& e : entries) if (e.second == nodeId) { alreadyListed = true; break; }
            if (!alreadyListed) entries.push_back({"Widget Events", nodeId});
        }
    }

    if (!sourceKind.empty() && sourceKind.find('.') != std::string::npos && !ActorClassCache::IsClassPath(sourceKind)) {
        if (const Stargraph* externalGraph = StargraphAssetCache::Get().GetOrLoad(sourceKind)) {
            for (const Node& evNode : externalGraph->GetNodes()) {
                if (evNode.type != "Custom_Event") continue;
                std::string eventName = evNode.title;
                if (eventName.empty()) continue;

                std::string nodeId = "Call_Custom_Event:" + eventName;
                std::string typeLower = NodeMenuDisplayLabel(nodeId);
                for (char& c : typeLower) c = (char)tolower(c);
                if (!searchLower.empty() && typeLower.find(searchLower) == std::string::npos) continue;

                bool alreadyListed = false;
                for (const auto& e : entries) if (e.second == nodeId) { alreadyListed = true; break; }
                if (!alreadyListed) entries.push_back({"Events", nodeId});
            }

            for (const Variable& var : externalGraph->GetVariables()) {
                if (var.name.empty()) continue;

                std::string getId = "Get_External_Var:" + var.name;
                std::string getLower = NodeMenuDisplayLabel(getId);
                for (char& c : getLower) c = (char)tolower(c);
                if (searchLower.empty() || getLower.find(searchLower) != std::string::npos)
                    entries.push_back({"Variables", getId});

                std::string setId = "Set_External_Var:" + var.name;
                std::string setLower = NodeMenuDisplayLabel(setId);
                for (char& c : setLower) c = (char)tolower(c);
                if (searchLower.empty() || setLower.find(searchLower) != std::string::npos)
                    entries.push_back({"Variables", setId});
            }

            for (const ComponentDecl& comp : externalGraph->GetComponents()) {
                if (comp.name.empty()) continue;

                std::string compId = "Get_External_Component:" + comp.name;
                std::string compLower = NodeMenuDisplayLabel(compId);
                for (char& c : compLower) c = (char)tolower(c);
                if (searchLower.empty() || compLower.find(searchLower) != std::string::npos)
                    entries.push_back({"Components", compId});
            }
        }
    }

    if (!sourceKind.empty() && sourceKind.find('.') == std::string::npos) {
        for (const BasicActorDef& def : GetBasicActorDefs()) {
            if (def.kindName != sourceKind) continue;

            for (const ComponentDecl& comp : def.components) {
                std::string compId = "Get_External_Component:" + comp.name;
                std::string compLower = NodeMenuDisplayLabel(compId);
                for (char& c : compLower) c = (char)tolower(c);
                if (searchLower.empty() || compLower.find(searchLower) != std::string::npos)
                    entries.push_back({"Components", compId});
            }
        }
    }

    std::sort(entries.begin(), entries.end());

    if (entries.empty() && searchLower.empty()) { CloseNodeMenu(); return; }

    float menuW   = 200;
    float itemH   = 22;
    float searchH = 26;
    float categoryHeaderH = 18;
    float maxVisibleH = 300.0f;

    int categoryCount = 0;
    {
        std::string prev;
        for (const auto& entry : entries) {
            if (entry.first != prev) { categoryCount++; prev = entry.first; }
        }
    }

    float totalItemsH = (float)entries.size() * itemH + (float)categoryCount * categoryHeaderH + 10;
    float listH   = (totalItemsH < maxVisibleH) ? totalItemsH : maxVisibleH;
    float menuH   = searchH + listH;

    Rectangle popup = {nodeMenuPos.x, nodeMenuPos.y, menuW, menuH};
    if (popup.x + popup.width  > graphArea.x + graphArea.width)  popup.x = graphArea.x + graphArea.width  - popup.width;
    if (popup.y + popup.height > graphArea.y + graphArea.height) popup.y = graphArea.y + graphArea.height - popup.height;

    Vector2 mp = GetMousePosition();

    if (nodeMenuJustOpened) {
        nodeMenuJustOpened = false;
    } else {
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT) && !CheckCollisionPointRec(mp, popup)) {
            CloseNodeMenu(); return;
        }
        if (IsMouseButtonReleased(MOUSE_BUTTON_RIGHT)) {
            CloseNodeMenu(); return;
        }
    }

    DrawRectangleRec(popup, UITheme::Get().panelBg);
    DrawRectangleLinesEx(popup, 1, UITheme::Get().panelBorder);

    Rectangle searchRect = {popup.x + 4, popup.y + 4, popup.width - 8, searchH - 6};
    if (!nodeMenuChrome) {
        nodeMenuChrome = new Widget();
        auto* root = new WidgetElement();
        nodeMenuChrome->SetRoot(root);
        nodeMenuSearchField = new TextElement();
        nodeMenuSearchField->editable = true;
        nodeMenuSearchField->allowNewlines = false;
        nodeMenuSearchField->color = UITheme::Get().textPrimary;
        nodeMenuSearchField->fontSize = 12.0f;
        nodeMenuSearchField->backgroundColor = UITheme::Get().fieldBg;
        nodeMenuSearchField->borderColor = UITheme::Get().fieldBorder;
        nodeMenuSearchField->editingBorderColor = UITheme::Get().accent;
        nodeMenuSearchField->onTextChanged = [this](const std::string& text) {
            nodeMenuSearch = text;
            nodeMenuHighlighted = 0;
        };
        root->AddChild(nodeMenuSearchField);
    }
    if (nodeMenuWasJustOpened) {
        nodeMenuSearchField->text.clear();
        nodeMenuHighlighted = 0;
    }
    nodeMenuSearchField->size = { searchRect.width, searchRect.height };
    nodeMenuSearchField->offset = { searchRect.x, searchRect.y };
    float nodeMenuDt = GetFrameTime();
    nodeMenuChrome->Tick(nodeMenuDt, { 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() }, 1.0f);
    if (!nodeMenuSearchField->isEditing) nodeMenuSearchField->StartEditing();
    WidgetInput::ProcessInput(nodeMenuChrome, WidgetInput::kEditorDevice, nodeMenuDt, GetMousePosition(), 1.0f);
    nodeMenuChrome->Draw({ 0, 0, (float)GetScreenWidth(), (float)GetScreenHeight() }, 1.0f);

    if (IsKeyPressed(KEY_DOWN) && nodeMenuHighlighted + 1 < (int)entries.size()) nodeMenuHighlighted++;
    if (IsKeyPressed(KEY_UP) && nodeMenuHighlighted > 0) nodeMenuHighlighted--;
    if (nodeMenuHighlighted >= (int)entries.size()) nodeMenuHighlighted = (int)entries.size() - 1;
    if ((IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_KP_ENTER)) && nodeMenuHighlighted >= 0 && nodeMenuHighlighted < (int)entries.size()) {
        SpawnNodeFromMenu(entries[nodeMenuHighlighted].second, sourceKind);
    }

    Rectangle listArea = {popup.x, popup.y + searchH, popup.width, listH};
    if (CheckCollisionPointRec(mp, listArea)) {
        float wheel = GetMouseWheelMove();
        nodeMenuScrollOffset -= wheel * itemH * 2;
    }
    float maxScroll = totalItemsH - listH;
    if (maxScroll < 0) maxScroll = 0;
    if (nodeMenuScrollOffset < 0) nodeMenuScrollOffset = 0;
    if (nodeMenuScrollOffset > maxScroll) nodeMenuScrollOffset = maxScroll;

    BeginScissorMode((int)listArea.x, (int)listArea.y, (int)listArea.width, (int)listArea.height);

    std::string lastCategory;
    float y = popup.y + searchH + 4 - nodeMenuScrollOffset;
    const UIPalette& theme = UITheme::Get();
    for (const auto& entry : entries) {
        if (entry.first != lastCategory) {
            if (!lastCategory.empty()) {
                DrawLineV({popup.x + 6, y}, {popup.x + popup.width - 6, y}, theme.panelBorder);
            }
            lastCategory = entry.first;
            DrawText(entry.first.c_str(), (int)popup.x + 8, (int)y + 4, 11, theme.accent);
            y += categoryHeaderH;
        }

        Rectangle btn = {popup.x + 4, y, popup.width - 8, itemH - 2};
        int entryIndex = (int)(&entry - &entries[0]);
        bool isHighlighted = (entryIndex == nodeMenuHighlighted);
        bool isHovered = CheckCollisionPointRec(mp, btn) && CheckCollisionPointRec(mp, listArea);
        if (isHovered || isHighlighted) {
            DrawRectangleRec(btn, theme.surfaceHover);
            if (isHovered) nodeMenuHighlighted = entryIndex;
            if (isHovered && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
                SpawnNodeFromMenu(entry.second, sourceKind);
            }
        }
        std::string entryDisplay = NodeMenuDisplayLabel(entry.second);
        DrawText(entryDisplay.c_str(), (int)btn.x + 8, (int)btn.y + 4, 12, theme.textPrimary);
        y += itemH;
    }

    EndScissorMode();

    if (totalItemsH > listH) {
        float scrollRatio = (maxScroll > 0) ? nodeMenuScrollOffset / maxScroll : 0;
        float barH = (listH / totalItemsH) * listH;
        float barY = listArea.y + scrollRatio * (listH - barH);
        DrawRectangleRec({popup.x + popup.width - 4, barY, 3, barH}, {100, 100, 120, 200});
    }
}
