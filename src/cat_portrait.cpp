#include "cat_portrait.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>

namespace roomcats {
namespace {
using Matrix = std::array<float, 6>;
constexpr Matrix kIdentity{1, 0, 0, 1, 0, 0};
constexpr std::uint32_t kVersion = 1;
constexpr int kPaletteRows = 256, kPaletteColumns = 16, kSubRows = 4;
constexpr std::size_t kMaxPoints = 1u << 20;

enum PartType { Body, Head, Leg, Tail, Ear, Eye, Brow, Mouth, PartTypeCount };
enum RigSlot { TailSlot, Leg2Slot, Arm2Slot, BodySlot, Leg1Slot, Arm1Slot, HeadSlot, RigSlotCount };
enum Anchor { LeftEar, RightEar, LeftEye, RightEye, MouthAnchor, AnchorCount };

struct TypeTable {
    std::vector<std::uint32_t> frames, textures;
};

struct Art {
    std::vector<unsigned char> bytes;
    std::size_t palette = 0;
    std::vector<std::pair<int, Matrix>> rig;
    std::array<TypeTable, PartTypeCount> types;
};
std::unique_ptr<Art> g_art;

// Bounds-checked little-endian reader over the baked file.
class Reader {
public:
    Reader(const std::vector<unsigned char>& bytes, std::size_t at) : bytes_(bytes), at_(at) {}
    bool ok() const { return ok_; }
    template<class T> T Take() {
        T value{};
        if (!ok_ || bytes_.size() - at_ < sizeof(T)) { ok_ = false; return value; }
        std::memcpy(&value, bytes_.data() + at_, sizeof(T));
        at_ += sizeof(T);
        return value;
    }
    Matrix TakeMatrix() {
        Matrix m{};
        for (auto& value : m) value = Take<float>();
        return m;
    }
    bool Skip(std::size_t count) {
        if (!ok_ || bytes_.size() - at_ < count) return ok_ = false;
        at_ += count;
        return true;
    }
private:
    const std::vector<unsigned char>& bytes_;
    std::size_t at_;
    bool ok_ = true;
};

using Loop = std::vector<float>;  // x, y pairs in pixels
using Region = std::vector<Loop>;  // one even-odd fill
struct Fill {
    Region loops;
    int clip = -1;
    bool palette = false;
    int column = 0;
    std::array<std::uint8_t, 4> rgba{};
    bool texture = false;
    Matrix matrix = kIdentity;
};
struct Frame {
    std::vector<std::vector<Region>> clips;
    std::vector<Fill> ops;
    std::array<std::optional<Matrix>, AnchorCount> anchors;
};

Region TakeRegion(Reader& reader) {
    Region region(reader.Take<std::uint16_t>());
    std::size_t points = 0;
    for (auto& loop : region) {
        const auto count = reader.Take<std::uint16_t>();
        points += count;
        if (!reader.ok() || points > kMaxPoints) { reader.Skip(~std::size_t{0}); return {}; }
        loop.resize(count * 2);
        for (auto& value : loop) value = reader.Take<std::int16_t>() / 20.0f;
    }
    return region;
}

bool ParseFrame(std::uint32_t offset, Frame& frame) {
    if (!g_art || !offset) return false;
    Reader reader(g_art->bytes, offset);
    frame.clips.resize(reader.Take<std::uint16_t>());
    for (auto& regions : frame.clips) {
        regions.resize(reader.Take<std::uint16_t>());
        for (auto& region : regions) region = TakeRegion(reader);
        if (!reader.ok()) return false;
    }
    frame.ops.resize(reader.Take<std::uint16_t>());
    for (auto& op : frame.ops) {
        const auto kind = reader.Take<std::uint8_t>();
        op.clip = reader.Take<std::int8_t>();
        if (op.clip >= static_cast<int>(frame.clips.size())) return false;
        if (kind == 1) {
            op.texture = true;
            op.matrix = reader.TakeMatrix();
        } else {
            op.palette = reader.Take<std::uint8_t>() == 1;
            op.column = reader.Take<std::uint8_t>();
            for (auto& channel : op.rgba) channel = reader.Take<std::uint8_t>();
            op.loops = TakeRegion(reader);
        }
        if (!reader.ok()) return false;
    }
    const auto anchors = reader.Take<std::uint8_t>();
    for (unsigned i = 0; i < anchors; ++i) {
        const auto kind = reader.Take<std::uint8_t>();
        const auto matrix = reader.TakeMatrix();
        if (kind < AnchorCount) frame.anchors[kind] = matrix;
    }
    return reader.ok();
}

// a applied after b.
Matrix Mul(const Matrix& a, const Matrix& b) {
    return {a[0]*b[0] + a[2]*b[1], a[1]*b[0] + a[3]*b[1], a[0]*b[2] + a[2]*b[3], a[1]*b[2] + a[3]*b[3],
            a[0]*b[4] + a[2]*b[5] + a[4], a[1]*b[4] + a[3]*b[5] + a[5]};
}

// Float RGBA, premultiplied.
struct Canvas {
    int size;
    std::vector<float> pixels;
    explicit Canvas(int s) : size(s), pixels(static_cast<std::size_t>(s) * s * 4, 0.0f) {}
};

struct Coverage {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    std::vector<float> value;
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    float at(int x, int y) const { return x < x0 || x >= x1 || y < y0 || y >= y1 ? 0.0f : value[static_cast<std::size_t>(y - y0) * (x1 - x0) + (x - x0)]; }
};

struct Edge { float x0, y0, x1, y1; };

// Even-odd coverage of a set of loops, exact across a row and sampled in kSubRows steps down it.
Coverage Rasterize(const Region& loops, const Matrix& m, int size) {
    Coverage out;
    std::vector<Edge> edges;
    float min_x = 1e30f, min_y = 1e30f, max_x = -1e30f, max_y = -1e30f;
    for (const auto& loop : loops) {
        const auto count = loop.size() / 2;
        if (count < 3) continue;
        std::vector<std::pair<float, float>> points(count);
        for (std::size_t i = 0; i < count; ++i) {
            const float x = loop[i * 2], y = loop[i * 2 + 1];
            points[i] = {m[0]*x + m[2]*y + m[4], m[1]*x + m[3]*y + m[5]};
            min_x = std::min(min_x, points[i].first); max_x = std::max(max_x, points[i].first);
            min_y = std::min(min_y, points[i].second); max_y = std::max(max_y, points[i].second);
        }
        for (std::size_t i = 0; i < count; ++i) {
            const auto& a = points[i];
            const auto& b = points[(i + 1) % count];
            if (a.second != b.second) edges.push_back({a.first, a.second, b.first, b.second});
        }
    }
    if (edges.empty()) return out;
    out.x0 = std::max(0, static_cast<int>(std::floor(min_x)));
    out.y0 = std::max(0, static_cast<int>(std::floor(min_y)));
    out.x1 = std::min(size, static_cast<int>(std::ceil(max_x)) + 1);
    out.y1 = std::min(size, static_cast<int>(std::ceil(max_y)) + 1);
    if (out.empty()) return out;
    const int width = out.x1 - out.x0, height = out.y1 - out.y0;
    out.value.assign(static_cast<std::size_t>(width) * height, 0.0f);
    std::vector<std::vector<float>> crossings(static_cast<std::size_t>(height) * kSubRows);
    for (const auto& e : edges) {
        const float top = std::min(e.y0, e.y1), bottom = std::max(e.y0, e.y1);
        const int first = std::max(0, static_cast<int>(std::ceil((top - out.y0) * kSubRows - .5f)));
        const int last = std::min(height * kSubRows - 1, static_cast<int>(std::floor((bottom - out.y0) * kSubRows - .5f)));
        for (int sub = first; sub <= last; ++sub) {
            const float y = out.y0 + (sub + .5f) / kSubRows;
            if (y < top || y >= bottom) continue;
            crossings[sub].push_back(e.x0 + (y - e.y0) * (e.x1 - e.x0) / (e.y1 - e.y0));
        }
    }
    for (int sub = 0; sub < height * kSubRows; ++sub) {
        auto& xs = crossings[sub];
        std::sort(xs.begin(), xs.end());
        float* row = out.value.data() + static_cast<std::size_t>(sub / kSubRows) * width;
        for (std::size_t i = 0; i + 1 < xs.size(); i += 2) {
            const float a = std::clamp(xs[i] - out.x0, 0.0f, static_cast<float>(width));
            const float b = std::clamp(xs[i + 1] - out.x0, 0.0f, static_cast<float>(width));
            if (b <= a) continue;
            const int ia = static_cast<int>(a), ib = std::min(width - 1, static_cast<int>(b));
            if (ia == ib) { row[ia] += (b - a) / kSubRows; continue; }
            row[ia] += (ia + 1 - a) / kSubRows;
            for (int x = ia + 1; x < ib; ++x) row[x] += 1.0f / kSubRows;
            row[ib] += (b - ib) / kSubRows;
        }
    }
    for (auto& v : out.value) v = std::min(v, 1.0f);
    return out;
}

// Union of the regions of a clip mask over the whole canvas.
std::vector<float> ClipMask(const std::vector<Region>& regions, const Matrix& m, int size) {
    std::vector<float> mask(static_cast<std::size_t>(size) * size, 0.0f);
    for (const auto& region : regions) {
        const auto cover = Rasterize(region, m, size);
        for (int y = cover.y0; y < cover.y1; ++y)
            for (int x = cover.x0; x < cover.x1; ++x) {
                auto& target = mask[static_cast<std::size_t>(y) * size + x];
                target = std::max(target, cover.at(x, y));
            }
    }
    return mask;
}

class Painter {
public:
    Painter(Canvas& canvas, int palette_row) : canvas_(canvas), row_(std::clamp(palette_row, 0, kPaletteRows - 1)) {}

