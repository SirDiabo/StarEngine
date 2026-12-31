#include "StarscriptInterface.h"
#include "Runtime/ActorClassCache.h"
#include "StarscriptBehavior.h"
#include "StarscriptWidgetBehavior.h"
#include "StarscriptCompiler.h"
#include "StarscriptRuntime.h"
#include "Core/SectionFileIO.h"
#include "Core/SafeParse.h"
#include <sstream>
#ifndef STARENGINE_GAME_BUILD
#include "Editor/StarscriptEditorTab.h"
#include "Editor/StarscriptEditorSession.h"
#include "Editor/StarscriptPanels.h"
#include "Editor/DockArea.h"
#include "Core/EditorAssetHandlerRegistry.h"
#endif

namespace Starscript {

const char* const kInterfaceName = "Starscript";

const char* const kDefaultSource =
    "# New Starscript actor\n"
    "\n"
    "event BeginPlay():\n"
    "    pass\n"
    "\n"
    "event Tick():\n"
    "    pass\n";

const char* const kDefaultWidgetSource =
    "# New Starscript widget\n"
    "#\n"
    "# Name elements in the Hierarchy, then react to them:\n"
    "#   event StartButton.Clicked():\n"
    "#       StatusText.text = \"Started\"\n"
    "\n"
    "event Construct():\n"
    "    pass\n";

namespace {

SigType ToSigType(const SType& type) {
    SigType out;
    Kind kind = type.kind;
    if (kind == Kind::Array) {
        out.isArray = true;
        kind = type.elem;
    }
    switch (kind) {
        case Kind::Void: out.kind = SigKind::Void; break;
        case Kind::Bool: out.kind = SigKind::Bool; break;
        case Kind::Int: out.kind = SigKind::Int; break;
        case Kind::Float: out.kind = SigKind::Float; break;
        case Kind::String: out.kind = SigKind::String; break;
        case Kind::Vec3: out.kind = SigKind::Vec3; break;
        case Kind::Rotator: out.kind = SigKind::Rotator; break;
        case Kind::Actor: out.kind = SigKind::Object; out.objectKind = type.objectKind.empty() ? "Actor" : type.objectKind; break;
        case Kind::Component: out.kind = SigKind::Object; out.objectKind = type.objectKind.empty() ? "Component" : type.objectKind; break;
        case Kind::Element: out.kind = SigKind::Object; out.objectKind = type.objectKind.empty() ? "Element" : type.objectKind; break;
        case Kind::Hit: out.kind = SigKind::Object; out.objectKind = "Hit"; break;
        default: out.kind = SigKind::Object; break;
    }
    return out;
}

std::vector<SigParam> ToSigParams(const std::vector<ParamDef>& params) {
    std::vector<SigParam> out;
    for (const ParamDef& param : params) out.push_back({ param.name, ToSigType(param.type) });
    return out;
}

static std::shared_ptr<Program> CompileContent(const StarscriptContent& content, const std::vector<ComponentDecl>& own,
                                               bool declarationsOnly = false) {
    const std::string selfKind = ActorClassCache::Get().EngineBaseOf(content.scriptParent);
    if (content.inheritedKey.empty()) return Compile(content.source, own, nullptr, declarationsOnly, selfKind);
    std::vector<ComponentDecl> components = content.inheritedComponents;
    components.insert(components.end(), own.begin(), own.end());
    return Compile(content.source, components, &content.inheritedSignature, declarationsOnly, selfKind);
}

ClassSignature DescribeProgram(const Program& program) {
    ClassSignature signature;
    for (const auto& def : program.vars) {
        SigVariable variable;
        variable.name = def->name;
        variable.type = ToSigType(def->type);
        variable.replication = def->replication;
        variable.exposeOnSpawn = def->exposeOnSpawn;
        signature.variables.push_back(std::move(variable));
    }
    for (const auto& def : program.funcs) {
        SigFunction function;
        function.name = def->name;
        function.params = ToSigParams(def->params);
        if (def->ret.kind != Kind::Void) function.returns.push_back({ "Result", ToSigType(def->ret) });
        signature.functions.push_back(std::move(function));
    }
    for (const auto& def : program.events) {
        if (def->kind != EventKind::Custom) continue;
        SigEvent event;
        event.name = def->name;
        event.params = ToSigParams(def->params);
        event.replication = def->replication;
        event.unreliable = def->unreliable;
        event.anyone = def->anyone;
        signature.events.push_back(std::move(event));
    }
    return signature;
}

}

namespace {

void SaveSource(std::ostream& out, const IBehaviorContent& base, const std::string& prefix) {
    const StarscriptContent& content = static_cast<const StarscriptContent&>(base);
    std::vector<std::string> lines;
    std::stringstream ss(content.source);
    std::string line;
    while (std::getline(ss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    out << "[" << prefix << "Script]\n";
    out << "LineCount=" << lines.size() << "\n";
    for (size_t n = 0; n < lines.size(); n++) out << "L" << n << "=" << lines[n] << "\n";
    out << "\n";
}

IBehaviorContent* LoadSource(const std::vector<SectionFileIO::ParsedSection>& sections, const std::string& prefix) {
    auto* content = new StarscriptContent();
    for (const SectionFileIO::ParsedSection& section : sections) {
        if (section.name != prefix + "Script") continue;
        int count = 0;
        if (const std::string* v = SectionFileIO::FindEntry(section, "LineCount")) count = SafeParse::ToInt(*v);
        for (int n = 0; n < count; n++) {
            const std::string* v = SectionFileIO::FindEntry(section, "L" + std::to_string(n));
            content->source += (v ? *v : std::string()) + "\n";
        }
        break;
    }
    return content;
}

}

}

void RegisterStarscriptInterface() {
    using namespace Starscript;

    ProgrammingInterfaceInfo info;
    info.name = kInterfaceName;
    info.displayLabel = "Script";
    info.moduleName = "Starscript";

    info.createActorContent = []() -> IBehaviorContent* {
        auto* content = new StarscriptContent();
        content->source = kDefaultSource;
        return content;
    };

    info.createChildActorContent = []() -> IBehaviorContent* {
        auto* content = new StarscriptContent();
        content->source = "# New Starscript child actor\n"
                          "\n"
                          "event BeginPlay():\n"
                          "    parent.BeginPlay()\n"
                          "\n"
                          "event Tick():\n"
                          "    parent.Tick()\n";
        return content;
    };

    info.saveActorContent = SaveSource;
    info.loadActorContent = LoadSource;

    info.createActorBehavior = [](IBehaviorContent& base, const std::vector<ComponentDecl>& components) -> ActorBehavior* {
        StarscriptContent& content = static_cast<StarscriptContent&>(base);
        if (!content.compiled) content.compiled = CompileContent(content, components);
        return new StarscriptBehavior(content.compiled);
    };

    info.describeClass = [](IBehaviorContent& base, const std::vector<ComponentDecl>& components) {
        const std::shared_ptr<Program> declared = CompileContent(static_cast<StarscriptContent&>(base), components, true);
        if (!declared || !declared->valid) return ClassSignature();
        return DescribeProgram(*declared);
    };

    info.listExposedVariables = [](IBehaviorContent& base, const std::vector<ComponentDecl>& components) {
        std::vector<ExposedVariable> out;
        StarscriptContent& content = static_cast<StarscriptContent&>(base);
        if (!content.compiled) content.compiled = CompileContent(content, components);
        if (!content.compiled || !content.compiled->valid) return out;

        Instance defaults(content.compiled);
        for (size_t n = 0; n < content.compiled->vars.size() && n < defaults.GlobalCount(); n++) {
            const VarDef& def = *content.compiled->vars[n];
            if (!def.exposeOnSpawn) continue;

            const bool isArray = def.type.kind == Kind::Array;
            const Kind valueKind = isArray ? def.type.elem : def.type.kind;
            ExposedVariable exposed;
            switch (valueKind) {
                case Kind::Bool: exposed.type = ExposedType::Bool; break;
                case Kind::Int: exposed.type = ExposedType::Int; break;
                case Kind::Float: exposed.type = ExposedType::Float; break;
                case Kind::String: exposed.type = ExposedType::String; break;
                case Kind::Vec3: exposed.type = ExposedType::Vec3; break;
                case Kind::Rotator: exposed.type = ExposedType::Rotator; break;
                default: continue;
            }
            exposed.name = def.name;
            exposed.isArray = isArray;
            const Value& value = defaults.GlobalAt((int)n);
            if (isArray) {
                if (value.arr) for (const Value& element : *value.arr) exposed.arrayDefaults.push_back(Serialize(element));
            } else {
                exposed.defaultValue = Serialize(value);
            }
            out.push_back(std::move(exposed));
        }
        return out;
    };

    info.createDefaultContent = []() -> IBehaviorContent* {
        auto* content = new StarscriptContent();
        content->source = kDefaultWidgetSource;
        return content;
    };
    info.saveContent = SaveSource;
    info.loadContent = LoadSource;

    info.createWidgetBehavior = [](IBehaviorContent& base) -> WidgetBehavior* {
        StarscriptContent& content = static_cast<StarscriptContent&>(base);
        if (!content.widgetCache) content.widgetCache = std::make_shared<WidgetCompileCache>();
        return new StarscriptWidgetBehavior(content.source, content.widgetCache);
    };

#ifndef STARENGINE_GAME_BUILD
    info.createActorEditorTab = [](const std::string& fullPath, const EditorServices& services) -> EditorTab* {
        auto* tab = new StarscriptEditorTab(fullPath);
        tab->SetSharedLogPanel(services.sharedLogPanel);
        tab->SetViewportPanel(services.sharedViewportPanel);
        return tab;
    };

    info.buildWidgetEditorPanels = [](const ProgrammingInterfaceContext& ctx) -> ProgrammingInterfacePanelSet {
        auto* content = static_cast<StarscriptContent*>(ctx.content);

        auto* session = new StarscriptEditorSession();
        session->OpenEmbeddedWidget(content, ctx);

        auto* outlinePanel = new StarscriptOutlinePanel();
        auto* scriptPanel = new StarscriptScriptPanel();
        outlinePanel->Initialize();
        scriptPanel->Initialize();
        outlinePanel->SetSession(session);
        scriptPanel->SetSession(session);

        ProgrammingInterfacePanelSet result;
        result.panels = { outlinePanel, scriptPanel };
        result.listPanelName = "Outline";
        result.mainPanelName = "Script";

        auto outlineLeaf = std::make_unique<DockNode>();
        outlineLeaf->panelNames = { "Outline" };
        auto scriptLeaf = std::make_unique<DockNode>();
        scriptLeaf->panelNames = { "Script" };

        auto root = std::make_unique<DockNode>();
        root->type = DockNode::Type::SplitH;
        root->splitRatio = 0.2f;
        root->first = std::move(outlineLeaf);
        root->second = std::move(scriptLeaf);
        result.layout = std::move(root);

        result.syncBeforeSave = [session]() { session->SyncToContent(); };
        result.teardown = [session]() { delete session; };
        result.onElementDragStarted = [session](const std::string& elementName, const std::string& elementClass) {
            session->BeginElementDrag(elementName, elementClass);
        };
        return result;
    };
#endif

    ProgrammingInterfaceRegistry::Get().RegisterInterface(info);
}

namespace Starscript {
std::string OverrideSource(const ClassSignature& parent, const std::string& name, bool isEvent) {
    auto typeName = [](const SigType& type) {
        std::string base;
        switch (type.kind) {
            case SigKind::Bool: base = "bool"; break;
            case SigKind::Int: base = "int"; break;
            case SigKind::String: base = "string"; break;
            case SigKind::Vec3: base = "Vec3"; break;
            case SigKind::Rotator: base = "Rotator"; break;
            case SigKind::Object: {
                base = type.objectKind.empty() ? std::string("Actor") : type.objectKind;
                const size_t slash = base.find_last_of('/');
                const size_t dot = base.rfind(".staractor");
                if (dot != std::string::npos) base = base.substr(slash == std::string::npos ? 0 : slash + 1, dot - (slash == std::string::npos ? 0 : slash + 1));
                break;
            }
            default: base = "float"; break;
        }
        return type.isArray ? "Array[" + base + "]" : base;
    };

    const SigFunction* function = isEvent ? nullptr : parent.FindFunction(name);
    const SigEvent* event = isEvent ? parent.FindEvent(name) : nullptr;
    if (!function && !event) return std::string();
    const std::vector<SigParam>& params = function ? function->params : event->params;

    std::string declared;
    std::string passed;
    for (const SigParam& param : params) {
        if (!declared.empty()) { declared += ", "; passed += ", "; }
        declared += param.name + ": " + typeName(param.type);
        passed += param.name;
    }

    std::string out;
    if (event && event->replication == ReplicationMode::RunOnServer) out += "@server\n";
    if (event && event->replication == ReplicationMode::RunOnAll) out += "@all\n";
    if (event && event->replication == ReplicationMode::RunOnOwner) out += "@owner\n";
    if (event && event->unreliable) out += "@unreliable\n";
    out += (event ? "event " : "func ") + name + "(" + declared + ")";
    const bool returns = function && !function->returns.empty();
    if (returns) out += " -> " + typeName(function->returns[0].type);
    out += ":\n";
    return out + (returns ? "    return parent." : "    parent.") + name + "(" + passed + ")\n";
}
}
