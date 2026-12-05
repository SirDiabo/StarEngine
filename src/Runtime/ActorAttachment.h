#pragma once
#include <string>

class Actor;
class Component;

namespace ActorAttachment {

bool AttachActor(Actor* child, Actor* parent, Component* parentSocket, bool keepWorldTransform, std::string& outError);
void DetachActor(Actor* child);
bool SetComponentParent(Component* comp, Component* newParent, bool keepWorldTransform, std::string& outError);
Actor* DetachComponent(Component* comp, std::string& outError);

}
