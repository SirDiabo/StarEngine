#pragma once
#include "Runtime/ComponentDecl.h"
#include "raylib.h"
#include <string>
#include <vector>

struct BasicActorDef {
    std::string label;
    Color accentColor;
    std::string iconFile;
    std::string kindName;
    std::vector<ComponentDecl> components;
};

const std::vector<BasicActorDef>& GetBasicActorDefs();