    // Paints one frame of a part, then its texture frame inside the frame's clip.
    void Part(PartType type, const Frame& frame, int texture, int fallback_texture, const Matrix& m) {
        std::vector<std::optional<std::vector<float>>> masks(frame.clips.size());
        const auto mask_for = [&](int clip) -> const std::vector<float>* {
            if (clip < 0) return nullptr;
            if (!masks[clip]) masks[clip] = ClipMask(frame.clips[clip], m, canvas_.size);
            return &*masks[clip];
        };
        for (const auto& op : frame.ops) {
            if (op.texture) {
                Frame tex;
                const auto& offsets = g_art->types[type].textures;
                for (const int candidate : {texture, fallback_texture, 1}) {
                    if (candidate > 0 && candidate <= static_cast<int>(offsets.size()) && offsets[candidate - 1] &&
                        ParseFrame(offsets[candidate - 1], tex)) break;
                    tex = Frame{};
                }
                const auto at = Mul(m, op.matrix);
                const auto* outer = mask_for(op.clip);
                std::vector<std::optional<std::vector<float>>> tex_masks(tex.clips.size());
                for (const auto& fill : tex.ops) {
                    if (fill.texture) continue;
                    const std::vector<float>* inner = nullptr;
                    if (fill.clip >= 0) {
                        if (!tex_masks[fill.clip]) tex_masks[fill.clip] = ClipMask(tex.clips[fill.clip], at, canvas_.size);
                        inner = &*tex_masks[fill.clip];
                    }
                    Paint(fill, at, outer, inner);
                }
            } else {
                Paint(op, m, mask_for(op.clip), nullptr);
            }
        }
    }

