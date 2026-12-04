#pragma once
#include "PathSafety.h"
#include <filesystem>
#include <string>

namespace AssetSavePath {

inline std::string NormalizeFolder(const std::string& folder) {
    std::string out;
    for (char c : folder) out += (c == '\\') ? '/' : c;
    size_t start = 0;
    while (start < out.size() && (out[start] == '/' || out[start] == ' ')) start++;
    size_t end = out.size();
    while (end > start && (out[end - 1] == '/' || out[end - 1] == ' ')) end--;
    return out.substr(start, end - start);
}

inline std::string Validate(const std::string& name, const std::string& folder) {
    if (name.empty()) return "Enter a name.";
    if (!PathSafety::IsPlainFileName(name)) return "The name cannot contain path separators or reserved characters.";
    const std::string normalized = NormalizeFolder(folder);
    if (!normalized.empty()) {
        std::filesystem::path path(normalized);
        if (path.is_absolute() || path.has_root_name()) return "The folder must be inside the Content folder.";
        for (const std::filesystem::path& part : path) {
            if (part == ".." || part == ".") return "The folder cannot contain '.' or '..'.";
            if (!PathSafety::IsPlainFileName(part.string())) return "The folder contains reserved characters.";
        }
    }
    return {};
}

inline std::string RelativeTarget(const std::string& name, const std::string& folder, const std::string& extension) {
    const std::string normalized = NormalizeFolder(folder);
    return normalized.empty() ? name + extension : normalized + "/" + name + extension;
}

}
