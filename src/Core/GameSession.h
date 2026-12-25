#pragma once
#include "raylib.h"

class StarMap;

namespace GameSession {

void BeginSession(StarMap& map);
void ChangeLevel(StarMap& map);
void EndSession();
void UpdateActiveCamera(Camera3D& camera);

}
