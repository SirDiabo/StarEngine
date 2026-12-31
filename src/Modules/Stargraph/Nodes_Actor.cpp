#include "Runtime/Players.h"
#include "Core/Project.h"
#include <filesystem>
#include "Runtime/LevelReferences.h"
#include "Runtime/EngineClasses.h"
#include "Core/RotationMath.h"
#include "Nodes_Actor.h"
#include "NodeRegistry.h"
#include "GraphExecutor.h"
#include "Runtime/Actor.h"
#include "Runtime/World.h"
#include "Runtime/WorldSpawner.h"
#include "Runtime/RuntimeSpawn.h"
#include "Runtime/ActorClassCache.h"
#include "Runtime/ActorAsset.h"
#include "Runtime/QuickActors.h"
#include "ExposedPins.h"
#include <set>
#include "Runtime/Networking/NetworkBackend.h"
#include "Runtime/CollisionTrace.h"
#include "StargraphBehavior.h"
#include "Core/CookedFile.h"
#include "Core/ObjectKindRegistry.h"
#include "raymath.h"
#include <cstdlib>
#include <fstream>
#include "ObjectPinRef.h"
#include "StargraphArray.h"

namespace {

Actor* ResolveTargetActor(Node& node, ExecutionContext& ctx) {
    for (const Pin& p : node.inputs) {
        if (p.name == "Target" && !p.defaultValue.empty()) {
            return ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
        }
    }
    return ctx.actor;
}

void RegisterActorFloatProperty(const std::string& getType, const std::string& setType, const std::string& pinName, const std::string& defaultText, float Actor::* member) {
    NodeTemplate getter;
    getter.type = getType;
    getter.category = "Actor";
    getter.moduleName = "Stargraph";
    getter.createPins = [pinName](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({pinName, PinType::Float, false, true});
    };
    getter.execute = [pinName, member](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ResolveTargetActor(node, ctx);
        if (!target) return;
        char buf[64];
        snprintf(buf, sizeof(buf), "%g", target->*member);
        for (Pin& p : node.outputs) if (p.name == pinName) p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getter);

    NodeTemplate setter;
    setter.type = setType;
    setter.category = "Actor";
    setter.moduleName = "Stargraph";
    setter.createPins = [pinName, defaultText](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({pinName, PinType::Float, true, false, 0, defaultText});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setter.execute = [pinName, member](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ResolveTargetActor(node, ctx);
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == pinName) target->*member = p.defaultValue.AsFloat();
        }
    };
    NodeRegistry::Get().RegisterNode(setter);
}

}

namespace {

const std::set<std::string>& SpawnFixedPins() {
    static const std::set<std::string> pins = { "In", "Class", "Location", "Rotation", "Scale" };
    return pins;
}

void NormalizeSpawnActorPins(Stargraph& graph, Node& node) {
    std::string classPath;
    for (const Pin& p : node.inputs) {
        if (p.name == "Class") classPath = p.defaultValue;
    }
    if (node.normalizeKey == classPath) return;
    node.normalizeKey = classPath;

    std::vector<ExposedVariable> exposed;
    if (!classPath.empty() && !QuickActors::IsKind(classPath)) {
        if (const ActorAssetData* data = ActorClassCache::Get().GetOrLoad(classPath)) exposed = ActorAsset::GetExposedVariables(*data);
    }
    ExposedPins::Sync(graph, node, exposed, SpawnFixedPins());
}

}

namespace {

Actor* PlayerOf(Node& node, ExecutionContext& ctx) {
    for (const Pin& p : node.inputs) {
        if (p.name == "Player" && !p.defaultValue.empty()) return ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Player", ctx);
    }
    return ctx.actor && ctx.actor->GetPlayerInfo() ? ctx.actor : World::Get().GetPlayer(0);
}

void WriteActorPin(Node& node, const char* pinName, Actor* actor) {
    for (Pin& p : node.outputs) {
        if (p.name == pinName) p.defaultValue = actor ? ObjectPinRef::Encode(actor->GetObjectKind(), actor->GetObjectId()) : std::string();
    }
}

void WriteBoolPin(Node& node, const char* pinName, bool value) {
    for (Pin& p : node.outputs) if (p.name == pinName) p.defaultValue = value ? "true" : "false";
}

}

