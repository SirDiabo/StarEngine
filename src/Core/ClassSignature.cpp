#include "ClassSignature.h"

std::string SigType::ToText() const {
    std::string base;
    switch (kind) {
        case SigKind::Void: base = "Void"; break;
        case SigKind::Bool: base = "Bool"; break;
        case SigKind::Int: base = "Int"; break;
        case SigKind::Float: base = "Float"; break;
        case SigKind::String: base = "String"; break;
        case SigKind::Vec3: base = "Vec3"; break;
        case SigKind::Rotator: base = "Rotator"; break;
        case SigKind::Object: base = objectKind.empty() ? std::string("Object") : "Object<" + objectKind + ">"; break;
    }
    return isArray ? "Array<" + base + ">" : base;
}

const SigVariable* ClassSignature::FindVariable(const std::string& name) const {
    for (const SigVariable& variable : variables) {
        if (variable.name == name) return &variable;
    }
    return nullptr;
}

const SigFunction* ClassSignature::FindFunction(const std::string& name) const {
    for (const SigFunction& function : functions) {
        if (function.name == name) return &function;
    }
    return nullptr;
}

const SigEvent* ClassSignature::FindEvent(const std::string& name) const {
    for (const SigEvent& event : events) {
        if (event.name == name) return &event;
    }
    return nullptr;
}
