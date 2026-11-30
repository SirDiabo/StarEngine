#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace PackageBundle {

constexpr const char* kExternalPakName = "content.starpak";

std::vector<std::string> ExternalPakCandidates(const std::string& exePath);

std::string SanitizeName(const std::string& name);

std::string BundleIdentifier(const std::string& name);

std::string XmlEscape(const std::string& text);

struct PlistInfo {
    std::string name;
    std::string identifier;
    std::string executable;
    std::string version = "1.0";
    std::string buildNumber = "1";
    std::string iconFile;
};

std::string BuildInfoPlist(const PlistInfo& info);

struct BundleInput {
    std::string outputDir;
    std::string name;
    std::string exePath; 
    std::string pakPath; 
    std::vector<uint8_t> icns;
    std::string version = "1.0";
    std::string buildNumber = "1";
};

struct BundleResult {
    bool success = false;
    std::string error;
    std::string bundlePath;
    std::string executablePath;
};

BundleResult AssembleMacBundle(const BundleInput& input);

}