    static bool Load(PartType type, int id, Frame& frame) {
        const auto& offsets = g_art->types[type].frames;
        if (id <= 0 || id > static_cast<int>(offsets.size()) || !offsets[id - 1]) return false;
        return ParseFrame(offsets[id - 1], frame);
    }

private:
    void Paint(const Fill& fill, const Matrix& m, const std::vector<float>* mask_a, const std::vector<float>* mask_b) {
        const auto cover = Rasterize(fill.loops, m, canvas_.size);
        if (cover.empty()) return;
        float r = fill.rgba[0], g = fill.rgba[1], b = fill.rgba[2];
        if (fill.palette) {
            const auto* entry = g_art->bytes.data() + g_art->palette + (static_cast<std::size_t>(row_) * kPaletteColumns +
                std::clamp(fill.column, 0, kPaletteColumns - 1)) * 3;
            r = entry[0]; g = entry[1]; b = entry[2];
        }
        r /= 255; g /= 255; b /= 255;
        const float alpha = fill.rgba[3] / 255.0f;
        for (int y = cover.y0; y < cover.y1; ++y)
            for (int x = cover.x0; x < cover.x1; ++x) {
                float a = cover.at(x, y) * alpha;
                if (a <= 0) continue;
                const auto index = static_cast<std::size_t>(y) * canvas_.size + x;
                if (mask_a) a *= (*mask_a)[index];
                if (mask_b) a *= (*mask_b)[index];
                if (a <= 0) continue;
                float* dst = &canvas_.pixels[index * 4];
                dst[0] = dst[0] * (1 - a) + r * a;
                dst[1] = dst[1] * (1 - a) + g * a;
                dst[2] = dst[2] * (1 - a) + b * a;
                dst[3] = dst[3] * (1 - a) + a;
            }
    }

