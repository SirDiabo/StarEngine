#include "ConversionTemp.h"
#include <cstdio>
#include <random>

namespace fs = std::filesystem;

std::string ConversionTemp::CreateDirectory(const fs::path& root) {
    std::error_code ec;
    fs::create_directories(root, ec);
    if (!fs::is_directory(root, ec)) return "";

    static unsigned long long counter = 0;
    std::random_device device;
    for (int attempt = 0; attempt < 32; attempt++) {
        const unsigned long long ticks = (unsigned long long)std::chrono::steady_clock::now().time_since_epoch().count();
        const unsigned long long mixed = ((unsigned long long)device() << 32) ^ (unsigned long long)device() ^ ticks ^ (++counter * 0x9E3779B97F4A7C15ULL);
        char name[32];
        std::snprintf(name, sizeof(name), "import_%016llx", mixed);

        const fs::path dir = root / name;
        ec.clear();
        if (fs::create_directory(dir, ec) && !ec) {
            fs::permissions(dir, fs::perms::owner_all, ec);
            return dir.string();
        }
    }
    return "";
}

void ConversionTemp::PurgeStale(const fs::path& root, std::chrono::hours maxAge) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return;

    const auto now = fs::file_time_type::clock::now();
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code entryEc;
        if (it->is_symlink(entryEc) || !it->is_directory(entryEc)) continue;
        const auto written = fs::last_write_time(it->path(), entryEc);
        if (entryEc) continue;
        if (now - written > maxAge) fs::remove_all(it->path(), entryEc);
    }
}
