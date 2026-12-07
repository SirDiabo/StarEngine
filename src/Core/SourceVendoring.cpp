#include "SourceVendoring.h"
#include "ObjMtlParser.h"
#include "PathSafety.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace {

const char* kVendorFolder = "_Source";

bool CopyFileInto(const fs::path& src, const fs::path& destDir) {
    std::error_code ec;
    fs::create_directories(destDir, ec);
    const fs::path dest = destDir / src.filename();
    if (fs::exists(dest, ec) && fs::equivalent(src, dest, ec)) return true;
    ec.clear();
    fs::copy_file(src, dest, fs::copy_options::overwrite_existing, ec);
    return !ec;
}

std::vector<uint8_t> ReadBytes(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::vector<uint8_t>((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool SameContent(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    const auto sizeA = fs::file_size(a, ec);
    if (ec) return false;
    const auto sizeB = fs::file_size(b, ec);
    if (ec || sizeA != sizeB) return false;

    std::ifstream inA(a, std::ios::binary);
    std::ifstream inB(b, std::ios::binary);
    if (!inA || !inB) return false;
    std::vector<char> bufA(1 << 16), bufB(1 << 16);
    while (inA && inB) {
        inA.read(bufA.data(), (std::streamsize)bufA.size());
        inB.read(bufB.data(), (std::streamsize)bufB.size());
        const std::streamsize readA = inA.gcount();
        if (readA != inB.gcount()) return false;
        if (!std::equal(bufA.begin(), bufA.begin() + readA, bufB.begin())) return false;
        if (readA == 0) break;
    }
    return true;
}

std::string KeyOf(const fs::path& path) {
    std::string key = path.lexically_normal().generic_string();
#ifdef _WIN32
    for (char& c : key) c = (char)std::tolower((unsigned char)c);
#endif
    return key;
}

std::string SanitizeGroupName(const std::string& name) {
    std::string result;
    for (char c : name) {
        const unsigned char uc = (unsigned char)c;
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|' || uc < 0x20) {
            result += '_';
        } else {
            result += c;
        }
    }
    while (!result.empty() && (result.back() == '.' || result.back() == ' ')) result.pop_back();
    while (!result.empty() && result.front() == ' ') result.erase(result.begin());
    if (result.empty() || result == "." || result == "..") result = "Import";
    if (result.size() > 120) result.resize(120);
    return result;
}

bool IsAssetFileExtension(const fs::path& path) {
    const std::string ext = path.extension().string();
    return ext == ".starasset" || ext == ".startex" || ext == ".staranim" || ext == ".starsound";
}

}

std::string SourceVendoring::NewGroupName(const std::string& contentRootStr, const std::string& baseName) {
    const std::string base = SanitizeGroupName(baseName);
    const fs::path vendorRoot = fs::path(contentRootStr) / kVendorFolder;
    std::error_code ec;
    std::string candidate = base;
    int suffix = 1;
    while (fs::exists(vendorRoot / candidate, ec)) candidate = base + "_" + std::to_string(suffix++);
    return candidate;
}

std::string SourceVendoring::GroupOf(const std::string& vendoredRelativePath) {
    const fs::path path(vendoredRelativePath);
    auto it = path.begin();
    if (it == path.end() || *it != kVendorFolder) return "";
    ++it;
    if (it == path.end()) return "";
    const std::string group = it->string();
    ++it;
    if (it == path.end()) return "";
    return PathSafety::IsPlainFileName(group) ? group : "";
}

std::string SourceVendoring::Vendor(const std::string& contentRootStr, const std::string& absoluteSourcePathStr,
                                     const std::string& groupName, bool replaceExisting) {
    const fs::path contentRoot(contentRootStr);
    const fs::path source(absoluteSourcePathStr);
    std::error_code ec;
    if (!fs::is_regular_file(source, ec)) return "";
    if (!PathSafety::IsPlainFileName(groupName)) return "";

    const fs::path vendorDir = contentRoot / kVendorFolder / groupName;
    fs::create_directories(vendorDir, ec);
    if (ec) return "";

    fs::path dest = vendorDir / source.filename();
    bool needsCopy = true;
    if (fs::exists(dest, ec)) {
        if (fs::equivalent(source, dest, ec)) {
            needsCopy = false;
        } else if (!replaceExisting) {
            const std::string stem = source.stem().string();
            const std::string ext = source.extension().string();
            int suffix = 1;
            while (fs::exists(dest, ec)) {
                if (SameContent(source, dest)) {
                    needsCopy = false;
                    break;
                }
                dest = vendorDir / (stem + "_" + std::to_string(suffix++) + ext);
            }
        }
    }
    ec.clear();
    if (needsCopy) {
        fs::copy_file(source, dest, fs::copy_options::overwrite_existing, ec);
        if (ec) return "";
    }

    if (ObjMtlParser::IsObjFile(source)) {
        std::vector<uint8_t> objBytes = ReadBytes(source);
        for (const std::string& mtlName : ObjMtlParser::ParseMtllibReferences(objBytes)) {
            fs::path mtlPath = PathSafety::ResolveMtlReference(source.parent_path(), mtlName);
            if (mtlPath.empty()) continue;
            CopyFileInto(mtlPath, vendorDir);

            std::vector<uint8_t> mtlBytes = ReadBytes(mtlPath);
            for (const std::string& texName : ObjMtlParser::ParseMtlTextureReferences(mtlBytes)) {
                fs::path texPath = PathSafety::ResolveTextureReference(mtlPath.parent_path(), texName);
                if (!texPath.empty()) CopyFileInto(texPath, vendorDir);
            }
        }
    }

    fs::path relative = fs::relative(dest, contentRoot, ec);
    if (ec) return "";
    return relative.generic_string();
}

bool SourceVendoring::ReserveFile(const std::string& contentRootStr, const std::string& groupName, const std::string& fileName,
                                   fs::path& outAbsolutePath, std::string& outRelativePath) {
    if (!PathSafety::IsPlainFileName(groupName) || !PathSafety::IsPlainFileName(fileName)) return false;
    const fs::path contentRoot(contentRootStr);
    const fs::path vendorDir = contentRoot / kVendorFolder / groupName;
    std::error_code ec;
    fs::create_directories(vendorDir, ec);
    if (ec) return false;

    const fs::path name(fileName);
    const std::string stem = name.stem().string();
    const std::string ext = name.extension().string();
    fs::path candidate = vendorDir / name;
    int suffix = 1;
    while (fs::exists(candidate, ec)) candidate = vendorDir / (stem + "_" + std::to_string(suffix++) + ext);

    const fs::path relative = fs::relative(candidate, contentRoot, ec);
    if (ec) return false;
    outAbsolutePath = candidate;
    outRelativePath = relative.generic_string();
    return true;
}

std::string SourceVendoring::ReadVendoredPath(const fs::path& assetFile) {
    if (!IsAssetFileExtension(assetFile)) return "";
    std::ifstream in(assetFile);
    if (!in) return "";
    const std::string key = "VendoredSource=";
    std::string line;
    for (int i = 0; i < 40 && std::getline(in, line); i++) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.compare(0, key.size(), key) == 0) return line.substr(key.size());
    }
    return "";
}