void RegisterActorNodes() {
    NodeTemplate getActorLocation;
    getActorLocation.type = "Get_Actor_Location";
    getActorLocation.category = "Actor";
    getActorLocation.moduleName = "Stargraph";
    getActorLocation.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Location", PinType::Vec3, false, true});
    };
    getActorLocation.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", target->position.x, target->position.y, target->position.z);
        for (Pin& p : node.outputs) if (p.name == "Location") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getActorLocation);

    NodeTemplate setActorLocation;
    setActorLocation.type = "Set_Actor_Location";
    setActorLocation.category = "Actor";
    setActorLocation.moduleName = "Stargraph";
    setActorLocation.createPins = [](Node* node) {
        node->inputs.push_back({"In",       PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Location", PinType::Vec3, true,  false, 0, "0,0,0"});
        node->inputs.push_back({"Sweep",    PinType::Boolean, true, false, 0, "false"});
        node->outputs.push_back({"Out",     PinType::Exec, false, true});
        node->outputs.push_back({"Blocked", PinType::Boolean, false, true});
        node->outputs.push_back({"Hit Normal", PinType::Vec3, false, true});
    };
    setActorLocation.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        Vector3 desired = target->position;
        bool sweep = false;
        for (const Pin& p : node.inputs) {
            if (p.name == "Location") ReadVec3(p, desired.x, desired.y, desired.z);
            else if (p.name == "Sweep") sweep = ReadBool(p);
        }
        bool blocked = false;
        Vector3 hitNormal{ 0, 0, 0 };
        if (sweep) {
            CollisionTrace::HitResult hit;
            blocked = CollisionTrace::MoveActorSwept(target, desired, 0.5f, hit);
            if (blocked) hitNormal = hit.normal;
        } else {
            target->position = desired;
        }
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", hitNormal.x, hitNormal.y, hitNormal.z);
        for (Pin& p : node.outputs) {
            if (p.name == "Blocked") p.defaultValue = blocked ? "true" : "false";
            else if (p.name == "Hit Normal") p.defaultValue = buf;
        }
    };
    NodeRegistry::Get().RegisterNode(setActorLocation);

    NodeTemplate getActorRotation;
    getActorRotation.type = "Get_Actor_Rotation";
    getActorRotation.category = "Actor";
    getActorRotation.moduleName = "Stargraph";
    getActorRotation.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Rotation", PinType::Rotator, false, true});
    };
    getActorRotation.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f",
            target->rotation.x, target->rotation.y, target->rotation.z);
        for (Pin& p : node.outputs) if (p.name == "Rotation") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getActorRotation);

    NodeTemplate setActorRotation;
    setActorRotation.type = "Set_Actor_Rotation";
    setActorRotation.category = "Actor";
    setActorRotation.moduleName = "Stargraph";
    setActorRotation.createPins = [](Node* node) {
        node->inputs.push_back({"In",       PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Rotation", PinType::Rotator, true,  false, 0, "0,0,0"});
        node->outputs.push_back({"Out",     PinType::Exec, false, true});
    };
    setActorRotation.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Rotation") {
                ReadVec3(p, target->rotation.x, target->rotation.y, target->rotation.z);
                break;
            }
        }
    };
    NodeRegistry::Get().RegisterNode(setActorRotation);

    NodeTemplate getActorScale;
    getActorScale.type = "Get_Actor_Scale";
    getActorScale.category = "Actor";
    getActorScale.moduleName = "Stargraph";
    getActorScale.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Scale", PinType::Vec3, false, true});
    };
    getActorScale.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f",
            target->scale.x, target->scale.y, target->scale.z);
        for (Pin& p : node.outputs) if (p.name == "Scale") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getActorScale);

    NodeTemplate setActorScale;
    setActorScale.type = "Set_Actor_Scale";
    setActorScale.category = "Actor";
    setActorScale.moduleName = "Stargraph";
    setActorScale.createPins = [](Node* node) {
        node->inputs.push_back({"In",    PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Scale", PinType::Vec3, true,  false, 0, "1,1,1"});
        node->outputs.push_back({"Out",  PinType::Exec, false, true});
    };
    setActorScale.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Scale") {
                ReadVec3(p, target->scale.x, target->scale.y, target->scale.z);
                break;
            }
        }
    };
    NodeRegistry::Get().RegisterNode(setActorScale);

    NodeTemplate getActorForward;
    getActorForward.type = "Get_Actor_Forward_Vector";
    getActorForward.category = "Actor";
    getActorForward.moduleName = "Stargraph";
    getActorForward.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Forward", PinType::Vec3, false, true});
    };
    getActorForward.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        Matrix m = ComposeRotationDegrees(target->rotation);
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", m.m8, m.m9, m.m10);
        for (Pin& p : node.outputs) if (p.name == "Forward") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getActorForward);

    NodeTemplate getActorRight;
    getActorRight.type = "Get_Actor_Right_Vector";
    getActorRight.category = "Actor";
    getActorRight.moduleName = "Stargraph";
    getActorRight.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Right", PinType::Vec3, false, true});
    };
    getActorRight.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        Matrix m = ComposeRotationDegrees(target->rotation);
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", -m.m0, -m.m1, -m.m2);
        for (Pin& p : node.outputs) if (p.name == "Right") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getActorRight);

    NodeTemplate getActorUp;
    getActorUp.type = "Get_Actor_Up_Vector";
    getActorUp.category = "Actor";
    getActorUp.moduleName = "Stargraph";
    getActorUp.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Up", PinType::Vec3, false, true});
    };
    getActorUp.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        if (!ctx.actor) return;
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        Matrix m = ComposeRotationDegrees(target->rotation);
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", m.m4, m.m5, m.m6);
        for (Pin& p : node.outputs) if (p.name == "Up") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getActorUp);

    NodeTemplate destroyActor;
    destroyActor.type = "Destroy_Actor";
    destroyActor.category = "Actor";
    destroyActor.moduleName = "Stargraph";
    destroyActor.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
    };
    destroyActor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        if (ActorBehavior* behavior = target->GetBehavior()) behavior->OnDestroyed(target);
        World::Get().DestroyActor(target);
    };
    NodeRegistry::Get().RegisterNode(destroyActor);

    NodeTemplate spawnActor;
    spawnActor.normalizePins = NormalizeSpawnActorPins;
    spawnActor.normalizeWhileEditing = true;
    spawnActor.type = "Spawn_Actor";
    spawnActor.category = "Actor";
    spawnActor.moduleName = "Stargraph";
    spawnActor.menuLabel = "Spawn Actor Of Class";
    spawnActor.legacyInputPinAliases = {{"Graph Path", "Class"}};
    spawnActor.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Class", PinType::String, true, false, 0, ""});
        node->inputs.push_back({"Location", PinType::Vec3, true, false, 0, "0,0,0"});
        node->inputs.push_back({"Rotation", PinType::Rotator, true, false, 0, "0,0,0"});
        node->inputs.push_back({"Scale", PinType::Vec3, true, false, 0, "1,1,1"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"Spawned Actor", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    spawnActor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string classPath;
        ActorInstance instance;
        instance.scaleX = instance.scaleY = instance.scaleZ = 1.0f;
        for (const Pin& p : node.inputs) {
            if (p.name == "Class") classPath = p.defaultValue;
            else if (p.name == "Location") ReadVec3(p, instance.posX, instance.posY, instance.posZ);
            else if (p.name == "Rotation") ReadVec3(p, instance.rotX, instance.rotY, instance.rotZ);
            else if (p.name == "Scale") ReadVec3(p, instance.scaleX, instance.scaleY, instance.scaleZ);
        }

        std::vector<SpawnVariable> variables = ExposedPins::Collect(node, SpawnFixedPins());

        std::string spawnError;
        Actor* spawned = RuntimeSpawn::Spawn(classPath, {instance.posX, instance.posY, instance.posZ},
                                             {instance.rotX, instance.rotY, instance.rotZ},
                                             {instance.scaleX, instance.scaleY, instance.scaleZ}, spawnError,
                                             std::string(), std::string(), &variables);
        if (!spawned) TraceLog(LOG_WARNING, "Spawn Actor: %s", spawnError.c_str());
        if (spawned) {
            RuntimeSpawn::ReplicateIfHost(spawned, classPath);

            for (Pin& p : node.outputs) {
                if (p.name == "Spawned Actor") {
                    p.defaultValue = ObjectPinRef::Encode(spawned->GetObjectKind(), spawned->GetObjectId());
                    break;
                }
            }
        }
    };
    NodeRegistry::Get().RegisterNode(spawnActor);

    NodeTemplate getShowMouseCursor;
    getShowMouseCursor.type = "Get_Show_Mouse_Cursor";
    getShowMouseCursor.category = "Actor";
    getShowMouseCursor.moduleName = "Stargraph";
    getShowMouseCursor.createPins = [](Node* node) {
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Show", PinType::Boolean, false, true});
    };
    getShowMouseCursor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor && ctx.actor->GetPlayerInfo() ? ctx.actor : World::Get().GetPlayer(0);
        for (const Pin& p : node.inputs) {
            if (p.name == "Player" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Player", ctx);
                break;
            }
        }
        if (!target || !target->GetPlayerInfo()) return;
        for (Pin& p : node.outputs) if (p.name == "Show") {
            p.defaultValue = target->showMouseCursor ? "1" : "0";
            break;
        }
    };
    NodeRegistry::Get().RegisterNode(getShowMouseCursor);

    NodeTemplate setShowMouseCursor;
    setShowMouseCursor.type = "Set_Show_Mouse_Cursor";
    setShowMouseCursor.category = "Actor";
    setShowMouseCursor.moduleName = "Stargraph";
    setShowMouseCursor.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->inputs.push_back({"Show", PinType::Boolean, true, false, 0, "1"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setShowMouseCursor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor && ctx.actor->GetPlayerInfo() ? ctx.actor : World::Get().GetPlayer(0);
        for (const Pin& p : node.inputs) {
            if (p.name == "Player" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Player", ctx);
                break;
            }
        }
        if (!target || !target->GetPlayerInfo()) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Show") {
                target->showMouseCursor = (p.defaultValue == "1" || p.defaultValue == "true");
                break;
            }
        }
    };
    NodeRegistry::Get().RegisterNode(setShowMouseCursor);

    NodeTemplate getViewTarget;
    getViewTarget.type = "Get_View_Target";
    getViewTarget.category = "Actor";
    getViewTarget.moduleName = "Stargraph";
    getViewTarget.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Out", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    getViewTarget.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) {
            target = World::Get().GetViewTarget();
        }
        if (!target) return;
        for (Pin& p : node.outputs) if (p.name == "Out") p.defaultValue = ObjectPinRef::Encode(target->GetObjectKind(), target->GetObjectId());
    };
    NodeRegistry::Get().RegisterNode(getViewTarget);

    NodeTemplate getInputFocus;
    getInputFocus.type = "Get_Input_Focus";
    getInputFocus.category = "Actor";
    getInputFocus.moduleName = "Stargraph";
    getInputFocus.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Out", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    getInputFocus.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) {
            target = World::Get().GetInputFocus();
        }
        if (!target) return;
        for (Pin& p : node.outputs) if (p.name == "Out") p.defaultValue = ObjectPinRef::Encode(target->GetObjectKind(), target->GetObjectId());
    };
    NodeRegistry::Get().RegisterNode(getInputFocus);

    NodeTemplate setInputFocus;
    setInputFocus.type = "Set_Input_Focus";
    setInputFocus.category = "Actor";
    setInputFocus.moduleName = "Stargraph";
    setInputFocus.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setInputFocus.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (target) World::Get().SetInputFocus(target);
    };
    NodeRegistry::Get().RegisterNode(setInputFocus);

    NodeTemplate addMovementInput;
    addMovementInput.type = "Add_Movement_Input";
    addMovementInput.category = "Actor";
    addMovementInput.moduleName = "Stargraph";
    addMovementInput.createPins = [](Node* node) {
        node->inputs.push_back({"In",             PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"World Direction", PinType::Vec3, true, false, 0, "0,0,1"});
        node->inputs.push_back({"Scale Value",     PinType::Float, true, false, 0, "1.0"});
        node->outputs.push_back({"Out",           PinType::Exec, false, true});
    };
    addMovementInput.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        Vector3 dir = {0, 0, 1};
        float scaleValue = 1.0f;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            }
            if (p.name == "World Direction") ReadVec3(p, dir.x, dir.y, dir.z);
            if (p.name == "Scale Value") scaleValue = p.defaultValue.AsFloat();
        }
        if (!target) return;
        target->AddMovementInput(dir, scaleValue);
    };
    NodeRegistry::Get().RegisterNode(addMovementInput);

    NodeTemplate getMovementSpeed;
    getMovementSpeed.type = "Get_Movement_Speed";
    getMovementSpeed.category = "Actor";
    getMovementSpeed.moduleName = "Stargraph";
    getMovementSpeed.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Speed",           PinType::Float, false, true, 0, "0.0"});
    };
    getMovementSpeed.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        char buf[64]; snprintf(buf, sizeof(buf), "%g", target->MovementSpeed);
        for (Pin& p : node.outputs) if (p.name == "Speed") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getMovementSpeed);

    NodeTemplate setMovementSpeed;
    setMovementSpeed.type = "Set_Movement_Speed";
    setMovementSpeed.category = "Actor";
    setMovementSpeed.moduleName = "Stargraph";
    setMovementSpeed.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"New Speed", PinType::Float, true, false, 0, "600.0"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setMovementSpeed.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        float newSpeed = 600.0f;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            }
            if (p.name == "New Speed") newSpeed = p.defaultValue.AsFloat();
        }
        if (!target) return;
        target->MovementSpeed = newSpeed;
    };
    NodeRegistry::Get().RegisterNode(setMovementSpeed);

    RegisterActorFloatProperty("Get_Movement_Acceleration", "Set_Movement_Acceleration", "Acceleration", "4000.0", &Actor::acceleration);
    RegisterActorFloatProperty("Get_Braking_Deceleration", "Set_Braking_Deceleration", "Braking Deceleration", "6000.0", &Actor::brakingDeceleration);
    RegisterActorFloatProperty("Get_Mass", "Set_Mass", "Mass", "1.0", &Actor::mass);

    NodeTemplate getVelocity;
    getVelocity.type = "Get_Velocity";
    getVelocity.category = "Actor";
    getVelocity.moduleName = "Stargraph";
    getVelocity.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Velocity", PinType::Vec3, false, true});
    };
    getVelocity.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ResolveTargetActor(node, ctx);
        if (!target) return;
        char buf[96];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f", target->velocity.x, target->velocity.y, target->velocity.z);
        for (Pin& p : node.outputs) if (p.name == "Velocity") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getVelocity);

    NodeTemplate setVelocity;
    setVelocity.type = "Set_Velocity";
    setVelocity.category = "Actor";
    setVelocity.moduleName = "Stargraph";
    setVelocity.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Velocity", PinType::Vec3, true, false, 0, "0,0,0"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setVelocity.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ResolveTargetActor(node, ctx);
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Velocity") {
                Vector3 v;
                ReadVec3(p, v.x, v.y, v.z);
                target->SetVelocity(v);
            }
        }
    };
    NodeRegistry::Get().RegisterNode(setVelocity);

    NodeTemplate addImpulse;
    addImpulse.type = "Add_Impulse";
    addImpulse.category = "Actor";
    addImpulse.moduleName = "Stargraph";
    addImpulse.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Impulse", PinType::Vec3, true, false, 0, "0,0,0"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    addImpulse.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ResolveTargetActor(node, ctx);
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Impulse") {
                Vector3 v;
                ReadVec3(p, v.x, v.y, v.z);
                target->AddImpulse(v);
            }
        }
    };
    NodeRegistry::Get().RegisterNode(addImpulse);

    NodeTemplate addControlYawInput;
    addControlYawInput.type = "Add_Control_Yaw_Input";
    addControlYawInput.category = "Actor";
    addControlYawInput.moduleName = "Stargraph";
    addControlYawInput.createPins = [](Node* node) {
        node->inputs.push_back({"In",    PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Value", PinType::Float, true, false, 0, "0.0"});
        node->outputs.push_back({"Out",  PinType::Exec, false, true});
    };
    addControlYawInput.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        float value = 0.0f;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            }
            if (p.name == "Value") value = p.defaultValue.AsFloat();
        }
        if (!target) return;
        target->AddControlYawInput(value);
    };
    NodeRegistry::Get().RegisterNode(addControlYawInput);

    NodeTemplate addControlPitchInput;
    addControlPitchInput.type = "Add_Control_Pitch_Input";
    addControlPitchInput.category = "Actor";
    addControlPitchInput.moduleName = "Stargraph";
    addControlPitchInput.createPins = [](Node* node) {
        node->inputs.push_back({"In",    PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Value", PinType::Float, true, false, 0, "0.0"});
        node->outputs.push_back({"Out",  PinType::Exec, false, true});
    };
    addControlPitchInput.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        float value = 0.0f;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            }
            if (p.name == "Value") value = p.defaultValue.AsFloat();
        }
        if (!target) return;
        target->AddControlPitchInput(value);
    };
    NodeRegistry::Get().RegisterNode(addControlPitchInput);

    NodeTemplate addControlRollInput;
    addControlRollInput.type = "Add_Control_Roll_Input";
    addControlRollInput.category = "Actor";
    addControlRollInput.moduleName = "Stargraph";
    addControlRollInput.createPins = [](Node* node) {
        node->inputs.push_back({"In",    PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Value", PinType::Float, true, false, 0, "0.0"});
        node->outputs.push_back({"Out",  PinType::Exec, false, true});
    };
    addControlRollInput.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        float value = 0.0f;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            }
            if (p.name == "Value") value = p.defaultValue.AsFloat();
        }
        if (!target) return;
        target->AddControlRollInput(value);
    };
    NodeRegistry::Get().RegisterNode(addControlRollInput);

    NodeTemplate getControlRotation;
    getControlRotation.type = "Get_Control_Rotation";
    getControlRotation.category = "Actor";
    getControlRotation.moduleName = "Stargraph";
    getControlRotation.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Rotation", PinType::Rotator, false, true});
    };
    getControlRotation.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        char buf[64];
        snprintf(buf, sizeof(buf), "%.3f,%.3f,%.3f",
            target->controlRotation.x, target->controlRotation.y, target->controlRotation.z);
        for (Pin& p : node.outputs) if (p.name == "Rotation") p.defaultValue = buf;
    };
    NodeRegistry::Get().RegisterNode(getControlRotation);

    NodeTemplate setControlRotation;
    setControlRotation.type = "Set_Control_Rotation";
    setControlRotation.category = "Actor";
    setControlRotation.moduleName = "Stargraph";
    setControlRotation.createPins = [](Node* node) {
        node->inputs.push_back({"In",       PinType::Exec, true,  false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Rotation", PinType::Rotator, true,  false, 0, "0,0,0"});
        node->outputs.push_back({"Out",     PinType::Exec, false, true});
    };
    setControlRotation.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Rotation") {
                Vector3 value = target->controlRotation;
                ReadVec3(p, value.x, value.y, value.z);
                target->SetControlRotation(value);
                break;
            }
        }
        if (target->controlRotation.x > 89.0f) target->controlRotation.x = 89.0f;
        if (target->controlRotation.x < -89.0f) target->controlRotation.x = -89.0f;
    };
    NodeRegistry::Get().RegisterNode(setControlRotation);

    NodeTemplate setViewTarget;
    setViewTarget.type = "Set_View_Target";
    setViewTarget.category = "Actor";
    setViewTarget.moduleName = "Stargraph";
    setViewTarget.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setViewTarget.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) {
                target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
                break;
            }
        }
        if (!target) return;
        for (const Pin& p : node.inputs) {
            if (p.name == "Player" && !p.defaultValue.empty()) {
                Players::SetViewTarget(ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Player", ctx), target);
                return;
            }
        }
        World::Get().SetViewTarget(target);
    };
    NodeRegistry::Get().RegisterNode(setViewTarget);

    NodeTemplate castToClass;
    castToClass.type = "Cast_To_Class";
    castToClass.category = "Actor";
    castToClass.moduleName = "Stargraph";
    castToClass.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->inputs.push_back({"Class", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Success", PinType::Exec, false, true});
        node->outputs.push_back({"Failed", PinType::Exec, false, true});
        node->outputs.push_back({"As", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    castToClass.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        std::string className;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
            if (p.name == "Class") className = p.defaultValue;
        }
        bool success = target && ObjectKindRegistry::Get().IsCompatible(target->GetObjectKind(), className);
        for (Pin& p : node.outputs) {
            if (p.name == "As") p.defaultValue = success ? ObjectPinRef::Encode(target->GetObjectKind(), target->GetObjectId()) : "";
        }
        GraphExecutor::RunFromPin(graph, &node, ctx, success ? "Success" : "Failed");
    };
    NodeRegistry::Get().RegisterNode(castToClass);

    NodeTemplate getActorOfClass;
    getActorOfClass.type = "Get_Actor_Of_Class";
    getActorOfClass.category = "Actor";
    getActorOfClass.moduleName = "Stargraph";
    getActorOfClass.createPins = [](Node* node) {
        node->inputs.push_back({"Class", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Out", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    getActorOfClass.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string className;
        for (const Pin& p : node.inputs) if (p.name == "Class") className = p.defaultValue;

        const std::vector<Actor*> matches = World::Get().FindActorsOfClass(className);
        Actor* found = matches.empty() ? nullptr : matches.front();
        for (Pin& p : node.outputs) {
            if (p.name == "Out") p.defaultValue = found ? ObjectPinRef::Encode(found->GetObjectKind(), found->GetObjectId()) : "";
        }
    };
    NodeRegistry::Get().RegisterNode(getActorOfClass);

    NodeTemplate getActorsOfClass;
    getActorsOfClass.type = "Get_Actors_Of_Class";
    getActorsOfClass.category = "Actor";
    getActorsOfClass.moduleName = "Stargraph";
    getActorsOfClass.createPins = [](Node* node) {
        node->inputs.push_back({"Class", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Actors", PinType::Array, false, true, 0, "", false, "Actor", PinType::Object});
    };
    getActorsOfClass.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string className;
        for (const Pin& p : node.inputs) if (p.name == "Class") className = p.defaultValue;

        std::vector<std::string> items;
        for (Actor* actor : World::Get().FindActorsOfClass(className)) {
            items.push_back(ObjectPinRef::Encode(actor->GetObjectKind(), actor->GetObjectId()));
        }
        for (Pin& p : node.outputs) if (p.name == "Actors") p.defaultValue = StarArray::Encode(items);
    };
    NodeRegistry::Get().RegisterNode(getActorsOfClass);

    NodeTemplate getActorName;
    getActorName.type = "Get_Actor_Name";
    getActorName.category = "Actor";
    getActorName.moduleName = "Stargraph";
    getActorName.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Name", PinType::String, false, true});
    };
    getActorName.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
        }
        for (Pin& p : node.outputs) if (p.name == "Name") p.defaultValue = target ? target->GetName() : std::string();
    };
    NodeRegistry::Get().RegisterNode(getActorName);

    NodeTemplate getGameActor;
    getGameActor.type = "Get_Game_Actor";
    getGameActor.category = "Actor";
    getGameActor.menuLabel = "Get Game";
    getGameActor.moduleName = "Stargraph";
    getGameActor.createPins = [](Node* node) {
        const std::string& gameClass = Project::Get().GetSettings().gameActorClass;
        node->outputs.push_back({"Out", PinType::Object, false, true, 0, "", false, gameClass.empty() ? std::string("Game") : gameClass});
    };
    getGameActor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* game = World::Get().GetEngineActor(EngineClasses::GameActor);
        for (Pin& p : node.outputs) {
            if (p.name == "Out") p.defaultValue = game ? ObjectPinRef::Encode(game->GetObjectKind(), game->GetObjectId()) : "";
        }
    };
    NodeRegistry::Get().RegisterNode(getGameActor);

    for (const char* base : { "Mode", "Player" }) {
        NodeTemplate getObject;
        getObject.type = std::string("Get_") + base;
        getObject.category = "Actor";
        getObject.moduleName = "Stargraph";
        const bool isPlayer = std::string(base) == "Player";
        getObject.createPins = [base = std::string(base), isPlayer](Node* node) {
            if (isPlayer) node->inputs.push_back({"Index", PinType::Integer, true, false, 0, "0"});
            const ProjectSettings& project = Project::Get().GetSettings();
            const std::string& configured = isPlayer ? project.playerActorClass : project.modeActorClass;
            node->outputs.push_back({"Out", PinType::Object, false, true, 0, "", false, configured.empty() ? base : configured});
        };
        getObject.execute = [isPlayer](Node& node, Stargraph& graph, ExecutionContext& ctx) {
            int index = 0;
            for (const Pin& p : node.inputs) if (p.name == "Index") index = atoi(p.defaultValue.c_str());
            Actor* found = isPlayer ? World::Get().GetPlayer(index) : World::Get().GetEngineActor(EngineClasses::ModeActor);
            for (Pin& p : node.outputs) {
                if (p.name == "Out") p.defaultValue = found ? ObjectPinRef::Encode(found->GetObjectKind(), found->GetObjectId()) : "";
            }
        };
        NodeRegistry::Get().RegisterNode(getObject);
    }

    NodeTemplate getMapName;
    getMapName.type = "Get_Map_Name";
    getMapName.category = "Actor";
    getMapName.moduleName = "Stargraph";
    getMapName.createPins = [](Node* node) { node->outputs.push_back({"Name", PinType::String, false, true}); };
    getMapName.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        for (Pin& p : node.outputs) p.defaultValue = std::filesystem::path(World::Get().GetCurrentLevelPath()).stem().string();
    };
    NodeRegistry::Get().RegisterNode(getMapName);

    NodeTemplate getLevelActor;
    getLevelActor.type = "Get_Level_Actor";
    getLevelActor.category = "Actor";
    getLevelActor.moduleName = "Stargraph";
    getLevelActor.engineBase = "Map";
    getLevelActor.createPins = [](Node* node) {
        node->inputs.push_back({"Actor", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Out", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    getLevelActor.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string name;
        for (const Pin& p : node.inputs) if (p.name == "Actor") name = p.defaultValue;
        Actor* found = LevelReferences::ResolveActor(name);
        for (Pin& p : node.outputs) {
            if (p.name == "Out") p.defaultValue = found ? ObjectPinRef::Encode(found->GetObjectKind(), found->GetObjectId()) : "";
        }
    };
    NodeRegistry::Get().RegisterNode(getLevelActor);

    auto playerNode = [](const char* type) {
        NodeTemplate t;
        t.type = type;
        t.category = "Actor";
        t.moduleName = "Stargraph";
        return t;
    };

    NodeTemplate possess = playerNode("Possess");
    possess.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"Success", PinType::Boolean, false, true});
    };
    possess.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
        }
        WriteBoolPin(node, "Success", Players::Possess(PlayerOf(node, ctx), target));
    };
    NodeRegistry::Get().RegisterNode(possess);

    NodeTemplate unpossess = playerNode("Unpossess");
    unpossess.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    unpossess.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Players::Unpossess(PlayerOf(node, ctx));
    };
    NodeRegistry::Get().RegisterNode(unpossess);

    NodeTemplate getPossessed = playerNode("Get_Possessed_Actor");
    getPossessed.createPins = [](Node* node) {
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Actor", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    getPossessed.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        WriteActorPin(node, "Actor", Players::Possessed(PlayerOf(node, ctx)));
    };
    NodeRegistry::Get().RegisterNode(getPossessed);

    NodeTemplate getOwner = playerNode("Get_Owner");
    getOwner.createPins = [](Node* node) {
        node->inputs.push_back({"Target", PinType::Object, true, false, 0, "", false, "Actor"});
        node->outputs.push_back({"Player", PinType::Object, false, true, 0, "", false, "Player"});
    };
    getOwner.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* target = ctx.actor;
        for (const Pin& p : node.inputs) {
            if (p.name == "Target" && !p.defaultValue.empty()) target = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Actor", ctx);
        }
        WriteActorPin(node, "Player", target ? target->GetOwnerPlayer() : nullptr);
    };
    NodeRegistry::Get().RegisterNode(getOwner);

    NodeTemplate getPlayerView = playerNode("Get_Player_View_Target");
    getPlayerView.createPins = [](Node* node) {
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Actor", PinType::Object, false, true, 0, "", false, "Actor"});
    };
    getPlayerView.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        WriteActorPin(node, "Actor", Players::GetViewTarget(PlayerOf(node, ctx)));
    };
    NodeRegistry::Get().RegisterNode(getPlayerView);

    NodeTemplate addLocalPlayer = playerNode("Add_Local_Player");
    addLocalPlayer.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Device", PinType::String, true, false, 0, "Gamepad 0"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"Player", PinType::Object, false, true, 0, "", false, "Player"});
    };
    addLocalPlayer.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string device;
        for (const Pin& p : node.inputs) if (p.name == "Device") device = p.defaultValue;
        WriteActorPin(node, "Player", Players::AddLocal(device));
    };
    NodeRegistry::Get().RegisterNode(addLocalPlayer);

    NodeTemplate removeLocalPlayer = playerNode("Remove_Local_Player");
    removeLocalPlayer.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
        node->outputs.push_back({"Success", PinType::Boolean, false, true});
    };
    removeLocalPlayer.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        Actor* player = nullptr;
        for (const Pin& p : node.inputs) {
            if (p.name == "Player" && !p.defaultValue.empty()) player = ObjectPinRef::ResolveAs<Actor>(node, p.defaultValue, "Player", ctx);
        }
        WriteBoolPin(node, "Success", Players::RemoveLocal(player));
    };
    NodeRegistry::Get().RegisterNode(removeLocalPlayer);

    NodeTemplate setSplitscreen = playerNode("Set_Splitscreen");
    setSplitscreen.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Enabled", PinType::Boolean, true, false, 0, "true"});
        node->outputs.push_back({"Out", PinType::Exec, false, true});
    };
    setSplitscreen.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        for (const Pin& p : node.inputs) if (p.name == "Enabled") Players::SetSplitscreen(p.defaultValue == "true");
    };
    NodeRegistry::Get().RegisterNode(setSplitscreen);

    NodeTemplate getPlayerInfo;
    getPlayerInfo.type = "Get_Player_Info";
    getPlayerInfo.category = "Actor";
    getPlayerInfo.moduleName = "Stargraph";
    getPlayerInfo.createPins = [](Node* node) {
        node->inputs.push_back({"Player", PinType::Object, true, false, 0, "", false, "Player"});
        node->outputs.push_back({"Id", PinType::Integer, false, true});
        node->outputs.push_back({"Name", PinType::String, false, true});
        node->outputs.push_back({"Ping", PinType::Integer, false, true});
        node->outputs.push_back({"Is Local", PinType::Boolean, false, true});
        node->outputs.push_back({"Is Host", PinType::Boolean, false, true});
    };
    getPlayerInfo.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string ref;
        for (const Pin& p : node.inputs) if (p.name == "Player") ref = p.defaultValue;
        Actor* player = ObjectPinRef::ResolveAs<Actor>(node, ref, "Player", ctx);
        const PlayerInfo* info = player ? player->GetPlayerInfo() : nullptr;
        if (!info) return;
        for (Pin& p : node.outputs) {
            if (p.name == "Id") p.defaultValue = std::to_string(info->id);
            else if (p.name == "Name") p.defaultValue = info->name;
            else if (p.name == "Ping") p.defaultValue = std::to_string(info->ping);
            else if (p.name == "Is Local") p.defaultValue = info->isLocal ? "true" : "false";
            else if (p.name == "Is Host") p.defaultValue = info->isHost ? "true" : "false";
        }
    };
    NodeRegistry::Get().RegisterNode(getPlayerInfo);

    NodeTemplate forEachActorOfClass;
    forEachActorOfClass.type = "For_Each_Actor_Of_Class";
    forEachActorOfClass.category = "Actor";
    forEachActorOfClass.moduleName = "Stargraph";
    forEachActorOfClass.createPins = [](Node* node) {
        node->inputs.push_back({"In", PinType::Exec, true, false});
        node->inputs.push_back({"Class", PinType::String, true, false, 0, ""});
        node->outputs.push_back({"Loop Body", PinType::Exec, false, true});
        node->outputs.push_back({"Current Actor", PinType::Object, false, true, 0, "", false, "Actor"});
        node->outputs.push_back({"Completed", PinType::Exec, false, true});
    };
    forEachActorOfClass.execute = [](Node& node, Stargraph& graph, ExecutionContext& ctx) {
        std::string className;
        for (const Pin& p : node.inputs) if (p.name == "Class") className = p.defaultValue;

        for (Actor* actor : World::Get().FindActorsOfClass(className)) {
            for (Pin& p : node.outputs) {
                if (p.name == "Current Actor") p.defaultValue = ObjectPinRef::Encode(actor->GetObjectKind(), actor->GetObjectId());
            }
            GraphExecutor::RunFromPin(graph, &node, ctx, "Loop Body");
        }
        GraphExecutor::RunFromPin(graph, &node, ctx, "Completed");
    };
    NodeRegistry::Get().RegisterNode(forEachActorOfClass);
}
