// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "align.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <unordered_map>
#include <utility>

namespace rsmo {

namespace {

constexpr size_t kLargest = 25'000'000;  // cells in the alignment table
constexpr size_t kToken = 100;           // cells that take as long as one token in a table of grams
constexpr size_t kGram = 5;              // tokens in a row that count as the same code
constexpr size_t kSmallestPart = 12;     // shorter bodies fit everywhere

std::uint64_t gramAt(const Ids& ids, size_t i) {
    std::uint64_t h = 1469598103934665603ull;
    for (size_t k = 0; k < kGram; ++k) h = (h ^ static_cast<std::uint64_t>(ids[i + k])) * 1099511628211ull;
    return h;
}

Ids range(const Ids& ids, size_t from, size_t to) {
    return Ids(ids.begin() + static_cast<std::ptrdiff_t>(from), ids.begin() + static_cast<std::ptrdiff_t>(to));
}

// Rows of tokens that stand exactly once in each list, in the same order in both. They cut a long pair of lists into short ones.
std::vector<std::pair<size_t, size_t>> anchors(const Ids& a, const Ids& b) {
    struct Seen {
        size_t inA = 0, inB = 0, i = 0, j = 0;
    };
    std::unordered_map<std::uint64_t, Seen> seen;
    for (size_t i = 0; i + kGram <= a.size(); ++i) {
        Seen& s = seen[gramAt(a, i)];
        ++s.inA, s.i = i;
    }
    for (size_t j = 0; j + kGram <= b.size(); ++j) {
        Seen& s = seen[gramAt(b, j)];
        ++s.inB, s.j = j;
    }
    std::vector<std::pair<size_t, size_t>> pairs;
    for (const auto& [gram, s] : seen)
        if (s.inA == 1 && s.inB == 1 && a[s.i] == b[s.j]) pairs.push_back({s.i, s.j});
    std::sort(pairs.begin(), pairs.end());
    // the longest row of pairs that rises on both sides
    std::vector<size_t> ends, before(pairs.size());
    for (size_t k = 0; k < pairs.size(); ++k) {
        const auto at = std::lower_bound(ends.begin(), ends.end(), pairs[k].second, [&](size_t e, size_t j) { return pairs[e].second < j; });
        before[k] = at == ends.begin() ? k : *std::prev(at);
        if (at == ends.end()) ends.push_back(k);
        else *at = k;
    }
    std::vector<std::pair<size_t, size_t>> row;
    for (size_t k = ends.empty() ? 0 : ends.back(); !ends.empty(); k = before[k]) {
        row.push_back(pairs[k]);
        if (before[k] == k) break;
    }
    std::reverse(row.begin(), row.end());
    return row;
}

}  // namespace

std::vector<Run> differences(const Ids& a, const Ids& b, size_t* work) {
    size_t head = 0;
    while (head < a.size() && head < b.size() && a[head] == b[head]) ++head;
    size_t tail = 0;
    while (tail < a.size() - head && tail < b.size() - head && a[a.size() - 1 - tail] == b[b.size() - 1 - tail]) ++tail;
    const size_t n = a.size() - head - tail;
    const size_t m = b.size() - head - tail;
    std::vector<Run> runs;
    if (n == 0 && m == 0) return runs;
    if (n > 0 && m > 0 && n * m > kLargest) {
        if (work) *work += (n + m) * kToken;
        const Ids x = range(a, head, head + n), y = range(b, head, head + m);
        size_t i = 0, j = 0;
        const auto add = [&](size_t toA, size_t toB) {
            for (const Run& r : differences(range(x, i, toA), range(y, j, toB), work)) runs.push_back({head + i + r.a0, head + i + r.a1, head + j + r.b0, head + j + r.b1});
        };
        const auto row = anchors(x, y);
        for (const auto& [atA, atB] : row) {
            add(atA, atB);
            i = atA + 1, j = atB + 1;
        }
        if (!row.empty()) {
            add(n, m);
            return runs;
        }
    }
    if (n == 0 || m == 0 || n * m > kLargest) {
        runs.push_back({head, head + n, head, head + m});
        return runs;
    }
    if (work) *work += n * m;
    static thread_local std::vector<int> table;  // kept, because a big one takes as long to get from the system as to fill
    if (table.size() < (n + 1) * (m + 1)) table.resize((n + 1) * (m + 1));
    auto cell = [&](size_t i, size_t j) -> int& { return table[i * (m + 1) + j]; };
    for (size_t i = 0; i <= n; ++i) cell(i, m) = 0;
    for (size_t j = 0; j <= m; ++j) cell(n, j) = 0;
    for (size_t i = n; i-- > 0;)
        for (size_t j = m; j-- > 0;)
            cell(i, j) = a[head + i] == b[head + j] ? cell(i + 1, j + 1) + 1 : std::max(cell(i + 1, j), cell(i, j + 1));
    size_t i = 0, j = 0, i0 = 0, j0 = 0;
    auto flush = [&] {
        if (i > i0 || j > j0) runs.push_back({head + i0, head + i, head + j0, head + j});
    };
    while (i < n || j < m) {
        if (i < n && j < m && a[head + i] == b[head + j]) {
            flush();
            ++i, ++j;
            i0 = i, j0 = j;
        } else if (j >= m || (i < n && cell(i + 1, j) >= cell(i, j + 1))) {
            ++i;
        } else {
            ++j;
        }
    }
    flush();
    return runs;
}

std::vector<Run> tidy(std::vector<Run> runs) {
    std::vector<Run> out;
    for (const Run& r : runs) {
        if (!out.empty()) {
            Run& p = out.back();
            const size_t between = r.a0 - p.a1;
            const size_t around = std::min((p.a1 - p.a0) + (p.b1 - p.b0), (r.a1 - r.a0) + (r.b1 - r.b0));
            if (between < 3 && around > between) {
                p.a1 = r.a1, p.b1 = r.b1;
                continue;
            }
        }
        out.push_back(r);
    }
    return out;
}

size_t runTokens(const std::vector<Run>& runs) {
    size_t all = 0;
    for (const Run& r : runs) all += (r.a1 - r.a0) + (r.b1 - r.b0);
    return all;
}

// How many places in the big list have to start like some place in the small one.
static size_t wantedHits(const Ids& small) { return std::max<size_t>(4, (small.size() - kGram + 1) * 3 / 10); }

void PartIndex::add(int name, const Ids& small) {
    if (small.size() < kSmallestPart) return;
    for (size_t j = 0; j + kGram <= small.size(); ++j) {
        std::vector<size_t>& some = grams_[gramAt(small, j)];
        if (some.empty() || some.back() != smalls_.size()) some.push_back(smalls_.size());
    }
    smalls_.push_back({name, wantedHits(small)});
}

std::vector<int> PartIndex::candidates(const Ids& big) const {
    std::vector<size_t> hits(smalls_.size(), 0);
    for (size_t i = 0; !smalls_.empty() && i + kGram <= big.size(); ++i)
        if (const auto some = grams_.find(gramAt(big, i)); some != grams_.end())
            for (const size_t k : some->second) ++hits[k];
    std::vector<int> found;
    for (size_t k = 0; k < smalls_.size(); ++k)
        if (hits[k] >= smalls_[k].wanted) found.push_back(smalls_[k].name);
    return found;
}

Part findPart(const Ids& big, const Ids& small, size_t* work) {
    Part part;
    if (work) *work += (big.size() + small.size()) * kToken;
    if (small.size() < kSmallestPart || big.size() < kGram) return part;

    std::unordered_map<std::uint64_t, int> grams;
    for (size_t j = 0; j + kGram <= small.size(); ++j) ++grams[gramAt(small, j)];
    std::vector<size_t> hits;
    for (size_t i = 0; i + kGram <= big.size(); ++i)
        if (grams.count(gramAt(big, i))) hits.push_back(i);
    const size_t wanted = wantedHits(small);
    if (hits.size() < wanted) return part;

    // the stretch of the big list, not much longer than the small one, with the most hits
    const size_t width = small.size() * 3 / 2 + 20;
    size_t best = 0, bestCount = 0;
    for (size_t i = 0, k = 0; i < hits.size(); ++i) {
        while (k < hits.size() && hits[k] < hits[i] + width) ++k;
        if (k - i > bestCount) bestCount = k - i, best = i;
    }
    if (bestCount < wanted) return part;
    const size_t slack = 15;
    size_t from = hits[best] > slack ? hits[best] - slack : 0;
    size_t to = std::min(big.size(), hits[best + bestCount - 1] + kGram + slack);

    // Cut the slack back. A few equal tokens far away from the rest are chance, not a beginning.
    std::vector<Run> runs = differences(range(big, from, to), small, work);
    const size_t length = to - from;
    struct Block {
        size_t a = 0, b = 0, n = 0;
    };
    std::vector<Block> blocks;
    size_t a = 0, b = 0;
    for (const Run& r : runs) {
        if (r.a0 > a) blocks.push_back({a, b, r.a0 - a});
        a = r.a1, b = r.b1;
    }
    if (length > a) blocks.push_back({a, b, length - a});
    if (blocks.empty()) return part;
    const size_t solid = std::min<size_t>(8, std::max<size_t>(3, small.size() / 4));
    const auto isSolid = [&](const Block& x) { return x.n >= solid; };
    size_t lo = static_cast<size_t>(std::find_if(blocks.begin(), blocks.end(), isSolid) - blocks.begin());
    if (lo == blocks.size()) return part;
    size_t hi = static_cast<size_t>(blocks.rend() - std::find_if(blocks.rbegin(), blocks.rend(), isSolid)) - 1;
    // keep the thin blocks outside only where most of the tokens agree
    for (size_t k = lo, equal = 0; k-- > 0;) {
        equal += blocks[k].n;
        if (equal * 10 >= 7 * std::max(blocks[lo].a - blocks[k].a, blocks[lo].b - blocks[k].b)) lo = k, equal = 0;
    }
    for (size_t k = hi + 1, equal = 0; k < blocks.size(); ++k) {
        equal += blocks[k].n;
        const size_t aEnd = blocks[hi].a + blocks[hi].n, bEnd = blocks[hi].b + blocks[hi].n;
        if (equal * 10 >= 7 * std::max(blocks[k].a + blocks[k].n - aEnd, blocks[k].b + blocks[k].n - bEnd)) hi = k, equal = 0;
    }
    size_t first = blocks[lo].a, last = blocks[hi].a + blocks[hi].n;
    size_t skipFront = blocks[lo].b, skipBack = blocks[hi].b + blocks[hi].n;
    runs.erase(std::remove_if(runs.begin(), runs.end(), [&](const Run& r) { return r.a1 <= first && r.b1 <= skipFront; }), runs.end());
    runs.erase(std::remove_if(runs.begin(), runs.end(), [&](const Run& r) { return r.a0 >= last && r.b0 >= skipBack; }), runs.end());
    // the alignment may have looked for the outermost tokens too far away
    while (first > 0 && skipFront > 0 && big[from + first - 1] == small[skipFront - 1]) --first, --skipFront;
    while (from + last < big.size() && skipBack < small.size() && big[from + last] == small[skipBack]) ++last, ++skipBack;
    if (skipFront > 0) runs.insert(runs.begin(), {first, first, 0, skipFront});
    if (skipBack < small.size()) runs.push_back({last, last, skipBack, small.size()});
    to = from + last;
    from += first;
    for (Run& r : runs) r.a0 -= first, r.a1 -= first;

    size_t own = 0;
    for (const Run& r : runs) own += r.b1 - r.b0;
    if (own * 10 > small.size() * 4) return part;  // less than 60 % of it came from there
    part.found = true;
    part.from = from;
    part.to = to;
    part.runs = tidy(std::move(runs));
    return part;
}

}  // namespace rsmo
