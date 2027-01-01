// rsMovedOnly - https://github.com/Revengesuzuki/rsMovedOnly
// Copyright (C) 2026 Revengesuzuki
// SPDX-License-Identifier: GPL-3.0-or-later
#include "machine.h"

#include <string>

namespace rsmo {

namespace {

uint64_t numberAt(std::string_view bytes, int at, int size) {
    uint64_t n = 0;
    for (int i = size; i-- > 0;) n = n << 8 | static_cast<unsigned char>(bytes[static_cast<size_t>(at + i)]);
    return n;
}

int64_t signedAt(std::string_view bytes, int at, int size) {
    const uint64_t n = numberAt(bytes, at, size), top = uint64_t{1} << (size * 8 - 1);
    return static_cast<int64_t>((n ^ top) - top);
}

// ---- x86-64 ----

constexpr int kNoInstruction = -1;
constexpr int kLongest = 15;

// What follows an opcode.
struct Shape {
    bool modrm = false;
    int immediate = 0;  // kNoInstruction when there is no such opcode, kWide for four bytes, or two after 66
    bool relative = false;
};
constexpr int kWide = 100;

Shape shapeOfFirst(uint8_t op) {
    const Shape none{false, kNoInstruction};
    if (op < 0x40) {
        const int low = op & 7;
        if (low < 4) return {true, 0};
        if (low == 4) return {false, 1};
        if (low == 5) return {false, kWide};
        return none;
    }
    if (op >= 0x50 && op < 0x60) return {};
    if (op >= 0x70 && op < 0x80) return {false, 1, true};
    if (op >= 0x84 && op < 0x90) return {true, 0};
    if (op >= 0x90 && op < 0xa0) return op == 0x9a ? none : Shape{};
    if (op >= 0xb0 && op < 0xb8) return {false, 1};
    if (op >= 0xb8 && op < 0xc0) return {false, kWide};
    if (op >= 0xd8 && op < 0xe0) return {true, 0};
    switch (op) {
        case 0x63: return {true, 0};
        case 0x68: return {false, kWide};
        case 0x69: return {true, kWide};
        case 0x6a: return {false, 1};
        case 0x6b: return {true, 1};
        case 0x6c: case 0x6d: case 0x6e: case 0x6f: return {};
        case 0x80: case 0x83: case 0xc0: case 0xc1: case 0xc6: return {true, 1};
        case 0x81: case 0xc7: return {true, kWide};
        case 0xa0: case 0xa1: case 0xa2: case 0xa3: return {false, 8};
        case 0xa4: case 0xa5: case 0xa6: case 0xa7: case 0xaa: case 0xab: case 0xac: case 0xad: case 0xae: case 0xaf: return {};
        case 0xa8: case 0xcd: case 0xe4: case 0xe5: case 0xe6: case 0xe7: return {false, 1};
        case 0xa9: return {false, kWide};
        case 0xc2: case 0xca: return {false, 2};
        case 0xc8: return {false, 3};
        case 0xc3: case 0xc9: case 0xcb: case 0xcc: case 0xcf: case 0xd7: case 0xec: case 0xed: case 0xee: case 0xef: case 0xf1: case 0xf4: case 0xf5:
        case 0xf8: case 0xf9: case 0xfa: case 0xfb: case 0xfc: case 0xfd: return {};
        case 0xd0: case 0xd1: case 0xd2: case 0xd3: case 0xf6: case 0xf7: case 0xfe: case 0xff: return {true, 0};
        case 0xe0: case 0xe1: case 0xe2: case 0xe3: case 0xeb: return {false, 1, true};
        case 0xe8: case 0xe9: return {false, 4, true};
        default: return none;
    }
}

Shape shapeOfSecond(uint8_t op) {
    if (op >= 0x80 && op < 0x90) return {false, 4, true};
    if ((op >= 0x30 && op < 0x36) || (op >= 0xc8 && op < 0xd0)) return {};
    switch (op) {
        case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0b: case 0x0e: case 0x37: case 0x77: case 0xa0: case 0xa1: case 0xa2: case 0xa8: case 0xa9: case 0xaa: return {};
        case 0x0f: case 0x70: case 0x71: case 0x72: case 0x73: case 0xa4: case 0xac: case 0xba: case 0xc2: case 0xc4: case 0xc5: case 0xc6: return {true, 1};
        case 0x04: case 0x0a: case 0x0c: case 0x24: case 0x25: case 0x26: case 0x27: case 0x36: case 0x39: case 0x3b: case 0x3c: case 0x3d: case 0x3e: case 0x3f: case 0xa6: case 0xa7: return {false, kNoInstruction};
        default: return {true, 0};
    }
}

std::optional<Instruction> decodeX64(std::string_view bytes) {
    const int most = static_cast<int>(bytes.size() < kLongest ? bytes.size() : kLongest);
    int at = 0;
    const auto byte = [&](int k) -> int { return k < most ? static_cast<unsigned char>(bytes[static_cast<size_t>(k)]) : -1; };
    bool small = false, repeat = false, shortAddress = false;
    for (;; ++at) {
        const int b = byte(at);
        if (b == 0x66) small = true;
        else if (b == 0xf3) repeat = true;
        else if (b == 0x67) shortAddress = true;
        else if (b != 0xf0 && b != 0xf2 && b != 0x2e && b != 0x36 && b != 0x3e && b != 0x26 && b != 0x64 && b != 0x65) break;
    }
    int rex = 0;
    if (byte(at) >= 0x40 && byte(at) < 0x50) rex = byte(at++);
    Instruction i;
    int op = byte(at);
    if (op < 0) return std::nullopt;
    i.opcodeAt = at;
    Shape shape;
    int map = 0;
    bool vector = false;
    const auto inMap = [&](int m, int behind) {
        map = m;
        at += behind;
        op = byte(at);
        vector = true;
    };
    if (op == 0x0f) {
        op = byte(++at);
        map = 1;
        if (op == 0x38 || op == 0x3a) {
            map = op == 0x38 ? 2 : 3;
            op = byte(++at);
        }
    } else if (op == 0xc5) {
        inMap(1, 2);
    } else if (op == 0xc4) {
        inMap(byte(at + 1) & 31, 3);
        if (map < 1 || map > 3) return std::nullopt;
    } else if (op == 0x62) {
        inMap(byte(at + 1) & 7, 4);
        if (map < 1 || map == 4 || map == 7) return std::nullopt;
    } else if (op == 0x8f && byte(at + 1) >= 0 && (byte(at + 1) & 31) >= 8) {
        inMap(byte(at + 1) & 31, 3);
        if (map > 10) return std::nullopt;
    }
    if (op < 0) return std::nullopt;
    const uint8_t code = static_cast<uint8_t>(op);
    if (map == 0) shape = shapeOfFirst(code);
    else if (map == 1) shape = shapeOfSecond(code);
    else if (map == 3 || map == 8) shape = {true, 1};
    else if (map == 10) shape = {true, 4};
    else shape = {true, 0};
    if (vector && shape.relative) shape = {true, 0};
    if (shape.immediate == kNoInstruction) return std::nullopt;
    ++at;

    bool besideInstruction = false;
    if (shape.modrm) {
        const int modrm = byte(at++);
        if (modrm < 0) return std::nullopt;
        const int mod = modrm >> 6, reg = modrm >> 3 & 7, rm = modrm & 7;
        if (mod != 3) {
            int base = rm;
            if (rm == 4) {
                const int sib = byte(at++);
                if (sib < 0) return std::nullopt;
                base = sib & 7;
            }
            i.offsetSize = mod == 1 ? 1 : mod == 2 || (mod == 0 && base == 5) ? 4 : 0;
            besideInstruction = mod == 0 && rm == 5;
            i.offsetAt = at;
            at += i.offsetSize;
        }
        if (map == 0 && reg < 2 && code == 0xf6) shape.immediate = 1;
        if (map == 0 && reg < 2 && code == 0xf7) shape.immediate = kWide;
        if (map == 1 && !vector && code == 0x1f && reg == 0) i.nothing = true;
        if (map == 0 && code == 0xff && reg == 2) i.call = true;
    }
    if (map == 0 && code == 0x90 && !repeat && (rex & 1) == 0) i.nothing = true;
    int immediate = shape.immediate;
    if (immediate == kWide) immediate = (rex & 8) != 0 ? (map == 0 && code >= 0xb8 && code < 0xc0 ? 8 : 4) : small ? 2 : 4;
    if (immediate == 8 && code >= 0xa0 && code < 0xa4 && shortAddress) immediate = 4;
    i.immediateSize = immediate;
    i.immediateAt = at;
    at += immediate;
    if (at > most) return std::nullopt;
    i.size = at;
    if (shape.relative) {
        i.jump = true;
        i.call = map == 0 && code == 0xe8;
        i.target = at + signedAt(bytes, i.immediateAt, i.immediateSize);
    } else if (besideInstruction) {
        i.target = at + signedAt(bytes, i.offsetAt, 4);
    }
    if (map == 0 && code >= 0xb8 && code < 0xc0 && immediate == 4 && !small) {
        i.loadsNumber = true;
        i.number = static_cast<uint32_t>(numberAt(bytes, i.immediateAt, 4));
    }
    return i;
}

// ---- 64 bit ARM ----

int64_t extend(uint32_t n, int bits) {
    const uint32_t top = uint32_t{1} << (bits - 1);
    return static_cast<int64_t>(static_cast<int32_t>((n ^ top) - top));
}

struct Field {
    uint32_t mask = 0;
    int64_t target = 0;
};

// The part of the word that says where it goes.
std::optional<Field> fieldOf(uint32_t w) {
    if ((w & 0x7c000000) == 0x14000000) return Field{0x03ffffff, extend(w & 0x03ffffff, 26) * 4};                                                                    // B, BL
    if ((w & 0xff000000) == 0x54000000 || (w & 0x7e000000) == 0x34000000 || (w & 0x3b000000) == 0x18000000) return Field{0x00ffffe0, extend(w >> 5 & 0x7ffff, 19) * 4};  // B.cond, CBZ, a load from a place nearby
    if ((w & 0x7e000000) == 0x36000000) return Field{0x0007ffe0, extend(w >> 5 & 0x3fff, 14) * 4};                                                                    // TBZ
    if ((w & 0x9f000000) == 0x10000000) return Field{0x60ffffe0, extend((w >> 5 & 0x7ffff) << 2 | (w >> 29 & 3), 21)};                                                // ADR
    return std::nullopt;
}

std::optional<Instruction> decodeArm64(std::string_view bytes) {
    if (bytes.size() < 4) return std::nullopt;
    const uint32_t w = static_cast<uint32_t>(numberAt(bytes, 0, 4));
    Instruction i;
    i.size = 4;
    i.nothing = w == 0xd503201f;
    if (const auto field = fieldOf(w)) i.target = field->target;
    i.call = (w & 0xfc000000) == 0x94000000 || (w & 0xfffffc1f) == 0xd63f0000;
    i.jump = i.target && ((w & 0x7c000000) == 0x14000000 || (w & 0xff000000) == 0x54000000 || (w & 0x7c000000) == 0x34000000);
    if ((w & 0x7fe00000) == 0x52800000) {  // MOVZ, the number is not shifted
        i.loadsNumber = true;
        i.number = w >> 5 & 0xffff;
    }
    return i;
}

}  // namespace

std::optional<Instruction> decode(Machine machine, std::string_view bytes) { return machine == Machine::X64 ? decodeX64(bytes) : decodeArm64(bytes); }

std::string withoutTarget(Machine machine, std::string_view bytes, const Instruction& i) {
    std::string out(bytes.substr(0, static_cast<size_t>(i.size)));
    if (!i.target) return out;
    if (machine == Machine::Arm64) {
        const uint32_t w = static_cast<uint32_t>(numberAt(bytes, 0, 4));
        const uint32_t left = w & ~fieldOf(w)->mask;
        for (int k = 0; k < 4; ++k) out[static_cast<size_t>(k)] = static_cast<char>(left >> (k * 8) & 255);
        return out;
    }
    if (!i.jump) {
        for (int k = 0; k < i.offsetSize; ++k) out[static_cast<size_t>(i.offsetAt + k)] = 0;
        return out;
    }
    const size_t opcode = static_cast<size_t>(i.opcodeAt);
    out.resize(static_cast<size_t>(i.immediateAt));
    if (static_cast<unsigned char>(out[opcode]) == 0x0f) out = out.substr(0, opcode) + static_cast<char>(static_cast<unsigned char>(out[opcode + 1]) - 0x10);
    if (static_cast<unsigned char>(out[opcode]) == 0xe9) out[opcode] = static_cast<char>(0xeb);
    return out;
}

}  // namespace rsmo
