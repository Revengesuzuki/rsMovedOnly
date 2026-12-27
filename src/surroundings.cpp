// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "surroundings.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace rsmo {

namespace {

std::string lastPart(const std::string& path) { return path.substr(path.rfind('/') + 1); }

// Whether a file has an #include line with such a #pragma in force.
bool wraps(const SourceFile& f) {
    return std::any_of(f.pieces.begin(), f.pieces.end(), [](const Piece& p) { return !p.around.empty(); });
}

// The headers that lost a name which another file got, and those that got it. Only for these it matters who includes them.
std::set<std::string> exchanging(const std::vector<SourceFile>& before, const std::vector<SourceFile>& after) {
    std::map<std::string, std::pair<std::set<std::string>, std::set<std::string>>> files;  // kind and name -> the files on both sides
    for (const bool isNew : {false, true})
        for (const SourceFile& f : isNew ? after : before)
            for (const Piece& p : f.pieces) {
                if (p.name.empty() || p.kind == Kind::Include || p.kind == Kind::Define || p.kind == Kind::Directive) continue;
                auto& [was, now] = files[std::string(kindName(p.kind)) + " " + p.name.substr(p.name.rfind(':') + 1)];
                (isNew ? now : was).insert(f.path);
            }
    std::set<std::string> found;
    for (const auto& [name, sides] : files) {
        std::vector<std::string> gone, come;
        std::set_difference(sides.first.begin(), sides.first.end(), sides.second.begin(), sides.second.end(), std::back_inserter(gone));
        std::set_difference(sides.second.begin(), sides.second.end(), sides.first.begin(), sides.first.end(), std::back_inserter(come));
        if (gone.empty() || come.empty()) continue;
        for (const auto* some : {&gone, &come})
            for (const std::string& path : *some)
                if (!isMainFile(path)) found.insert(path);
    }
    return found;
}

// The lines of each file that decide what its headers get.
std::map<std::string, std::vector<std::string>> arrangement(const std::vector<SourceFile>& files) {
    std::map<std::string, std::vector<std::string>> all;
    for (const SourceFile& f : files) {
        std::vector<std::string>& lines = all[f.path];
        for (const Piece& p : f.pieces) {
            if (p.kind == Kind::Include || (p.kind == Kind::Directive && p.name.rfind("#pragma ", 0) == 0)) lines.push_back(p.name);
            lines.insert(lines.end(), p.pragmas.begin(), p.pragmas.end());
        }
        if (lines.empty()) all.erase(f.path);
    }
    return all;
}

}  // namespace

HeaderPragmas::HeaderPragmas(UnchangedFiles unchanged, const Files& before, const Files& after, PragmaMacros macros) : unchanged_(std::move(unchanged)), macros_(std::move(macros)) {
    std::unordered_set<std::string> names;
    for (const Files* files : {&before, &after})
        for (const SourceFile& f : *files) {
            changed_.insert(f.path);
            for (const std::string& line : includeLines(f)) names.insert(lastPart(includeName(line)));
        }
    if (unchanged_.partial) return;
    moving_ = exchanging(before, after);
    for (std::string& path : unchanged_.withPragmas(names))
        if (!changed_.count(path)) speaking_.insert(std::move(path));
    rearranged_ = arrangement(before) != arrangement(after);
    if (!rearranged_ && moving_.empty()) return;
    learnMacros(before, after);
    for (const Files* files : {&before, &after})
        for (const SourceFile& f : *files) either_ = either_ || !f.leaves.empty() || rsmo::wraps(f);
}

