#include "ModuleThumbnail.h"
#include "ImageHeader.h"
#include <fstream>

namespace fs = std::filesystem;

std::string ModuleThumbnail::FindInFolder(const fs::path& moduleDir, const std::string& declaredName) {
    static const char* names[] = { "thumb.png", "thumb.jpg", "thumb.jpeg" };
    std::error_code ec;
    if (IsValidFileName(declaredName)) {
        const fs::path declared = moduleDir / declaredName;
        if (!fs::is_symlink(declared, ec) && fs::is_regular_file(declared, ec)) return declared.string();
    }
    for (const char* name : names) {
        const fs::path candidate = moduleDir / name;
        if (fs::is_symlink(candidate, ec)) continue;
        if (fs::is_regular_file(candidate, ec)) return candidate.string();
    }
    return "";
}

bool ModuleThumbnail::Load(const fs::path& file, std::vector<unsigned char>& outBytes, std::string& outDecoderExtension) {
    outBytes.clear();
    outDecoderExtension.clear();

    std::error_code ec;
    if (fs::is_symlink(file, ec) || !fs::is_regular_file(file, ec)) return false;
    const uintmax_t size = fs::file_size(file, ec);
    if (ec || size == 0 || size > kMaxFileBytes) return false;

    std::ifstream in(file, std::ios::binary);
    if (!in.is_open()) return false;
    std::vector<unsigned char> bytes((size_t)size);
    in.read(reinterpret_cast<char*>(bytes.data()), (std::streamsize)bytes.size());
    if ((size_t)in.gcount() != bytes.size()) return false;

    ImageHeader::Info info;
    if (!ImageHeader::Read(bytes.data(), bytes.size(), info)) return false;
    if (info.width < 1 || info.height < 1 || info.width > kMaxDimension || info.height > kMaxDimension) return false;

    outDecoderExtension = info.format == ImageHeader::Format::Png ? ".png" : ".jpg";
    outBytes = std::move(bytes);
    return true;
}
