#pragma once
#include "ComponentDecl.h"
#include <vector>

namespace ComponentTree {

struct Entry {
    size_t index = 0;
    int depth = 0;
};

std::vector<const ComponentDecl*> ParentChain(const std::vector<ComponentDecl>& components, const ComponentDecl& target);
std::vector<Entry> Flatten(const std::vector<ComponentDecl>& components);

}
