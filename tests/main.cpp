// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include <algorithm>
#include <iostream>
#include <set>
#include <utility>
#include <vector>

#include "surroundings.h"
#include "test.h"

namespace {
std::vector<std::pair<const char*, void (*)()>>& tests() {
    static std::vector<std::pair<const char*, void (*)()>> all;
    return all;
}
int failures = 0;
int checks = 0;
const char* current = "";
}  // namespace

Registered::Registered(const char* name, void (*run)()) { tests().emplace_back(name, run); }

void expect(bool ok, const char* what, const char* file, int line) {
    ++checks;
    if (ok) return;
    ++failures;
    std::cout << file << ":" << line << ": " << current << ": " << what << "\n";
}

bool mentions(const std::vector<rsmo::Finding>& list, const std::string& text) {
    for (const rsmo::Finding& x : list)
        if (x.title.find(text) != std::string::npos) return true;
    return false;
}

rsmo::Report check(const Files& before, const Files& after, bool onlyC, const Files& unchanged) {
    std::vector<rsmo::SourceFile> a, b;
    for (const auto& [path, text] : before)
        if (rsmo::templateOf(path).empty()) a.push_back(rsmo::readSource(path, text));
    for (const auto& [path, text] : after)
        if (rsmo::templateOf(path).empty()) b.push_back(rsmo::readSource(path, text));
    std::set<std::string> words;
    for (const auto* files : {&a, &b})
        for (const rsmo::SourceFile& f : *files) rsmo::maybePragmas(f, words);
    rsmo::PragmaMacros macros;
    for (const Files* files : {&after, &before, &unchanged})
        for (const auto& [path, text] : *files) rsmo::readPragmaMacros(text, words, macros);
    if (!macros.empty())
        for (auto* files : {&a, &b})
            for (rsmo::SourceFile& f : *files) f = rsmo::readSource(f.path, f.text, macros);
    rsmo::UnchangedFiles others;
    others.partial = unchanged.count("partial clone") > 0;
    others.paths = [&] {
        std::vector<std::string> paths;
        for (const auto& [path, text] : unchanged) paths.push_back(path);
        return paths;
    };
    others.lines = [&] {
        std::vector<rsmo::FileLines> lines;
        for (const auto& [path, text] : unchanged) {
            const std::string written = rsmo::templateOf(path);
            lines.push_back(written.empty() ? rsmo::linesOf(path, text) : rsmo::FileLines{written, {}, {}});
        }
        return lines;
    };
    others.withPragmas = [&](const std::unordered_set<std::string>&) {
        std::vector<std::string> paths;
        for (const auto& [path, text] : unchanged)
            for (size_t at = text.find("ragma"); at != std::string::npos; at = text.find("ragma", at + 1))
                if (text.compare(at, 10, "ragma once") != 0 && (paths.empty() || paths.back() != path)) paths.push_back(path);  // git grep does not find it either
        for (const auto& [path, text] : unchanged)
            if (text.find("pshpack") != std::string::npos) paths.push_back(path);
        return paths;
    };
    others.texts = [&](const std::vector<std::string>& paths) {
        std::map<std::string, std::string> texts;
        for (const std::string& path : paths) texts[path] = unchanged.at(path);
        return texts;
    };
    others.withWords = [&](const std::vector<std::string>& asked) {
        std::vector<std::string> paths;
        for (const auto& [path, text] : unchanged)
            if (std::any_of(asked.begin(), asked.end(), [&](const std::string& word) { return text.find(word) != std::string::npos; })) paths.push_back(path);
        return paths;
    };
    rsmo::HeaderPragmas headers(others, a, b, macros);
    // Some unchanged files stand in the repository besides the files of the test, and one line is known from an unchanged file.
    rsmo::Repository repository;
    repository.enteredBefore = headers.apply(a);
    repository.enteredAfter = headers.apply(b);
    repository.readUnder = [&](const std::string& path, const std::string& text, rsmo::Entered from) { return headers.read(path, text, std::move(from)); };
    repository.files = [&](const std::string& name) {
        std::vector<std::string> found;
        std::vector<std::string> all = {"present.h", "other.h", "one/twin.h", "two/twin.h", "proto/new/x.proto", "proto/new/y.mojom", "qapi/dump.json", "forms/window.ui"};
        for (const Files* files : {&after, &unchanged})
            for (const auto& [path, text] : *files) all.push_back(path);
        for (const std::string& path : all)
            if (rsmo::canMean(name, path)) found.push_back(path);
        return found;
    };
    repository.includedBefore = [](const std::string& directive) -> std::optional<bool> {
        if (directive == "#include <outside/unknown.h>") return std::nullopt;
        return directive == "#include <outside/known.h>" || directive == "@import Known;" || directive == "@import Known.Part;";
    };
    repository.libraryBefore = [](const std::string& library) { return library == "library/"; };
    repository.ownDirectory = [](const std::string& directory) { return directory == "library/own/"; };
    repository.hasCpp = [&] { return !onlyC; };
    repository.withWords = [&](const std::vector<std::string>& asked) -> std::optional<std::vector<rsmo::UnchangedFile>> {
        std::vector<rsmo::UnchangedFile> found;
        for (const auto& [path, text] : unchanged) {
            if (path == "partial clone") return std::nullopt;
            const bool has = std::any_of(asked.begin(), asked.end(), [&](const std::string& word) { return text.find(word) != std::string::npos; });
            if (has) found.push_back({path, text, !path.ends_with(".S")});
        }
        return found;
    };
    repository.directives = [&]() -> std::optional<std::vector<rsmo::FileLines>> {
        if (unchanged.count("partial clone")) return std::nullopt;
        std::vector<rsmo::FileLines> all;
        for (const Files* files : {&after, &unchanged})
            for (const auto& [path, text] : *files) {
                const std::string written = rsmo::templateOf(path);
                all.push_back(written.empty() ? rsmo::linesOf(path, text) : rsmo::FileLines{written, {}, {}});
            }
        return all;
    };
    for (const Files* files : {&before, &after})
        for (const auto& [path, text] : *files) {
            if (rsmo::templateOf(path).empty() || (files == &after && before.count(path))) continue;
            repository.templates.push_back({path, files == &before ? std::optional(text) : std::nullopt});
        }
    repository.definitions = [&](const std::vector<std::string>& names) {
        std::vector<rsmo::Definition> all;
        for (const Files* files : {&after, &unchanged})
            for (const auto& [path, text] : *files)
                for (rsmo::Definition& d : rsmo::definitionsOf(path, text))
                    if (std::find(names.begin(), names.end(), d.name) != names.end()) all.push_back(std::move(d));
        return all;
    };
    repository.text = [&](const std::string& path) { return after.count(path) ? after.at(path) : unchanged.count(path) ? unchanged.at(path) : std::string(); };
    repository.texts = [&](const std::vector<std::string>& paths) {
        std::map<std::string, std::string> texts;
        for (const std::string& path : paths) texts[path] = repository.text(path);
        return texts;
    };
    return rsmo::compare(a, b, repository);
}

int main() {
    for (const auto& [name, run] : tests()) {
        current = name;
        run();
    }
    std::cout << tests().size() << " tests, " << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
