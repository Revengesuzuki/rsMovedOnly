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

// a/b/../c.h   is   a/c.h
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

std::string lastPart(const std::string& path) { return path.substr(path.rfind('/') + 1); }

}  // namespace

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

std::optional<size_t> IncludeGraph::find(const std::string& path) const {
    const auto it = index_.find(path);
    return it == index_.end() ? std::nullopt : std::optional(it->second);
}

bool IncludeGraph::isRoot(size_t file) const { return isMainFile(files_[file]->path) || readers_[file].empty(); }

}  // namespace rsmo
