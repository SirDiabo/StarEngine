#pragma once
#include "raylib.h"

class Actor;
class StarMap;

namespace GameSession {

void BeginSession(StarMap& map);
bool UpdateLevelChange(StarMap& map);
void EndSession();
void UpdateActiveCamera(Camera3D& camera);
void ApplyCamera(const Actor& viewTarget, Camera3D& camera);
void RestoreLocalPlay();

}
