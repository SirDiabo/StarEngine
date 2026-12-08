#pragma once
#include <string>
#include <vector>

struct ModuleVersion {
    std::vector<unsigned long> numbers;
    std::vector<std::string> prerelease;
};

namespace ModuleVersionUtil {

bool Parse(const std::string& text, ModuleVersion& out);

int Compare(const ModuleVersion& a, const ModuleVersion& b);

bool IsPrerelease(const ModuleVersion& version);

bool UpdateAvailable(const std::string& installed, const std::string& latest);

bool IsAtLeast(const std::string& version, const std::string& minimum);

}