// PACK_BEGIN  #include "types.h"  PACK_END   in a file that did not change. The changed files may not use these macros themselves.
void HeaderPragmas::learnMacros(const Files& before, const Files& after) {
    load({speaking_.begin(), speaking_.end()});
    std::vector<const std::string*> texts;
    for (const std::string& path : speaking_) texts.push_back(&texts_[path]);
    for (const Files* files : {&after, &before})
        for (const SourceFile& f : *files) texts.push_back(&f.text);
    std::erase_if(texts, [](const std::string* text) { return text->find("_Pragma") == std::string::npos && text->find("__pragma") == std::string::npos; });
    std::set<std::string> words;
    for (const std::string* text : texts)
        for (const Definition& d : definitionsOf({}, *text))
            if (!d.undefines && !macros_.count(d.name) && maybePragma(d.name)) words.insert(d.name);
    if (words.empty()) return;
    PragmaMacros found;
    for (const std::string* text : texts) readPragmaMacros(*text, words, found);
    std::vector<std::string> names;
    for (const auto& [name, pragmas] : found) {
        std::string lines;
        for (const std::string& line : pragmas) lines += line + "\n";
        if (!readSource("x.h", lines).leaves.empty()) names.push_back(name);  // others only switch warnings
    }
    if (names.empty()) return;
    for (const std::string& name : names) macros_[name] = found[name];
    for (std::string& path : unchanged_.withWords(names))
        if (!changed_.count(path)) speaking_.insert(std::move(path));
}

bool HeaderPragmas::wraps(const std::string& path) {
    const auto [it, fresh] = wraps_.try_emplace(path);
    if (fresh) it->second = texts_[path].find("include") != std::string::npos && rsmo::wraps(readSource(path, texts_[path], macros_));
    return it->second;
}

void HeaderPragmas::load(const std::vector<std::string>& paths) {
    if (paths_.empty()) paths_ = unchanged_.paths();
    if (there_.empty()) there_.insert(paths_.begin(), paths_.end());
    std::vector<std::string> missing;
    for (const std::string& path : paths)
        if (!texts_.count(path) && !changed_.count(path) && there_.count(path)) missing.push_back(path);  // the graph also has x.h for x.h.in
    if (!missing.empty()) texts_.merge(unchanged_.texts(missing));
}

