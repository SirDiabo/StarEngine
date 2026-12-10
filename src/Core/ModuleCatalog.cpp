#include "ModuleCatalog.h"
#include "ModuleManifest.h"
#include "ModuleVersion.h"
#include <set>

namespace {

bool IsRepoPartChar(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-';
}

bool IsValidRepoPart(const std::string& part) {
    if (part.empty() || part.size() > 100) return false;
    if (part[0] == '-' || part[0] == '.') return false;
    if (part.find("..") != std::string::npos) return false;
    for (char c : part) {
        if (!IsRepoPartChar(c)) return false;
    }
    return true;
}

std::string CleanText(const std::string& value, size_t maxBytes) {
    std::string out;
    for (char c : value) {
        if ((unsigned char)c < 0x20 || c == 0x7F) continue;
        out += c;
        if (out.size() >= maxBytes) break;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    size_t first = 0;
    while (first < out.size() && out[first] == ' ') first++;
    return out.substr(first);
}

std::string Trim(const std::string& value) {
    size_t first = 0;
    size_t last = value.size();
    while (first < last && (value[first] == ' ' || value[first] == '\t')) first++;
    while (last > first && (value[last - 1] == ' ' || value[last - 1] == '\t')) last--;
    return value.substr(first, last - first);
}

}

bool ModuleCatalog::IsValidRepoId(const std::string& ownerRepo) {
    const size_t slash = ownerRepo.find('/');
    if (slash == std::string::npos) return false;
    if (ownerRepo.find('/', slash + 1) != std::string::npos) return false;
    return IsValidRepoPart(ownerRepo.substr(0, slash)) && IsValidRepoPart(ownerRepo.substr(slash + 1));
}

bool ModuleCatalog::IsValidThumbFileName(const std::string& fileName) {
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

bool ModuleCatalog::IsValidTag(const std::string& tag) {
    if (tag.empty() || tag.size() > 64) return false;
    const char first = tag[0];
    const bool firstOk = (first >= 'A' && first <= 'Z') || (first >= 'a' && first <= 'z') || (first >= '0' && first <= '9');
    if (!firstOk) return false;
    if (tag.find("..") != std::string::npos) return false;
    for (char c : tag) {
        const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' || c == '+';
        if (!ok) return false;
    }
    return true;
}

bool ModuleCatalog::Parse(const std::string& text, ParseResult& out) {
    out = ParseResult();
    if (text.size() > kMaxCatalogBytes) {
        out.error = "The module catalog is too large.";
        return false;
    }

    CatalogEntry current;
    bool hasContent = false;
    std::set<std::string> seenNames;
    bool failed = false;

    auto flush = [&]() {
        if (!hasContent) return;
        hasContent = false;
        CatalogEntry entry = current;
        current = CatalogEntry();

        const bool valid = ModuleManifest::IsValidName(entry.name)
            && IsValidRepoId(entry.repository)
            && !entry.version.empty();
        if (!valid) {
            out.skipped++;
            return;
        }
        ModuleVersion parsed;
        if (!ModuleVersionUtil::Parse(entry.version, parsed)) {
            out.skipped++;
            return;
        }
        if (entry.tag.empty()) entry.tag = "v" + entry.version;
        if (!IsValidTag(entry.tag)) {
            out.skipped++;
            return;
        }
        if (!entry.minEngine.empty() && !ModuleVersionUtil::Parse(entry.minEngine, parsed)) {
            out.skipped++;
            return;
        }
        if (!entry.thumb.empty() && !IsValidThumbFileName(entry.thumb)) entry.thumb.clear();
        if (entry.category.empty()) entry.category = "Other";
        if (!seenNames.insert(entry.name).second) {
            out.skipped++;
            return;
        }
        if (out.entries.size() >= kMaxEntries) {
            out.skipped++;
            return;
        }
        out.entries.push_back(entry);
    };

    size_t position = 0;
    while (position <= text.size() && !failed) {
        size_t newline = text.find('\n', position);
        if (newline == std::string::npos) newline = text.size();
        std::string line = text.substr(position, newline - position);
        position = newline + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();

        if (Trim(line).empty()) {
            flush();
            if (newline >= text.size()) break;
            continue;
        }
        if (line[0] == '#') continue;

        const size_t separator = line.find('=');
        if (separator == std::string::npos) continue;
        const std::string key = Trim(line.substr(0, separator));
        const std::string value = Trim(line.substr(separator + 1));

        if (key == "format") {
            ModuleVersion parsed;
            if (!ModuleVersionUtil::Parse(value, parsed) || parsed.numbers.empty() || parsed.numbers[0] > (unsigned long)kFormatVersion) {
                out.error = "The module catalog uses a newer format than this editor understands. Update StarEngine to browse it.";
                failed = true;
            }
            continue;
        }

        hasContent = true;
        if (key == "name") current.name = value;
        else if (key == "repository") current.repository = value;
        else if (key == "version") current.version = value;
        else if (key == "tag") current.tag = value;
        else if (key == "minEngine") current.minEngine = value;
        else if (key == "category") current.category = CleanText(value, 32);
        else if (key == "description") current.description = CleanText(value, 300);
        else if (key == "thumb") current.thumb = value;
        else if (key == "engineModule") current.engineModule = (value == "true");
    }
    if (failed) {
        out.entries.clear();
        return false;
    }
    flush();

    if (out.entries.empty()) {
        out.error = "The module catalog has no usable entries.";
        return false;
    }
    return true;
}

bool ModuleCatalog::IsCompatible(const CatalogEntry& entry, const std::string& engineVersion) {
    if (entry.minEngine.empty() || engineVersion.empty()) return true;
    ModuleVersion probe;
    if (!ModuleVersionUtil::Parse(engineVersion, probe)) return true;
    return ModuleVersionUtil::IsAtLeast(engineVersion, entry.minEngine);
}
