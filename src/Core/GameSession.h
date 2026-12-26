#pragma once
#include "raylib.h"

class StarMap;

namespace GameSession {

void BeginSession(StarMap& map);
bool UpdateLevelChange(StarMap& map);
void EndSession();
void UpdateActiveCamera(Camera3D& camera);

}
