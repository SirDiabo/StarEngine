#include "Modules/Stargraph/Nodes_Inheritance.h"
#include "Runtime/ActorClassCache.h"
#include "StargraphEditorPanel.h"
#include "Modules/Stargraph/NodeRegistry.h"
#include "Core/InputKeyNames.h"
#include "Core/InputMappingRegistry.h"
#include "Core/NamedListRegistry.h"
#include "Core/SaveFileRegistry.h"
#include "Editor/UITheme.h"
#include "Core/Widgets/Widget.h"
#include "Core/Widgets/WidgetInput.h"
#include "Core/Widgets/TreeListElement.h"
#include "Core/Widgets/VerticalBoxElement.h"
#include "Core/Widgets/TextElement.h"
#include "Core/Widgets/ButtonElement.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>


static std::vector<std::string> GetParameterlessCustomEventNames(Stargraph& graph) {
    std::vector<std::string> names;
    for (Node* node : graph.GetNodesOfType("Custom_Event")) {
        if (node->outputs.size() == 1) names.push_back(node->title);
    }
    return names;
}

static std::vector<std::string> GetProjectInputMappingNames() {
    return NamedListRegistry::Get().GetList(InputMappingRegistry::Category());
}

void StargraphEditorPanel::BuildLeftPanelChrome() {
    leftChrome = new Widget();
    leftRoot = new VerticalBoxElement();
    leftRoot->scrollEnabled = true;
    leftRoot->childSpacing = 4.0f;
    leftChrome->SetRoot(leftRoot);

    const UIPalette& buildTheme = UITheme::Get();

    auto makeHeader = [&buildTheme](const char* label) {
        auto* text = new TextElement();
        text->text = label;
        text->color = buildTheme.sectionHeader;
        text->fontSize = 12.0f;
        text->anchor = { 0.0f, 0.5f };
        text->pivot = { 0.0f, 0.5f };
        text->offset = { 8.0f, 0.0f };
        text->size = { 0.0f, 18.0f };
        return text;
    };

    auto makeButton = [&buildTheme](const char* label, std::function<void()> onClick) {
        auto* btn = new ButtonElement();
        btn->size = { 0.0f, 18.0f };
        btn->defaultColor = buildTheme.buttonBg;
        btn->hoveredColor = buildTheme.buttonHover;
        btn->pressedColor = buildTheme.buttonPressed;
        btn->selectedColor = buildTheme.surfaceSelected;
        btn->onActivated = onClick;
        auto* text = new TextElement();
        text->text = label;
        text->color = buildTheme.buttonText;
        text->fontSize = 11.0f;
        text->anchor = { 0.5f, 0.5f };
        text->pivot = { 0.5f, 0.5f };
        btn->AddChild(text);
        return btn;
    };

    auto makeList = [](const char* dragKind, bool allowExternal) {
        auto* list = new TreeListElement();
        list->dragKind = dragKind;
        list->allowReorder = true;
        list->allowReparent = false;
        list->allowExternalDrag = allowExternal;
        list->allowRename = true;
        list->rowHeight = 18.0f;
        list->scrollEnabled = false;
        return list;
    };

    leftRoot->AddChild(makeHeader("Graphs"));

    graphNameText = new TextElement();
    graphNameText->fontSize = 12.0f;
    graphNameText->anchor = { 0.0f, 0.5f };
    graphNameText->pivot = { 0.0f, 0.5f };
    graphNameText->offset = { 16.0f, 0.0f };
    graphNameText->size = { 0.0f, 18.0f };
    leftRoot->AddChild(graphNameText);

    leftRoot->AddChild(makeHeader("Functions"));

    funcList = makeList("StargraphFunction", true);
    funcList->onEntrySelected = [this](const std::string& id) {
        int index = atoi(id.c_str());
        selectedFunctionIndex = index;
        lastValidFunctionIndex = index;
        ClearOtherLeftSelections(0);

        float now = (float)GetTime();
        if (lastFunctionClickIndex == index && (now - lastFunctionClickTime) < 0.3f) {
            OpenFunctionGraph(index);
        }
        lastFunctionClickTime = now;
        lastFunctionClickIndex = index;
    };
    funcList->onRenameRequested = [this](const std::string& id, const std::string& newName) {
        int index = atoi(id.c_str());
        if (index >= 0 && index < (int)graph.GetFunctions().size()) {
            graph.RenameFunction(index, newName);
            isDirty = true;
        }
    };
    funcList->onDeleteRequested = [this](const std::string& id) {
        RemoveFunctionAt(atoi(id.c_str()));
    };
    funcList->onEntryRightClicked = [this](const std::string& id) {
        leftContextKind = 0;
        leftContextIndex = atoi(id.c_str());
        leftContextMenu.Open(GetMousePosition(), 110.0f, { { "Rename" }, { "Delete" } });
    };
    funcList->onReorderOrReparent = [this](const std::string& draggedId, const std::string& targetId, TreeDropPosition pos) {
        MoveInList(graph.GetFunctions(), atoi(draggedId.c_str()), atoi(targetId.c_str()), pos);
        isDirty = true;
    };
    leftRoot->AddChild(funcList);

    inheritedFuncList = makeList("StargraphInherited", true);
    inheritedFuncList->allowReorder = false;
    inheritedFuncList->allowRename = false;
    inheritedFuncList->onEntryRightClicked = [this](const std::string& id) {
        overrideTarget = id;
        leftContextKind = 3;
        leftContextMenu.Open(GetMousePosition(), 110.0f, { { "Override" } });
    };
    leftRoot->AddChild(inheritedFuncList);

    leftRoot->AddChild(makeButton("+ Function", [this]() {
        graph.AddFunction("NewFunction");
        int index = (int)graph.GetFunctions().size() - 1;
        selectedFunctionIndex = index;
        lastValidFunctionIndex = index;
        ClearOtherLeftSelections(0);
        isDirty = true;
        pendingRenameList = 0;
        pendingRenameIndex = index;
    }));

    leftRoot->AddChild(makeHeader("Variables"));

    varList = makeList("StargraphVariable", true);
    varList->onEntrySelected = [this](const std::string& id) {
        int index = atoi(id.c_str());
        selectedVariableIndex = index;
        lastValidVariableIndex = index;
        ClearOtherLeftSelections(1);
    };
    varList->onRenameRequested = [this](const std::string& id, const std::string& newName) {
        int index = atoi(id.c_str());
        std::vector<Variable>& vars = graph.GetVariables();
        if (index >= 0 && index < (int)vars.size()) {
            vars[index].name = newName;
            isDirty = true;
        }
    };
    varList->onDeleteRequested = [this](const std::string& id) {
        int index = atoi(id.c_str());
        std::vector<Variable>& vars = graph.GetVariables();
        if (index >= 0 && index < (int)vars.size()) {
            vars.erase(vars.begin() + index);
            selectedVariableIndex = -1;
            if (lastValidVariableIndex == index) lastValidVariableIndex = -1;
            isDirty = true;
        }
    };
    varList->onEntryRightClicked = [this](const std::string& id) {
        leftContextKind = 1;
        leftContextIndex = atoi(id.c_str());
        leftContextMenu.Open(GetMousePosition(), 110.0f, { { "Rename" }, { "Delete" } });
    };
    varList->onReorderOrReparent = [this](const std::string& draggedId, const std::string& targetId, TreeDropPosition pos) {
        MoveInList(graph.GetVariables(), atoi(draggedId.c_str()), atoi(targetId.c_str()), pos);
        isDirty = true;
    };
    leftRoot->AddChild(varList);

    inheritedVarList = makeList("StargraphInherited", true);
    inheritedVarList->allowReorder = false;
    inheritedVarList->allowRename = false;
    inheritedVarList->onEntrySelected = [this](const std::string& id) {
        actorEditor.SelectInheritedVariable(id.substr(id.find(':') + 1));
    };
    leftRoot->AddChild(inheritedVarList);

    leftRoot->AddChild(makeButton("+ Variable", [this]() {
        Variable v;
        v.name = "NewVar";
        v.type = PinType::Boolean;
        graph.AddVariable(v);
        int index = (int)graph.GetVariables().size() - 1;
        selectedVariableIndex = index;
        lastValidVariableIndex = index;
        ClearOtherLeftSelections(1);
        isDirty = true;
        pendingRenameList = 1;
        pendingRenameIndex = index;
    }));

    localVarSection = new VerticalBoxElement();
    localVarSection->childSpacing = 4.0f;
    localVarSection->backgroundColor = { 0, 0, 0, 0 };

    localVarHeader = makeHeader("Local Variables");
    localVarSection->AddChild(localVarHeader);

    localVarList = makeList("StargraphLocalVariable", true);
    localVarList->onEntrySelected = [this](const std::string& id) {
        int index = atoi(id.c_str());
        selectedLocalVariableIndex = index;
        lastValidLocalVariableIndex = index;
        ClearOtherLeftSelections(2);
    };
    localVarList->onRenameRequested = [this](const std::string& id, const std::string& newName) {
        int index = atoi(id.c_str());
        std::vector<Variable>& localVars = ActiveGraph().GetVariables();
        if (index >= 0 && index < (int)localVars.size()) {
            localVars[index].name = newName;
            isDirty = true;
        }
    };
    localVarList->onDeleteRequested = [this](const std::string& id) {
        int index = atoi(id.c_str());
        std::vector<Variable>& localVars = ActiveGraph().GetVariables();
        if (index >= 0 && index < (int)localVars.size()) {
            localVars.erase(localVars.begin() + index);
            selectedLocalVariableIndex = -1;
            if (lastValidLocalVariableIndex == index) lastValidLocalVariableIndex = -1;
            isDirty = true;
        }
    };
    localVarList->onEntryRightClicked = [this](const std::string& id) {
        leftContextKind = 2;
        leftContextIndex = atoi(id.c_str());
        leftContextMenu.Open(GetMousePosition(), 110.0f, { { "Rename" }, { "Delete" } });
    };
    localVarList->onReorderOrReparent = [this](const std::string& draggedId, const std::string& targetId, TreeDropPosition pos) {
        MoveInList(ActiveGraph().GetVariables(), atoi(draggedId.c_str()), atoi(targetId.c_str()), pos);
        isDirty = true;
    };
    localVarSection->AddChild(localVarList);

    localVarSection->AddChild(makeButton("+ Local Variable", [this]() {
        Variable v;
        v.name = "NewLocalVar";
        v.type = PinType::Boolean;
        ActiveGraph().AddVariable(v);
        int index = (int)ActiveGraph().GetVariables().size() - 1;
        selectedLocalVariableIndex = index;
        lastValidLocalVariableIndex = index;
        ClearOtherLeftSelections(2);
        isDirty = true;
        pendingRenameList = 2;
        pendingRenameIndex = index;
    }));

    leftRoot->AddChild(localVarSection);
}

