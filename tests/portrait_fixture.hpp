#pragma once
// Builds baked cat art files in memory, so the portrait tests need no game install.
#include "../src/cat_portrait.hpp"
#include <array>
#include <cstring>
#include <vector>

namespace portrait_test {
using roomcats::CatArt;
using roomcats::PortraitImage;
using Point = std::pair<int, int>;
using Loop = std::vector<Point>;  // pixels
using Matrix = std::array<float, 6>;

template<class T> inline void Put(std::vector<unsigned char>& out, const T& value) {
    const auto* p = reinterpret_cast<const unsigned char*>(&value);
    out.insert(out.end(), p, p + sizeof(T));
}
inline void PutLoops(std::vector<unsigned char>& out, const std::vector<Loop>& loops) {
    Put<std::uint16_t>(out, static_cast<std::uint16_t>(loops.size()));
    for (const auto& loop : loops) {
        Put<std::uint16_t>(out, static_cast<std::uint16_t>(loop.size()));
        for (const auto& [x, y] : loop) { Put<std::int16_t>(out, static_cast<std::int16_t>(x * 20)); Put<std::int16_t>(out, static_cast<std::int16_t>(y * 20)); }
    }
}
inline Loop Square(int half, int cx = 0, int cy = 0) { return {{cx - half, cy - half}, {cx + half, cy - half}, {cx + half, cy + half}, {cx - half, cy + half}}; }

struct Op {
    bool texture = false;
    int clip = -1;
    bool palette = false;
    int column = 0;
    std::array<std::uint8_t, 4> rgba{255, 255, 255, 255};
    std::vector<Loop> loops;
    Matrix matrix{1, 0, 0, 1, 0, 0};
};
struct FrameSpec {
    std::vector<std::vector<Loop>> clips;  // one region per clip
    std::vector<Op> ops;
    std::vector<std::pair<int, Matrix>> anchors;
};
inline std::vector<unsigned char> Blob(const FrameSpec& frame) {
    std::vector<unsigned char> out;
    Put<std::uint16_t>(out, static_cast<std::uint16_t>(frame.clips.size()));
    for (const auto& region : frame.clips) { Put<std::uint16_t>(out, 1); PutLoops(out, region); }
    Put<std::uint16_t>(out, static_cast<std::uint16_t>(frame.ops.size()));
    for (const auto& op : frame.ops) {
        Put<std::uint8_t>(out, op.texture ? 1 : 0);
        Put<std::int8_t>(out, static_cast<std::int8_t>(op.clip));
        if (op.texture) { for (const float v : op.matrix) Put<float>(out, v); continue; }
        Put<std::uint8_t>(out, op.palette ? 1 : 0);
        Put<std::uint8_t>(out, static_cast<std::uint8_t>(op.column));
        for (const auto c : op.rgba) Put<std::uint8_t>(out, c);
        PutLoops(out, op.loops);
    }
    Put<std::uint8_t>(out, static_cast<std::uint8_t>(frame.anchors.size()));
    for (const auto& [kind, m] : frame.anchors) { Put<std::uint8_t>(out, static_cast<std::uint8_t>(kind)); for (const float v : m) Put<float>(out, v); }
    return out;
}

// Types in file order: body, head, leg, tail, ear, eye, brow, mouth.
struct Type { std::vector<FrameSpec> frames, textures; };
inline std::vector<unsigned char> File(const std::array<Type, 8>& types, const std::vector<std::pair<int, Matrix>>& rig,
                                std::array<std::uint8_t, 3> palette_entry = {0, 0, 0}, int row = 0, int column = 0) {
    std::vector<unsigned char> out{'R', 'C', 'A', 'T'};
    Put<std::uint32_t>(out, 1);
    std::vector<unsigned char> palette(256 * 16 * 3, 0);
    std::memcpy(&palette[(row * 16 + column) * 3], palette_entry.data(), 3);
    out.insert(out.end(), palette.begin(), palette.end());
    Put<std::uint32_t>(out, static_cast<std::uint32_t>(rig.size()));
    for (const auto& [slot, m] : rig) { Put<std::uint8_t>(out, static_cast<std::uint8_t>(slot)); for (const float v : m) Put<float>(out, v); }
    Put<std::uint32_t>(out, 8);
    std::size_t index = out.size();
    for (const auto& t : types) index += 8 + 4 * (t.frames.size() + t.textures.size());
    std::vector<unsigned char> blobs;
    const auto offset = [&](const FrameSpec& spec) {
        if (spec.ops.empty() && spec.anchors.empty()) return std::uint32_t{0};
        const auto at = static_cast<std::uint32_t>(index + blobs.size());
        const auto blob = Blob(spec);
        blobs.insert(blobs.end(), blob.begin(), blob.end());
        return at;
    };
    for (const auto& t : types) {
        Put<std::uint32_t>(out, static_cast<std::uint32_t>(t.frames.size()));
        for (const auto& f : t.frames) Put<std::uint32_t>(out, offset(f));
        Put<std::uint32_t>(out, static_cast<std::uint32_t>(t.textures.size()));
        for (const auto& f : t.textures) Put<std::uint32_t>(out, offset(f));
    }
    out.insert(out.end(), blobs.begin(), blobs.end());
    return out;
}

inline CatArt Art() {
    CatArt art;
    art.valid = true;
    return art;
}
inline const std::array<std::uint8_t, 4> Pixel(const PortraitImage& image, int x, int y) {
    const auto* p = &image.rgba[(static_cast<std::size_t>(y) * image.size + x) * 4];
    return {p[0], p[1], p[2], p[3]};
}
}
