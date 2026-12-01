#pragma once
#include <string>

namespace MeshVisibility {

enum class Mode { Everyone, OwnerNoSee, OnlyOwnerSee };

constexpr const char* kEveryone = "Everyone";
constexpr const char* kOwnerNoSee = "Owner No See";
constexpr const char* kOnlyOwnerSee = "Only Owner See";

inline Mode ParseMode(const std::string& text) {
    if (text == kOwnerNoSee) return Mode::OwnerNoSee;
    if (text == kOnlyOwnerSee) return Mode::OnlyOwnerSee;
    return Mode::Everyone;
}

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::OwnerNoSee: return kOwnerNoSee;
        case Mode::OnlyOwnerSee: return kOnlyOwnerSee;
        default: return kEveryone;
    }
}

inline bool IsVisibleTo(Mode mode, bool viewerIsOwner) {
    switch (mode) {
        case Mode::OwnerNoSee: return !viewerIsOwner;
        case Mode::OnlyOwnerSee: return viewerIsOwner;
        default: return true;
    }
}

inline bool CastsShadowFor(Mode mode, bool castsShadow, bool drawHiddenShadow, bool viewerIsOwner) {
    if (!castsShadow) return false;
    switch (mode) {
        case Mode::OwnerNoSee: return viewerIsOwner ? drawHiddenShadow : true;
        case Mode::OnlyOwnerSee: return false;
        default: return true;
    }
}

}