std::set<std::string> SourceVendoring::CollectReferencedPaths(const fs::path& contentRoot,
                                                               const std::set<fs::path>& excludedAssetFiles) {
    std::set<std::string> excluded;
    for (const fs::path& path : excludedAssetFiles) excluded.insert(KeyOf(path));

    std::set<std::string> referenced;
    std::error_code ec;
    fs::recursive_directory_iterator it(contentRoot, fs::directory_options::skip_permission_denied, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (it->is_directory(entryEc)) {
            if (it->path().filename() == kVendorFolder && it->path().parent_path() == contentRoot) it.disable_recursion_pending();
            continue;
        }
        if (!it->is_regular_file(entryEc) || !IsAssetFileExtension(it->path())) continue;
        if (excluded.count(KeyOf(it->path()))) continue;
        const std::string vendored = ReadVendoredPath(it->path());
        if (!vendored.empty()) referenced.insert(KeyOf(fs::path(vendored)));
    }
    return referenced;
}

std::vector<fs::path> SourceVendoring::PlanRemoval(const fs::path& contentRoot, const std::set<fs::path>& removedAssetFiles) {
    const std::set<std::string> referenced = CollectReferencedPaths(contentRoot, removedAssetFiles);
    std::set<std::string> referencedDirs;
    for (const std::string& path : referenced) referencedDirs.insert(KeyOf(fs::path(path).parent_path()));

    const fs::path vendorRoot = (contentRoot / kVendorFolder).lexically_normal();
    std::vector<fs::path> plan;
    std::set<std::string> planned;
    for (const fs::path& assetFile : removedAssetFiles) {
        const std::string vendored = ReadVendoredPath(assetFile);
        if (vendored.empty()) continue;

        const fs::path relative(vendored);
        const fs::path file = (contentRoot / relative).lexically_normal();
        const fs::path dir = file.parent_path();
        const fs::path underRoot = dir.lexically_relative(vendorRoot);
        if (underRoot.empty() || underRoot == "." || *underRoot.begin() == "..") continue;

        const bool dirShared = referencedDirs.count(KeyOf(relative.parent_path())) > 0;
        const fs::path target = dirShared ? file : dir;
        if (dirShared && referenced.count(KeyOf(relative))) continue;
        if (planned.insert(KeyOf(target)).second) plan.push_back(target);
    }
    return plan;
}
