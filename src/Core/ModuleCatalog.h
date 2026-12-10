#pragma once
#include <string>
#include <vector>

struct CatalogEntry {
    std::string name;
    std::string repository;
    std::string version;
    std::string tag;
    std::string minEngine;
    std::string category;
    std::string description;
    std::string thumb;
    bool engineModule = false;
};

namespace ModuleCatalog {

const int kFormatVersion = 1;
const size_t kMaxCatalogBytes = 512 * 1024;
const size_t kMaxEntries = 500;

bool IsValidRepoId(const std::string& ownerRepo);

bool IsValidTag(const std::string& tag);

bool IsValidThumbFileName(const std::string& fileName);

struct ParseResult {
    std::vector<CatalogEntry> entries;
    size_t skipped = 0;
    std::string error;
};

bool Parse(const std::string& text, ParseResult& out);

bool IsCompatible(const CatalogEntry& entry, const std::string& engineVersion);

}
