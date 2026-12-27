#pragma once
#include "raylib.h"

class Actor;

namespace SpectatorActor {

Actor* Spawn(Vector3 position, Vector3 rotation);
bool WantsCursor();

}
