// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "reach.h"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <utility>

#include "compare.h"

namespace rsmo {

namespace {

std::string lastPart(const std::string& path) { return path.substr(path.rfind('/') + 1); }

}  // namespace

std::string plainPath(const std::string& path) {
    std::vector<std::string> parts;
    std::istringstream text(path);
    for (std::string part; std::getline(text, part, '/');) {
        if (part == ".." && !parts.empty() && parts.back() != "..") parts.pop_back();
        else if (!part.empty() && part != ".") parts.push_back(part);
    }
    std::string all;
    for (const std::string& part : parts) all += (all.empty() ? "" : "/") + part;
    return all;
}

void addLine(FileLines& to, int number, const std::string& line) {
    size_t at = line.find_first_not_of(" \t");
    if (at == std::string::npos || line[at] != '#') return;
    at = line.find_first_not_of(" \t", at + 1);
    if (at == std::string::npos) return;
    const size_t end = std::min(line.find_first_not_of("abcdefghijklmnopqrstuvwxyz_", at), line.size());
    const std::string word = line.substr(at, end - at);
    if (word == "include" || word == "import" || word == "include_next") {
        const size_t open = line.find_first_of("<\"", end);
        const size_t close = open == std::string::npos ? open : line.find(line[open] == '<' ? '>' : '"', open + 1);
        if (close != std::string::npos && line.find_first_not_of(" \t", end) == open) to.includes.push_back(line.substr(open + 1, close - open - 1));
        return;
    }
    if (word != "if" && word != "ifdef" && word != "ifndef" && word != "elif" && word != "elifdef" && word != "elifndef") return;
    std::vector<std::string> names;
    std::string name;
    for (size_t i = end; i <= line.size(); ++i) {
        const char c = i < line.size() ? line[i] : ' ';
        if (c == '/' && i + 1 < line.size() && (line[i + 1] == '/' || line[i + 1] == '*')) break;
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '_') {
            name += c;
            continue;
        }
        if (!name.empty() && !std::isdigit(static_cast<unsigned char>(name[0])) && name != "defined") names.push_back(name);
        name.clear();
    }
    if (!names.empty()) to.asks.push_back({number, std::move(names)});
}

FileLines linesOf(const std::string& path, const std::string& text) {
    FileLines all;
    all.path = path;
    std::istringstream lines(text);
    int number = 1;
    for (std::string line; std::getline(lines, line); ++number) addLine(all, number, line);
    return all;
}

std::string templateOf(const std::string& path) {
    for (const std::string end : kTemplates) {
        if (!path.ends_with(end)) continue;
        const std::string written = path.substr(0, path.size() - end.size());
        const std::string last = written.substr(std::min(written.rfind('.'), written.size()));
        return last == ".h" || last == ".hpp" || last == ".hh" || last == ".hxx" ? written : std::string();
    }
    return {};
}

std::optional<Definition> definitionIn(const std::string& path, int number, const std::string& line) {
    const auto part = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; };
    const auto skip = [&](size_t i) { return std::min(line.find_first_not_of(" \t", i), line.size()); };
    const auto wordEnd = [&](size_t i) {
        while (i < line.size() && part(line[i])) ++i;
        return i;
    };
    size_t at = skip(0);
    if (at == line.size() || line[at] != '#') return std::nullopt;
    at = skip(at + 1);
    const std::string word = line.substr(at, wordEnd(at) - at);
    const bool written = !templateOf(path).empty();
    if (word != "define" && word != "undef" && !(written && (word == "cmakedefine" || word == "cmakedefine01" || word == "mesondefine"))) return std::nullopt;
    at = skip(at + word.size());
    Definition found{path, number, line.substr(at, wordEnd(at) - at), {}, word == "undef" && !written};
    if (found.name.empty()) return std::nullopt;
    for (size_t i = at + found.name.size(); i < line.size(); ++i) {
        if (line.compare(i, 2, "//") == 0) break;
        if (line.compare(i, 2, "/*") == 0) {
            const size_t close = line.find("*/", i + 2);
            if (close == std::string::npos) break;
            i = close + 1;
            continue;
        }
        if (line[i] != ' ' && line[i] != '\t' && line[i] != '\r') found.value += line[i];
        else if (!found.value.empty() && found.value.back() != ' ') found.value += ' ';
    }
    if (!found.value.empty() && found.value.back() == ' ') found.value.pop_back();
    return found;
}

std::vector<Definition> definitionsOf(const std::string& path, const std::string& text) {
    std::vector<Definition> all;
    std::istringstream lines(text);
    int number = 1;
    for (std::string line; std::getline(lines, line); ++number)
        if (auto found = definitionIn(path, number, line)) all.push_back(std::move(*found));
    return all;
}

std::string includeName(const std::string& directive) {
    const size_t a = directive.find(' ') + 1;  // after "#include " or "#import "
    if (directive.size() < a + 3 || (directive[a] != '<' && directive[a] != '"')) return {};
    const size_t b = directive.find(directive[a] == '<' ? '>' : '"', a + 1);
    if (b != directive.size() - 1) return {};
    std::string name = directive.substr(a + 1, b - a - 1);
    std::replace(name.begin(), name.end(), '\\', '/');  // Visual C++ takes both
    return name;
}

