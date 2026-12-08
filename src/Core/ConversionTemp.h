#pragma once
#include <chrono>
#include <filesystem>
#include <string>

namespace ConversionTemp {

std::string CreateDirectory(const std::filesystem::path& root);

void PurgeStale(const std::filesystem::path& root, std::chrono::hours maxAge);

}