void StargraphEditorPanel::ClearOtherLeftSelections(int keepKind) {
    if (keepKind != 0) { selectedFunctionIndex = -1; lastValidFunctionIndex = -1; }
    if (keepKind != 1) { selectedVariableIndex = -1; lastValidVariableIndex = -1; }
    if (keepKind != 2) { selectedLocalVariableIndex = -1; lastValidLocalVariableIndex = -1; }
    if (keepKind != 3) actorEditor.ClearSelection();
    selectedNodeId = -1;
    selectedNodeIds.clear();
}

void StargraphEditorPanel::RemoveFunctionAt(int index) {
    if (index < 0 || index >= (int)graph.GetFunctions().size()) return;
    graph.RemoveFunction(index);
    selectedFunctionIndex = -1;
    if (lastValidFunctionIndex == index) lastValidFunctionIndex = -1;
    if (openFunctionIndex == index) CloseFunctionGraph();
    else if (openFunctionIndex > index) openFunctionIndex--;
    isDirty = true;
}

void StargraphEditorPanel::RenderLeftPanel(Rectangle panel) {
    const UIPalette& theme = UITheme::Get();
    DrawRectangleRec(panel, theme.panelBg);
    DrawRectangleLinesEx(panel, 1, theme.panelBorder);
    leftPanelBounds = panel;

    if (leftChrome && leftThemeStamp.Outdated()) {
        delete leftChrome;
        leftChrome = nullptr;
    }
    if (!leftChrome) {
        BuildLeftPanelChrome();
        leftThemeStamp.Mark();
    }

    auto styleList = [&](TreeListElement* list, int count) {
        list->backgroundColor = { 0, 0, 0, 0 };
        list->rowColor = theme.textPrimary;
        list->rowAltColor = { 0, 0, 0, 20 };
        list->rowHoveredColor = theme.surfaceHover;
        list->rowCurrentColor = theme.surfaceSelected;
        list->rowCurrentTextColor = theme.textPrimary;
        list->dropLineColor = theme.accent;
        list->size = { 0.0f, (float)count * 19.0f + 2.0f };
    };

    graphNameText->text = graph.assetName;
    graphNameText->color = theme.textPrimary;

    std::vector<FunctionDef>& funcs = graph.GetFunctions();
    std::vector<TreeListElement::Entry> funcEntries;
    funcEntries.reserve(funcs.size());
    for (size_t i = 0; i < funcs.size(); i++) {
        TreeListElement::Entry entry;
        entry.id = std::to_string(i);
        entry.label = funcs[i].name;
        entry.isCurrent = (selectedFunctionIndex == (int)i);
        funcEntries.push_back(entry);
    }
    styleList(funcList, (int)funcs.size());
    funcList->SetEntries(funcEntries);

    std::vector<Variable>& vars = graph.GetVariables();
    std::vector<TreeListElement::Entry> varEntries;
    varEntries.reserve(vars.size());
    for (size_t i = 0; i < vars.size(); i++) {
        TreeListElement::Entry entry;
        entry.id = std::to_string(i);
        entry.label = vars[i].name + (vars[i].isArray ? " []" : "");
        entry.iconColor = GetPinColor(vars[i].type);
        entry.isCurrent = (selectedVariableIndex == (int)i);
        varEntries.push_back(entry);
    }
    styleList(varList, (int)vars.size());
    varList->SetEntries(varEntries);

    {
        const ClassSignature inherited = ActorClassCache::IsClassPath(graph.parentClass)
            ? ActorClassCache::Get().GetSignature(graph.parentClass) : ClassSignature();
        std::vector<TreeListElement::Entry> callables;
        auto add = [](std::vector<TreeListElement::Entry>& list, const std::string& id, const std::string& label, Color icon) {
            TreeListElement::Entry entry;
            entry.id = id;
            entry.label = label;
            entry.iconColor = icon;
            list.push_back(entry);
        };
        for (const SigFunction& fn : inherited.functions) {
            if (!graph.FindFunction(fn.name)) add(callables, "Call_Function:" + fn.name, fn.name + " (inherited)", { 0, 0, 0, 0 });
        }
        for (const SigEvent& ev : inherited.events) {
            if (!graph.FindCustomEventByName(ev.name)) add(callables, "Call_Custom_Event:" + ev.name, ev.name + " (inherited event)", { 0, 0, 0, 0 });
        }
        std::vector<TreeListElement::Entry> variables;
        for (const SigVariable& v : inherited.variables) {
            const PinType type = v.type.kind == SigKind::Bool ? PinType::Boolean : v.type.kind == SigKind::Int ? PinType::Integer
                : v.type.kind == SigKind::String ? PinType::String : v.type.kind == SigKind::Vec3 ? PinType::Vec3
                : v.type.kind == SigKind::Rotator ? PinType::Rotator : v.type.kind == SigKind::Object ? PinType::Object : PinType::Float;
            add(variables, (v.type.isArray ? "Array:" : "Get_External_Var:") + v.name,
                v.name + (v.type.isArray ? " [] (inherited)" : " (inherited)"), Fade(GetPinColor(type), 0.4f));
        }
        auto showInherited = [&](TreeListElement* list, const std::vector<TreeListElement::Entry>& entries) {
            styleList(list, (int)entries.size());
            list->rowColor = Fade(theme.textSecondary, 0.7f);
            list->visible = !entries.empty();
            if (entries.empty()) list->size = { 0.0f, 0.0f };
            list->SetEntries(entries);
        };
        showInherited(inheritedFuncList, callables);
        showInherited(inheritedVarList, variables);
    }

    bool hasOpenFunction = openFunctionIndex >= 0 && openFunctionIndex < (int)graph.GetFunctions().size();
    localVarSection->visible = hasOpenFunction;
    if (hasOpenFunction) {
        localVarHeader->text = "Local Variables (" + graph.GetFunctions()[openFunctionIndex].name + ")";
        localVarHeader->color = theme.textSecondary;

        std::vector<Variable>& localVars = ActiveGraph().GetVariables();
        std::vector<TreeListElement::Entry> localEntries;
        localEntries.reserve(localVars.size());
        for (size_t i = 0; i < localVars.size(); i++) {
            TreeListElement::Entry entry;
            entry.id = std::to_string(i);
            entry.label = localVars[i].name + (localVars[i].isArray ? " []" : "");
            entry.iconColor = GetPinColor(localVars[i].type);
            entry.isCurrent = (selectedLocalVariableIndex == (int)i);
            localEntries.push_back(entry);
        }
        styleList(localVarList, (int)localVars.size());
        localVarList->SetEntries(localEntries);
        localVarSection->size = { 0.0f, (float)localVars.size() * 19.0f + 50.0f };
    } else {
        localVarSection->size = { 0.0f, 0.0f };
    }

    if (pendingRenameIndex >= 0) {
        std::string id = std::to_string(pendingRenameIndex);
        if (pendingRenameList == 0) funcList->BeginRename(id);
        else if (pendingRenameList == 1) varList->BeginRename(id);
        else if (pendingRenameList == 2) localVarList->BeginRename(id);
        pendingRenameIndex = -1;
        pendingRenameList = -1;
    }

    leftRoot->backgroundColor = { 0, 0, 0, 0 };
    leftRoot->size = { panel.width, panel.height };

    float dt = GetFrameTime();
    Rectangle inner = { panel.x + 4, panel.y + 8, panel.width - 8, panel.height - 12 };
    leftChrome->Tick(dt, inner, 1.0f);
    WidgetInput::ProcessInput(leftChrome, "Editor", dt, GetMousePosition(), 1.0f);
    leftChrome->Draw(inner, 1.0f);
}

