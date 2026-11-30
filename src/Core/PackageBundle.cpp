#include "PackageBundle.h"
#include "EngineRoot.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace PackageBundle {

std::vector<std::string> ExternalPakCandidates(const std::string& exePath) {
    std::vector<std::string> out;
    if (exePath.empty()) return out;
    fs::path exeDir = fs::path(exePath).parent_path();
    if (EngineRoot::IsInsideAppBundle(exePath)) out.push_back((exeDir.parent_path() / "Resources" / kExternalPakName).string());
    out.push_back((exeDir / kExternalPakName).string());
    return out;
}

std::string SanitizeName(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c < 0x20 || c == 0x7f || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            out += '_';
        } else {
            out += (char)c;
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    size_t start = 0;
    while (start < out.size() && (out[start] == ' ' || out[start] == '.')) start++;
    out = out.substr(start);
    return out.empty() ? std::string("Game") : out;
}

std::string BundleIdentifier(const std::string& name) {
    std::string tail;
    for (unsigned char c : name) {
        if (std::isalnum(c)) tail += (char)std::tolower(c);
        else if (!tail.empty() && tail.back() != '-') tail += '-';
    }
    while (!tail.empty() && tail.back() == '-') tail.pop_back();
    if (tail.empty()) tail = "game";
    return "io.starengine.game." + tail;
}

std::string XmlEscape(const std::string& text) {
    std::string out;
    for (char c : text) {
        switch (c) {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            case '\'': out += "&apos;"; break;
            default:
                if ((unsigned char)c < 0x20 && c != '\n' && c != '\t') break;
                out += c;
        }
    }
    return out;
}

std::string BuildInfoPlist(const PlistInfo& info) {
    auto entry = [](const char* key, const std::string& value) {
        return std::string("    <key>") + key + "</key><string>" + XmlEscape(value) + "</string>\n";
    };
    std::string plist =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
        "<plist version=\"1.0\">\n"
        "<dict>\n";
    plist += entry("CFBundleName", info.name);
    plist += entry("CFBundleDisplayName", info.name);
    plist += entry("CFBundleIdentifier", info.identifier);
    plist += entry("CFBundleExecutable", info.executable);
    plist += entry("CFBundlePackageType", "APPL");
    plist += entry("CFBundleShortVersionString", info.version);
    plist += entry("CFBundleVersion", info.buildNumber);
    plist += entry("LSMinimumSystemVersion", "11.0");
    plist += "    <key>NSHighResolutionCapable</key><true/>\n";
    plist += entry("NSPrincipalClass", "NSApplication");
    if (!info.iconFile.empty()) plist += entry("CFBundleIconFile", info.iconFile);
    plist += "</dict>\n</plist>\n";
    return plist;
}

namespace {

BundleResult Fail(const std::string& message) {
    BundleResult result;
    result.error = message;
    return result;
}

bool WriteFile(const fs::path& path, const std::vector<uint8_t>& bytes) {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;
    out.write(reinterpret_cast<const char*>(bytes.data()), (std::streamsize)bytes.size());
    return out.good();
}

}

BundleResult AssembleMacBundle(const BundleInput& input) {
    if (input.outputDir.empty() || input.exePath.empty() || input.pakPath.empty()) return Fail("The bundle needs an output folder, an executable and a pak.");
    if (!fs::exists(input.exePath)) return Fail("The game executable to bundle was not found: " + input.exePath);
    if (!fs::exists(input.pakPath)) return Fail("The pak to bundle was not found: " + input.pakPath);

    const std::string name = SanitizeName(input.name);
    const fs::path bundle = fs::path(input.outputDir) / (name + ".app");
    const fs::path macosDir = bundle / "Contents" / "MacOS";
    const fs::path resourcesDir = bundle / "Contents" / "Resources";

    std::error_code ec;
    fs::remove_all(bundle, ec);
    fs::create_directories(macosDir, ec);
    if (ec) return Fail("Could not create the app bundle folders: " + ec.message());
    fs::create_directories(resourcesDir, ec);
    if (ec) return Fail("Could not create the app bundle folders: " + ec.message());

    const fs::path bundledExe = macosDir / name;
    fs::rename(input.exePath, bundledExe, ec);
    if (ec) {
        ec.clear();
        fs::copy_file(input.exePath, bundledExe, fs::copy_options::overwrite_existing, ec);
        if (ec) return Fail("Could not move the executable into the app bundle: " + ec.message());
        fs::remove(input.exePath, ec);
    }
    fs::permissions(bundledExe, fs::perms::owner_exec | fs::perms::group_exec | fs::perms::others_exec, fs::perm_options::add, ec);

    fs::copy_file(input.pakPath, resourcesDir / kExternalPakName, fs::copy_options::overwrite_existing, ec);
    if (ec) return Fail("Could not copy the pak into the app bundle: " + ec.message());

    PlistInfo plist;
    plist.name = name;
    plist.identifier = BundleIdentifier(name);
    plist.executable = name;
    plist.version = input.version;
    plist.buildNumber = input.buildNumber;
    if (!input.icns.empty()) {
        if (!WriteFile(resourcesDir / (name + ".icns"), input.icns)) return Fail("Could not write the app icon into the bundle.");
        plist.iconFile = name;
    }

    const std::string plistText = BuildInfoPlist(plist);
    if (!WriteFile(bundle / "Contents" / "Info.plist", std::vector<uint8_t>(plistText.begin(), plistText.end()))) {
        return Fail("Could not write Info.plist into the app bundle.");
    }

    BundleResult result;
    result.success = true;
    result.bundlePath = bundle.string();
    result.executablePath = bundledExe.string();
    return result;
}

}
