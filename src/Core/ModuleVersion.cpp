#include "ModuleVersion.h"
#include <algorithm>

namespace {

const size_t kMaxVersionLength = 40;
const size_t kMaxNumbers = 4;
const size_t kMaxDigits = 9;

bool IsDigit(char c) {
    return c >= '0' && c <= '9';
}

bool IsIdentifierChar(char c) {
    return IsDigit(c) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-';
}

bool AllDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (!IsDigit(c)) return false;
    }
    return true;
}

int ComparePrereleaseIdentifier(const std::string& a, const std::string& b) {
    const bool numericA = AllDigits(a);
    const bool numericB = AllDigits(b);
    if (numericA && numericB) {
        const unsigned long long valueA = std::stoull(a);
        const unsigned long long valueB = std::stoull(b);
        return valueA < valueB ? -1 : (valueA > valueB ? 1 : 0);
    }
    if (numericA) return -1;
    if (numericB) return 1;
    return a < b ? -1 : (a > b ? 1 : 0);
}

}

bool ModuleVersionUtil::Parse(const std::string& input, ModuleVersion& out) {
    out = ModuleVersion();
    if (input.empty() || input.size() > kMaxVersionLength) return false;

    size_t i = 0;
    if (input[0] == 'v' || input[0] == 'V') i = 1;

    std::string build;
    size_t end = input.size();
    const size_t plus = input.find('+', i);
    if (plus != std::string::npos) {
        build = input.substr(plus + 1);
        end = plus;
        if (build.empty()) return false;
        for (char c : build) {
            if (!IsIdentifierChar(c) && c != '.') return false;
        }
    }

    std::string core = input.substr(i, end - i);
    std::string pre;
    const size_t dash = core.find('-');
    if (dash != std::string::npos) {
        pre = core.substr(dash + 1);
        core = core.substr(0, dash);
        if (pre.empty()) return false;
    }

    if (core.empty()) return false;
    size_t start = 0;
    while (start <= core.size()) {
        size_t dot = core.find('.', start);
        if (dot == std::string::npos) dot = core.size();
        const std::string part = core.substr(start, dot - start);
        if (!AllDigits(part) || part.size() > kMaxDigits) return false;
        if (out.numbers.size() >= kMaxNumbers) return false;
        out.numbers.push_back(std::stoul(part));
        if (dot == core.size()) break;
        start = dot + 1;
    }

    if (!pre.empty()) {
        size_t s = 0;
        while (s <= pre.size()) {
            size_t dot = pre.find('.', s);
            if (dot == std::string::npos) dot = pre.size();
            const std::string identifier = pre.substr(s, dot - s);
            if (identifier.empty()) return false;
            for (char c : identifier) {
                if (!IsIdentifierChar(c)) return false;
            }
            if (AllDigits(identifier) && identifier.size() > kMaxDigits) return false;
            out.prerelease.push_back(identifier);
            if (dot == pre.size()) break;
            s = dot + 1;
        }
    }
    return true;
}

int ModuleVersionUtil::Compare(const ModuleVersion& a, const ModuleVersion& b) {
    const size_t count = std::max(a.numbers.size(), b.numbers.size());
    for (size_t i = 0; i < count; i++) {
        const unsigned long valueA = i < a.numbers.size() ? a.numbers[i] : 0;
        const unsigned long valueB = i < b.numbers.size() ? b.numbers[i] : 0;
        if (valueA != valueB) return valueA < valueB ? -1 : 1;
    }

    if (a.prerelease.empty() && b.prerelease.empty()) return 0;
    if (a.prerelease.empty()) return 1;
    if (b.prerelease.empty()) return -1;

    const size_t shared = std::min(a.prerelease.size(), b.prerelease.size());
    for (size_t i = 0; i < shared; i++) {
        const int cmp = ComparePrereleaseIdentifier(a.prerelease[i], b.prerelease[i]);
        if (cmp != 0) return cmp;
    }
    if (a.prerelease.size() == b.prerelease.size()) return 0;
    return a.prerelease.size() < b.prerelease.size() ? -1 : 1;
}

bool ModuleVersionUtil::IsPrerelease(const ModuleVersion& version) {
    return !version.prerelease.empty();
}

bool ModuleVersionUtil::UpdateAvailable(const std::string& installed, const std::string& latest) {
    ModuleVersion installedVersion, latestVersion;
    if (!Parse(installed, installedVersion) || !Parse(latest, latestVersion)) return false;
    if (Compare(latestVersion, installedVersion) <= 0) return false;
    if (IsPrerelease(latestVersion) && !IsPrerelease(installedVersion)) return false;
    return true;
}

bool ModuleVersionUtil::IsAtLeast(const std::string& version, const std::string& minimum) {
    ModuleVersion have, need;
    if (!Parse(minimum, need)) return false;
    if (!Parse(version, have)) return false;
    ModuleVersion haveRelease = have;
    haveRelease.prerelease.clear();
    return Compare(haveRelease, need) >= 0;
}