std::map<std::string, Entered> HeaderPragmas::apply(Files& files) {
    std::map<std::string, std::string> texts;
    std::set<std::string> open, own, headers, speaking;
    for (const SourceFile& f : files) {
        own.insert(f.path);
        if (moving_.count(f.path)) headers.insert(f.path);
        texts[f.path] = f.text;
        if (!f.leaves.empty()) open.insert(f.path);
        if (rsmo::wraps(f)) speaking.insert(f.path);
    }
    if (speaking_.empty() && open.empty() && speaking.empty() && !(rearranged_ && either_)) return {};
    if (unchanged_.partial) {
        OpenPragmas pragmas({own.begin(), own.end()}, std::move(texts), macros_);
        for (SourceFile& f : files)
            if (const LeavingIncludes includes = pragmas.of(f); !includes.empty()) f = readSource(f.path, f.text, macros_, includes);
        return {};
    }

    // The #include lines of all files cost the most, so first a look whether any header leaves something.
    const auto leaves = [&](const std::string& path) {
        const auto [it, fresh] = open_.try_emplace(path);
        if (fresh) it->second = !readSource(path, texts_[path], macros_).leaves.empty();
        return it->second;
    };
    if (open.empty()) {
        std::vector<std::string> some;
        std::copy_if(speaking_.begin(), speaking_.end(), std::back_inserter(some), [](const std::string& path) { return !isMainFile(path); });
        load(some);
        if (std::none_of(some.begin(), some.end(), leaves)) {
            if (headers.empty() && !rearranged_) return {};
            load({speaking_.begin(), speaking_.end()});
            if (speaking.empty() && !(rearranged_ && either_) && std::none_of(speaking_.begin(), speaking_.end(), [&](const std::string& path) { return wraps(path); })) return {};
        }
    }
    if (!lines_) lines_ = unchanged_.lines();
    std::vector<FileLines> changed;
    for (const SourceFile& f : files) changed.push_back(linesOf(f.path, f.text));
    std::vector<const FileLines*> all;
    for (const FileLines& f : changed) all.push_back(&f);
    for (const FileLines& f : *lines_)
        if (!changed_.count(f.path)) all.push_back(&f);
    const IncludeGraph graph(all);

    std::set<std::string> within;  // unchanged headers that nobody but changed files and other headers here includes
    if (rearranged_) {
        std::vector<char> ours(graph.size(), 0);
        for (const std::string& path : own)
            if (const auto i = graph.find(path)) ours[*i] = 1;
        const std::vector<char> reached = graph.readBy(own);
        for (bool more = true; std::exchange(more, false);)
            for (size_t i = 0; i < graph.size(); ++i) {
                if (!reached[i] || ours[i] || isMainFile(graph.file(i).path)) continue;
                const auto& readers = graph.readers(i);
                if (std::any_of(readers.begin(), readers.end(), [&](const IncludeGraph::Reader& reader) { return !ours[reader.file]; })) continue;
                ours[i] = 1;
                within.insert(graph.file(i).path);
                more = true;
            }
    }

    std::set<std::string> asking = headers;
    asking.insert(within.begin(), within.end());
    // above: who includes a header that code went to or came from, or that may have another state now. near: what these and the changed files include.
    const std::vector<char> above = graph.reading(asking, false), below = graph.readBy(own);
    std::set<std::string> start = own;
    for (size_t i = 0; i < graph.size(); ++i)
        if (above[i]) start.insert(graph.file(i).path);
    const std::vector<char> near = graph.readBy(start);
    std::vector<std::string> asked;
    for (const std::string& path : speaking_) {
        const auto i = graph.find(path);
        if (!i || near[*i]) asked.push_back(path);  // no name of a header, like pack.def
    }
    load(asked);
    for (const std::string& path : asked) {
        texts[path] = texts_[path];
        if (isMainFile(path)) continue;
        if (leaves(path)) open.insert(path);
    }
    std::vector<std::string> between;  // the files on the way from a header that leaves something
    if (!open.empty()) {
        const std::vector<char> affected = graph.reading(open, false);
        for (size_t i = 0; i < graph.size(); ++i) {
            const std::string& path = graph.file(i).path;
            if (!affected[i] || (!below[i] && !above[i]) || own.count(path)) continue;
            between.push_back(path);
            if (above[i]) speaking.insert(path);
        }
        for (const SourceFile& f : files)
            if (const auto i = graph.find(f.path); i && affected[*i]) speaking.insert(f.path);
    }
    load(between);
    for (const std::string& path : between) texts[path] = texts_[path];
    for (const std::string& path : asked)
        if (const auto i = graph.find(path); i && above[*i]) speaking.insert(path);

    std::vector<std::string> paths(own.begin(), own.end());
    std::copy_if(paths_.begin(), paths_.end(), std::back_inserter(paths), [&](const std::string& path) { return !changed_.count(path); });
    OpenPragmas pragmas(paths, texts, macros_);
    for (SourceFile& f : files)
        if (const LeavingIncludes includes = pragmas.of(f); !includes.empty()) f = readSource(f.path, f.text, macros_, includes);
    if (asking.empty()) return {};

    std::map<std::string, SourceFile> read;
    std::map<std::string, LeavingIncludes> leaving;
    EnteredPragmas entered(graph, speaking, [&](const std::string& path, const Entered& at) -> const SourceFile& {
        const auto [it, fresh] = read.try_emplace(path);
        if (fresh) leaving[path] = pragmas.of(path, includeLines(texts[path]));
        if (fresh || it->second.entered.all != at.all) it->second = readSource(path, texts[path], macros_, leaving[path], at);
        return it->second;
    });
    for (SourceFile& f : files) {
        if (!headers.count(f.path)) continue;
        const Entered at = entered.of(f.path);
        if (!at.all.empty() || !at.some.empty()) f = readSource(f.path, f.text, macros_, pragmas.of(f), at);
    }
    std::map<std::string, Entered> states;
    load({within.begin(), within.end()});
    for (const std::string& path : within) {
        states[path] = entered.of(path);
        leaving_[path] = pragmas.of(path, includeLines(texts_[path]));
    }
    return states;
}

SourceFile HeaderPragmas::read(const std::string& path, const std::string& text, Entered entered) const {
    const auto includes = leaving_.find(path);
    return readSource(path, text, macros_, includes == leaving_.end() ? LeavingIncludes() : includes->second, std::move(entered));
}

}  // namespace rsmo
