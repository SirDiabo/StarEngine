#pragma once
#include <cstddef>
#include <string>

namespace GameVersion {

constexpr size_t kMaxBytes = 32;
constexpr const char* kDefault = "1.0.0";

bool IsValid(const std::string& version);

}
