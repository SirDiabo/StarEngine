#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace ModuleThumbnail {

const size_t kMaxFileBytes = 512 * 1024;
const int kMaxDimension = 512;

std::string FindInFolder(const std::filesystem::path& moduleDir);

bool Load(const std::filesystem::path& file, std::vector<unsigned char>& outBytes, std::string& outDecoderExtension);

}