void StargraphEditorPanel::RenderKeyPickerPopup() {
    if (!keyPickerOpen) {
        searchableKeyPicker.Close();
        return;
    }

    Pin* targetPin = nullptr;
    Node* ownerNode = nullptr;
    for (Node& node : const_cast<std::deque<Node>&>(ActiveGraph().GetNodes())) {
        for (Pin& pin : node.inputs) {
            if (pin.id == keyPickerPinId) { targetPin = &pin; ownerNode = &node; break; }
        }
        if (targetPin) break;
    }
    if (!targetPin) {
        keyPickerOpen = false;
        keyPickerPinId = 0;
        searchableKeyPicker.Close();
        return;
    }

    std::vector<std::string> allKeys;
    switch (keyPickerKind) {
        case PinPickerKind::FunctionName:  allKeys = GetParameterlessCustomEventNames(graph); break;
        case PinPickerKind::ComponentRef:  break;
        case PinPickerKind::MappingName:   allKeys = GetProjectInputMappingNames(); break;
        case PinPickerKind::NodeMode: {
            const NodeTemplate* modeTemplate = ownerNode ? NodeRegistry::Get().GetTemplate(ownerNode->type) : nullptr;
            if (modeTemplate) allKeys = modeTemplate->modeOptions;
            break;
        }
        default:                           allKeys = GetInputKeyNames(); break;
    }

    std::vector<SearchableListPopup::Entry> entries;
    if (keyPickerKind == PinPickerKind::ComponentRef) {
        for (const ComponentDecl& comp : graph.GetComponents()) {
            if (comp.componentType != "InputComponent") continue;
            SearchableListPopup::Entry e;
            e.category = "";
            e.id = comp.id.empty() ? comp.name : comp.id;
            e.label = comp.name;
            entries.push_back(e);
        }
    }
    for (const std::string& key : allKeys) {
        std::string label = key;
        for (char& c : label) if (c == '_') c = ' ';
        SearchableListPopup::Entry e;
        e.category = "";
        e.id = key;
        e.label = label;
        entries.push_back(e);
    }

    if (keyPickerJustOpened) {
        keyPickerJustOpened = false;
        searchableKeyPicker.Open(keyPickerPos, keyPickerWidth, 220.0f);
    }

    std::string picked = searchableKeyPicker.Render(entries, graphArea);
    if (!picked.empty()) {
        targetPin->defaultValue = picked;
        if (keyPickerKind == PinPickerKind::NodeMode && ownerNode) {
            ActiveGraph().NormalizeNodePins(*ownerNode);
            ActiveGraph().RefreshWildcardPins(ownerNode);
        }
        isDirty = true;
        keyPickerOpen = false;
        keyPickerPinId = 0;
        return;
    }
    if (!searchableKeyPicker.IsOpen()) {
        keyPickerOpen = false;
        keyPickerPinId = 0;
    }
}

