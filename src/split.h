// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <map>
#include <optional>
#include <string>
#include <vector>

#include "compare.h"
#include "git.h"

namespace rsmo {

// Looks for a state between the old and the new side of a change: the code is where the new side has it, and is still written like the
// old side has it. This class only proposes such a state. Whether it is a pure move is for compare to say, and repair takes
// that answer and gives up the moves that did not work. When all are given up, the state is the old side.
class MoveSplit {
public:
    // whole: the answer for the whole change
    MoveSplit(const std::vector<ChangedFile>& files, const Report& whole);

    MoveSplit(const MoveSplit&) = delete;  // the blocks point into the files
    MoveSplit& operator=(const MoveSplit&) = delete;

    // Whether some code still goes to another file.
    bool moves() const;

    // The changed files as they are in the middle. Nothing for a file that is not there.
    std::map<std::string, std::optional<std::string>> middle();

    // Takes the answer for the last middle. False when nothing is left that could be done about it.
    bool repair(const Report& answer);

private:
    static constexpr int kNone = -1;

    // Lines [first, last], counted from 1.
    struct Lines {
        int first = 0, last = -1;
        bool empty() const { return last < first; }
    };

    // One piece with the comment above it, or several that share a line. A class has its head and its end, and its members are blocks of their own.
    struct Block {
        int file = 0;
        std::vector<const Piece*> pieces;
        Lines head, tail;       // tail is empty when the block is in one part
        int codeLine = 0;       // the first line without the comment
        int parent = kNone;     // the class around it
        std::string surroundings;  // namespaces, classes and #if lines around it
        Ids ids;
        int partner = kNone;    // on the other side
        int last() const { return tail.empty() ? head.last : tail.last; }
    };

    struct File {
        std::string path;
        SourceFile source;
        std::vector<std::string> lines;  // with their line ends
        std::vector<int> owner;          // line -> block
        std::vector<int> blocks;         // in their order
        bool readable = false;
    };

    struct Side {
        std::vector<File> files;
        std::vector<Block> blocks;
        std::map<std::string, int> byPath;
        int blockAt(const Place& place) const;
    };

    // How a block of the new side is written in the middle.
    enum class Written {
        New,      // like on the new side
        Old,      // like on the old side
        OldBody,  // the new head with the old body
        Nowhere
    };

    struct Chunk {
        std::string text;
        bool isNew = false;  // block is one of the new side
        int block = kNone;
        bool end = false;    // the last part of its block
    };
    using Chunks = std::vector<Chunk>;

    static void read(Side& side, int file);
    static bool isCode(const Block& b);
    static std::string nameOf(const Block& b);
    static std::string packed(const std::string& text);
    void pairUp(const Report& whole);
    void pair(int oldBlock, int newBlock);
    bool wentAway(int oldBlock) const;  // to another file
    bool stays(int oldBlock) const;
    bool isReshaped(int newBlock) const;
    bool isMove(int newBlock) const;
    bool isWanted(int newFile) const;
    void findBasis();
    bool speaksOfMoved(const Block& b, const Side& side) const;
    void choose(const Report& whole);

    static std::string textOf(const Side& side, const Block& b, const Lines& lines);
    static std::string indentAt(const Side& side, const Block& b);
    std::string written(int newBlock, bool tail) const;
    bool isWholeClass(int newBlock) const;
    std::string withOldBody(const Block& was, const Block& now) const;
    Chunks fromNew(int file, int first, int last) const;
    bool insert(Chunks& into, Chunks what, const Side& side, int block) const;
    void insertGone(Chunks& into, int file) const;
    Chunks fromOld(int oldFile, int newFile, std::vector<int>& homeless) const;

    void followMoves();
    static void trim(Chunks& chunks);

    void giveUp(int newBlock);
    bool worsen(int newBlock);
    bool freeze(const std::string& path);

    Side old_, new_;
    std::vector<Written> how_;      // for each block of the new side
    std::vector<bool> dropped_;     // blocks of the old side that may be missing in the middle, like an #include
    std::vector<bool> needed_;      // blocks of the old side that a file must stay for
    std::vector<int> basis_;        // file of the new side -> the file of the old side whose text it starts from
    std::map<std::string, Chunks> made_;
    int rounds_ = 0;
};

}  // namespace rsmo
