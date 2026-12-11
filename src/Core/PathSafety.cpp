#include "PathSafety.h"
#include <algorithm>
#include <cctype>
#include <initializer_list>

namespace fs = std::filesystem;

namespace {

std::string LowerExtension(const fs::path& path) {
    std::string ext = path.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return (char)std::tolower(c); });
    return ext;
}

bool ExtensionIn(const fs::path& path, std::initializer_list<const char*> allowed) {
    const std::string ext = LowerExtension(path);
    for (const char* candidate : allowed) {
        if (ext == candidate) return true;
    }
    return false;
}

fs::path ResolveReference(const fs::path& baseDir, const std::string& reference, bool (*extensionOk)(const fs::path&)) {
    if (reference.empty() || reference.size() > 1024 || reference.find('\0') != std::string::npos) return {};

    std::string normalized = reference;
    std::replace(normalized.begin(), normalized.end(), '\\', '/');

    for (size_t i = 0; i < normalized.size(); i++) {
        if (normalized[i] != ':') continue;
        const bool driveColon = i == 1 && std::isalpha((unsigned char)normalized[0]) && i + 1 < normalized.size() && normalized[i + 1] == '/';
        if (!driveColon) return {};
    }

    const fs::path relative(normalized);

    std::error_code ec;
    auto usable = [&](const fs::path& candidate) {
        return extensionOk(candidate) && fs::is_regular_file(candidate, ec) && PathSafety::IsInside(baseDir, candidate);
    };

    if (!relative.is_absolute() && !relative.has_root_name() && !relative.has_root_directory()) {
        const fs::path joined = (baseDir / relative).lexically_normal();
        if (usable(joined)) return joined;
    }

    const std::string leaf = relative.filename().string();
    if (PathSafety::IsPlainFileName(leaf)) {
        const fs::path candidate = baseDir / leaf;
        if (usable(candidate)) return candidate;
    }
    return {};
}

}

namespace PathSafety {

bool IsPlainFileName(const std::string& name) {
    if (name.empty() || name.size() > 255) return false;
    if (name == "." || name == "..") return false;
    for (char c : name) {
        if (c == '/' || c == '\\' || c == ':' || (unsigned char)c < 32) return false;
    }
    return true;
}

bool IsSafeRelativePath(const std::string& path) {
    if (path.empty() || path.size() > 1024) return false;
    if (path.find('\0') != std::string::npos || path.find(':') != std::string::npos) return false;
    if (path[0] == '/' || path[0] == '\\') return false;
    size_t start = 0;
    while (start <= path.size()) {
        size_t end = path.find_first_of("/\\", start);
        if (end == std::string::npos) end = path.size();
        const std::string part = path.substr(start, end - start);
        if (part == ".." || (end == path.size() && part.empty())) return false;
        start = end + 1;
    }
    return true;
}

bool IsInside(const fs::path& root, const fs::path& candidate) {
    std::error_code ec;
    const fs::path canonicalRoot = fs::weakly_canonical(root, ec);
    if (ec) return false;
    const fs::path canonicalCandidate = fs::weakly_canonical(candidate, ec);
    if (ec) return false;

    auto rootIt = canonicalRoot.begin();
    auto rootEnd = canonicalRoot.end();
    auto candIt = canonicalCandidate.begin();
    auto candEnd = canonicalCandidate.end();
    for (; rootIt != rootEnd; ++rootIt) {
        if (rootIt->empty()) continue;
        if (candIt == candEnd || *rootIt != *candIt) return false;
        ++candIt;
    }
    return true;
}

bool IsDirectChildOf(const fs::path& root, const fs::path& dir) {
    std::error_code ec;
    const fs::path canonicalDir = fs::weakly_canonical(dir, ec);
    if (ec || canonicalDir.filename().empty()) return false;
    const fs::path parent = canonicalDir.parent_path();
    if (parent.empty()) return false;
    const bool same = fs::equivalent(parent, root, ec);
    return !ec && same;
}

bool IsImageExtension(const fs::path& path) {
    return ExtensionIn(path, { ".png", ".jpg", ".jpeg", ".bmp", ".tga", ".gif", ".psd", ".hdr", ".qoi", ".dds" });
}

bool IsMtlExtension(const fs::path& path) {
    return ExtensionIn(path, { ".mtl" });
}

bool IsMediaSourceExtension(const fs::path& path) {
    return IsImageExtension(path) || IsMtlExtension(path) ||
           ExtensionIn(path, { ".obj", ".gltf", ".glb", ".iqm", ".wav", ".mp3", ".ogg", ".flac", ".xm", ".mod",
                               ".ttf", ".otf", ".mid", ".midi", ".sf2" });
}

fs::path ResolveMtlReference(const fs::path& baseDir, const std::string& reference) {
    return ResolveReference(baseDir, reference, &IsMtlExtension);
}

fs::path ResolveTextureReference(const fs::path& baseDir, const std::string& reference) {
    return ResolveReference(baseDir, reference, &IsImageExtension);
}

}
