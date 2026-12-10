#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace ModuleThumbnail {

const size_t kMaxFileBytes = 512 * 1024;
const int kMaxDimension = 512;

inline bool IsValidFileName(const std::string& fileName) {
    if (fileName.empty() || fileName.size() > 64) return false;
    if (fileName[0] == '.' || fileName[0] == '-') return false;
    if (fileName.find("..") != std::string::npos) return false;
    for (char c : fileName) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
        if (!ok) return false;
    }
    const size_t dot = fileName.rfind('.');
    if (dot == std::string::npos) return false;
    std::string extension = fileName.substr(dot);
    for (char& c : extension) c = (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg";
}

std::string FindInFolder(const std::filesystem::path& moduleDir, const std::string& declaredName = "");

bool Load(const std::filesystem::path& file, std::vector<unsigned char>& outBytes, std::string& outDecoderExtension);

}
