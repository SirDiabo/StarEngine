#include "AssetReferences.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace AssetReferences {

namespace {

bool IsReferenceFile(const fs::path& path) {
    const std::string extension = path.extension().string();
    for (const char* known : { ".staractor", ".staranim", ".starasset", ".starmap", ".starmat", ".starsound", ".startex",
                               ".startheme", ".starwidget", ".starseq" }) {
        if (extension == known) return true;
    }
    return false;
}

bool Opens(const std::string& text, size_t at) {
    return at == 0 || std::string("=\"'|,;([{\t:\r\n").find(text[at - 1]) != std::string::npos;
}

bool Closes(const std::string& text, size_t at) {
    return at >= text.size() || std::string("\"'|,;)]}#\t\r\n\\").find(text[at]) != std::string::npos;
}

bool ReadText(const fs::path& path, std::string& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::stringstream buffer;
    buffer << in.rdbuf();
    out = buffer.str();
    return out.find('\0') == std::string::npos;
}

std::string Relative(const fs::path& root, const fs::path& full) {
    const std::string relative = full.lexically_normal().lexically_relative(root.lexically_normal()).generic_string();
    return relative.rfind("..", 0) == 0 || relative == "." ? std::string() : relative;
}

std::vector<fs::path> ReferenceFiles(const std::string& contentRoot) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(contentRoot, fs::directory_options::skip_permission_denied, ec), end;
         !ec && it != end; it.increment(ec)) {
        std::error_code typeError;
        if (it->is_regular_file(typeError) && IsReferenceFile(it->path())) files.push_back(it->path());
    }
    return files;
}

bool IsIdentifier(const std::string& name) {
    if (name.empty() || isdigit((unsigned char)name[0])) return false;
    return std::all_of(name.begin(), name.end(), [](unsigned char c) { return isalnum(c) || c == '_'; });
}

bool UniqueClassName(const std::vector<fs::path>& files, const fs::path& self, const std::string& name) {
    return std::none_of(files.begin(), files.end(), [&](const fs::path& file) {
        return file != self && file.extension() == ".staractor" && file.stem().string() == name;
    });
}

}

bool ReplacePath(std::string& text, const std::string& from, const std::string& to, bool folder) {
    if (from.empty() || from == to) return false;
    bool changed = false;
    for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at)) {
        const size_t end = at + from.size();
        const bool follows = folder ? (end < text.size() && (text[end] == '/' || text[end] == '\\')) || Closes(text, end)
                                    : Closes(text, end);
        if (!Opens(text, at) || !follows) {
            at = end;
            continue;
        }
        text.replace(at, from.size(), to);
        at += to.size();
        changed = true;
    }
    return changed;
}

bool ReplaceScriptType(std::string& text, const std::string& from, const std::string& to) {
    if (!IsIdentifier(from) || !IsIdentifier(to) || from == to || text.find(from) == std::string::npos) return false;
    const std::regex declared("(\\bvar\\s+\\w+\\s*:\\s*|[(,]\\s*\\w+\\s*:\\s*|->\\s*|\\bArray\\[\\s*)" + from + "\\b");
    const std::string replaced = std::regex_replace(text, declared, "$01" + to);
    if (replaced == text) return false;
    text = replaced;
    return true;
}

bool ReplaceActorNames(std::string& text, const std::vector<std::pair<std::string, std::string>>& renames) {
    const std::string original = text;
    const auto marker = [](size_t i) { return std::string("\x01") + std::to_string(i) + "\x01"; };
    for (size_t i = 0; i < renames.size(); i++) {
        const std::string& from = renames[i].first;
        if (!IsIdentifier(from)) continue;
        const std::regex used("(get_level_actor\\(\\s*[\"']|\\bevent\\s+|Pin\\.(?:Actor|Component)=)" + from + "(?![A-Za-z0-9_])");
        text = std::regex_replace(text, used, "$01" + marker(i));
    }
    for (size_t i = 0; i < renames.size(); i++) {
        const std::string mark = marker(i);
        for (size_t at = text.find(mark); at != std::string::npos; at = text.find(mark)) text.replace(at, mark.size(), renames[i].second);
    }
    return text != original;
}

std::vector<std::string> FindUsers(const std::string& contentRoot, const std::string& target) {
    std::vector<std::string> users;
    const std::string relative = Relative(contentRoot, target);
    if (relative.empty()) return users;
    std::error_code ec;
    const bool folder = fs::is_directory(target, ec);
    for (const fs::path& file : ReferenceFiles(contentRoot)) {
        const std::string name = Relative(contentRoot, file);
        if (name == relative || (folder && name.rfind(relative + "/", 0) == 0)) continue;
        std::string text;
        if (!ReadText(file, text)) continue;
        if (ReplacePath(text, relative, relative + "?", folder)
            || ReplacePath(text, fs::path(target).generic_string(), "?", folder)) users.push_back(name);
    }
    return users;
}

std::vector<std::string> Relocate(const std::string& contentRoot, const std::string& from, const std::string& to) {
    std::vector<std::string> rewritten;
    const std::string oldRelative = Relative(contentRoot, from);
    const std::string newRelative = Relative(contentRoot, to);
    if (oldRelative.empty() || newRelative.empty()) return rewritten;

    std::error_code ec;
    const bool folder = fs::is_directory(to, ec);
    const std::vector<fs::path> files = ReferenceFiles(contentRoot);
    const std::string oldName = fs::path(from).stem().string();
    const std::string newName = fs::path(to).stem().string();
    const bool classRenamed = !folder && fs::path(to).extension() == ".staractor" && oldName != newName
        && UniqueClassName(files, fs::path(to), oldName);

    for (const fs::path& file : files) {
        std::string text;
        if (!ReadText(file, text)) continue;
        bool changed = ReplacePath(text, oldRelative, newRelative, folder);
        changed |= ReplacePath(text, fs::path(from).generic_string(), fs::path(to).generic_string(), folder);
        if (classRenamed) changed |= ReplaceScriptType(text, oldName, newName);
        if (!changed) continue;
        std::ofstream out(file, std::ios::binary | std::ios::trunc);
        out << text;
        if (out) rewritten.push_back(file.string());
    }
    return rewritten;
}

}