    Canvas& canvas_;
    int row_;
};

bool Parse(std::vector<unsigned char> bytes) {
    auto art = std::make_unique<Art>();
    art->bytes = std::move(bytes);
    Reader reader(art->bytes, 0);
    if (reader.Take<std::uint32_t>() != 0x54414352 /* RCAT */ || reader.Take<std::uint32_t>() != kVersion) return false;
    art->palette = 8;
    if (!reader.Skip(static_cast<std::size_t>(kPaletteRows) * kPaletteColumns * 3)) return false;
    const auto rig_count = reader.Take<std::uint32_t>();
    if (!reader.ok() || rig_count > 32) return false;
    for (std::uint32_t i = 0; i < rig_count; ++i) {
        const int slot = reader.Take<std::uint8_t>();
        art->rig.push_back({slot, reader.TakeMatrix()});
    }
    if (reader.Take<std::uint32_t>() != PartTypeCount) return false;
    for (auto& table : art->types) {
        for (auto* group : {&table.frames, &table.textures}) {
            const auto count = reader.Take<std::uint32_t>();
            if (!reader.ok() || count > 100000) return false;
            group->resize(count);
            for (auto& offset : *group) {
                offset = reader.Take<std::uint32_t>();
                if (offset >= art->bytes.size()) return false;
            }
        }
    }
    if (!reader.ok()) return false;
    g_art = std::move(art);
    return true;
}
}

bool LoadCatArtFromMemory(std::vector<unsigned char> bytes) {
    g_art.reset();
    return Parse(std::move(bytes));
}

bool LoadCatArt(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) return false;
    std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    return LoadCatArtFromMemory(std::move(bytes));
}

bool CatArtLoaded() { return g_art != nullptr; }

bool RenderCatPortrait(const CatArt& art, int size, PortraitImage& out) {
    if (!g_art || !art.valid || size < 16 || size > 1024) return false;
    Canvas canvas(size);
    Painter painter(canvas, art.palette);
    // The rig is authored around the origin; this view frames the whole cat with a little room for tall mutations.
    const float scale = size / 256.0f * 1.8f;
    const Matrix view{scale, 0, 0, scale, size * .512f, size * .508f};
    bool drew = false;
    const auto draw = [&](PartType type, const CatArtPart& part, const Matrix& m) {
        Frame frame;
        if (!Painter::Load(type, part.id, frame)) return;
        painter.Part(type, frame, part.texture, art.texture, m);
        drew = true;
    };
    for (const auto& [slot, matrix] : g_art->rig) {
        const auto m = Mul(view, matrix);
        switch (slot) {
        case TailSlot: draw(Tail, art.tail, m); break;
        case Leg2Slot: draw(Leg, art.leg[1], m); break;
        case Arm2Slot: draw(Leg, art.arm[1], m); break;
        case BodySlot: draw(Body, art.body, m); break;
        case Leg1Slot: draw(Leg, art.leg[0], m); break;
        case Arm1Slot: draw(Leg, art.arm[0], m); break;
        case HeadSlot: {
            Frame head;
            if (!Painter::Load(Head, art.head.id, head)) break;
            painter.Part(Head, head, art.head.texture, art.texture, m);
            drew = true;
            const auto at = [&](Anchor anchor) { return Mul(m, *head.anchors[anchor]); };
            if (head.anchors[LeftEar]) draw(Ear, art.ear[0], at(LeftEar));
            if (head.anchors[RightEar]) draw(Ear, art.ear[1], at(RightEar));
            if (head.anchors[LeftEye]) { draw(Eye, art.eye[0], at(LeftEye)); draw(Brow, art.brow[0], at(LeftEye)); }
            if (head.anchors[RightEye]) { draw(Eye, art.eye[1], at(RightEye)); draw(Brow, art.brow[1], at(RightEye)); }
            if (head.anchors[MouthAnchor]) {
                const auto& anchor = *head.anchors[MouthAnchor];
                draw(Mouth, art.mouth, Mul(m, Matrix{1, 0, 0, 1, anchor[4], anchor[5]}));
            }
            break;
        }
        default: break;
        }
    }
    if (!drew) return false;
    out.size = size;
    out.rgba.assign(static_cast<std::size_t>(size) * size * 4, 0);
    for (std::size_t i = 0; i < static_cast<std::size_t>(size) * size; ++i) {
        const float* src = &canvas.pixels[i * 4];
        const float a = src[3];
        if (a <= 1e-4f) continue;
        for (int k = 0; k < 3; ++k) out.rgba[i * 4 + k] = static_cast<std::uint8_t>(std::clamp(src[k] / a * 255.0f + .5f, 0.0f, 255.0f));
        out.rgba[i * 4 + 3] = static_cast<std::uint8_t>(std::clamp(a * 255.0f + .5f, 0.0f, 255.0f));
    }
    return true;
}
}
