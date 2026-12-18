#include "GameVersion.h"

namespace GameVersion {

bool IsValid(const std::string& version) {
    if (version.empty() || version.size() > kMaxBytes) return false;
    if (version.front() == ' ' || version.back() == ' ') return false;
    for (unsigned char c : version) {
        if (c < 0x20 || c > 0x7E) return false;
    }
    return true;
}

}