OpenPragmas::OpenPragmas(const std::vector<std::string>& paths, std::map<std::string, std::string> texts, PragmaMacros macros) : texts_(std::move(texts)), macros_(std::move(macros)) {
    if (!texts_.empty())
        for (const std::string& path : paths) named_[lastPart(path)].push_back(path);
}

const Leaves& OpenPragmas::leftBy(const std::string& path) {
    const auto [it, fresh] = known_.try_emplace(path);  // empty for now, for headers that include each other
    const auto text = texts_.find(path);
    if (!fresh || text == texts_.end()) return it->second;
    SourceFile file = readSource(path, text->second, macros_);
    if (const LeavingIncludes includes = of(file); !includes.empty()) file = readSource(path, text->second, macros_, includes);
    return it->second = std::move(file.leaves);
}

LeavingIncludes OpenPragmas::of(const SourceFile& file) {
    LeavingIncludes found;
    if (texts_.empty()) return found;
    const auto same = [](const Leaves& a, const Leaves& b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const auto& x, const auto& y) { return x.first == y.first && x.second.steps == y.second.steps; });
    };
    const std::string directory = file.path.substr(0, file.path.rfind('/') + 1);
    for (const std::string& line : includeLines(file)) {
        const std::string name = includeName(line);
        const auto some = named_.find(lastPart(name));
        if (name.empty() || some == named_.end()) continue;
        std::vector<std::string> meant;
        for (const std::string& path : some->second)
            if (canMean(name, path)) meant.push_back(path);
        const std::string beside = plainPath(directory + name);
        if (line.back() == '"' && std::find(some->second.begin(), some->second.end(), beside) != some->second.end()) meant = {beside};
        if (meant.empty() || std::none_of(meant.begin(), meant.end(), [&](const std::string& path) { return texts_.count(path) > 0; })) continue;
        const Leaves& first = leftBy(meant[0]);
        if (!first.empty() && std::all_of(meant.begin(), meant.end(), [&](const std::string& path) { return same(first, leftBy(path)); })) found[line] = first;
    }
    return found;
}

IncludeGraph::IncludeGraph(const std::vector<const FileLines*>& files) : files_(files), readers_(files.size()) {
    std::unordered_map<std::string, std::vector<size_t>> named;  // last part -> files
    for (size_t i = 0; i < files_.size(); ++i) {
        index_[files_[i]->path] = i;
        named[lastPart(files_[i]->path)].push_back(i);
    }
    std::unordered_map<std::string, std::vector<size_t>> known;  // for names that do not depend on the file with the line
    for (size_t i = 0; i < files_.size(); ++i) {
        const std::string directory = files_[i]->path.substr(0, files_[i]->path.rfind('/') + 1);
        for (const std::string& name : files_[i]->includes) {
            if (const auto beside = index_.find(plainPath(directory + name)); beside != index_.end()) {
                readers_[beside->second].push_back({i, true});
                continue;
            }
            const auto [it, fresh] = known.try_emplace(name);
            if (fresh) {
                std::string tail = plainPath(name);
                while (tail.rfind("../", 0) == 0) tail.erase(0, 3);
                if (const auto some = named.find(lastPart(tail)); some != named.end())
                    for (const size_t k : some->second)
                        if (canMean(tail, files_[k]->path)) it->second.push_back(k);
            }
            for (const size_t k : it->second) readers_[k].push_back({i, it->second.size() == 1});
        }
    }
}

std::vector<char> IncludeGraph::reading(const std::set<std::string>& paths, bool sure) const {
    std::vector<char> found(files_.size(), 0);
    std::vector<size_t> next;
    for (const std::string& path : paths)
        if (const auto it = index_.find(path); it != index_.end() && !std::exchange(found[it->second], 1)) next.push_back(it->second);
    while (!next.empty()) {
        const size_t i = next.back();
        next.pop_back();
        for (const Reader& reader : readers_[i])
            if ((reader.sure || !sure) && !std::exchange(found[reader.file], 1)) next.push_back(reader.file);
    }
    return found;
}

std::vector<char> IncludeGraph::readBy(const std::set<std::string>& paths) const {
    std::vector<std::vector<size_t>> reads(files_.size());
    for (size_t i = 0; i < files_.size(); ++i)
        for (const Reader& reader : readers_[i]) reads[reader.file].push_back(i);
    std::vector<char> found(files_.size(), 0);
    std::vector<size_t> next;
    for (const std::string& path : paths)
        if (const auto it = index_.find(path); it != index_.end() && !std::exchange(found[it->second], 1)) next.push_back(it->second);
    while (!next.empty()) {
        const size_t i = next.back();
        next.pop_back();
        for (const size_t k : reads[i])
            if (!std::exchange(found[k], 1)) next.push_back(k);
    }
    return found;
}

std::optional<size_t> IncludeGraph::find(const std::string& path) const {
    const auto it = index_.find(path);
    return it == index_.end() ? std::nullopt : std::optional(it->second);
}

bool IncludeGraph::isRoot(size_t file) const { return isMainFile(files_[file]->path) || readers_[file].empty(); }

}  // namespace rsmo