void StargraphEditorPanel::RenderNodePopups() {
    if (!nodeContextMenu.IsOpen()) return;

    int choice = -1;
    if (!nodeContextMenu.Render(choice)) return;
    if (choice < 0 || choice >= (int)nodeContextActions.size()) return;
    const std::string action = nodeContextActions[choice];

    std::vector<int> targets = selectedNodeIds;
    if (selectedNodeId != -1 && std::find(targets.begin(), targets.end(), selectedNodeId) == targets.end()) targets.push_back(selectedNodeId);

    if (action == "Copy") {
        CopySelectedNodes();
    } else if (action == "Duplicate") {
        DuplicateSelected();
    } else if (action == "Delete") {
        DeleteSelected();
    } else if (action == "Break Links") {
        for (int id : targets) {
            if (Node* node = ActiveGraph().FindNodeById(id)) BreakNodeLinks(*node);
        }
    } else if (action == "Refresh Pins") {
        if (Node* node = ActiveGraph().FindNodeById(nodeContextNodeId)) {
            if (node->type == "Call_Function") RefreshCallFunctionPins(*node);
            else if (node->type == "Call_Custom_Event") RefreshCallEventPins(*node);
        }
    }
    nodeContextNodeId = -1;
}

void StargraphEditorPanel::RenderLeftPanelPopups() {
    if (!leftContextMenu.IsOpen()) return;

    int choice = -1;
    if (!leftContextMenu.Render(choice)) return;

    if (leftContextKind == 3) {
        const bool isEvent = overrideTarget.rfind("Call_Custom_Event:", 0) == 0;
        const std::string name = overrideTarget.substr(overrideTarget.find(':') + 1);
        if (AddInheritedOverride(graph, name, isEvent)) {
            isDirty = true;
            if (isEvent) OpenFunctionGraph(-1);
            else OpenFunctionGraph((int)graph.GetFunctions().size() - 1);
        }
    } else if (choice == 0) {
        std::string id = std::to_string(leftContextIndex);
        if (leftContextKind == 0) funcList->BeginRename(id);
        else if (leftContextKind == 1) varList->BeginRename(id);
        else if (leftContextKind == 2) localVarList->BeginRename(id);
    } else if (choice == 1) {
        if (leftContextKind == 0) {
            RemoveFunctionAt(leftContextIndex);
        } else if (leftContextKind == 1) {
            std::vector<Variable>& vars = graph.GetVariables();
            if (leftContextIndex >= 0 && leftContextIndex < (int)vars.size()) {
                vars.erase(vars.begin() + leftContextIndex);
                selectedVariableIndex = -1;
                if (lastValidVariableIndex == leftContextIndex) lastValidVariableIndex = -1;
                isDirty = true;
            }
        } else if (leftContextKind == 2) {
            std::vector<Variable>& localVars = ActiveGraph().GetVariables();
            if (leftContextIndex >= 0 && leftContextIndex < (int)localVars.size()) {
                localVars.erase(localVars.begin() + leftContextIndex);
                selectedLocalVariableIndex = -1;
                if (lastValidLocalVariableIndex == leftContextIndex) lastValidLocalVariableIndex = -1;
                isDirty = true;
            }
        }
    }

    leftContextKind = -1;
    leftContextIndex = -1;
}
