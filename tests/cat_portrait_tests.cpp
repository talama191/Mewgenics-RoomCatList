#include "portrait_fixture.hpp"
#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>

namespace {
using namespace portrait_test;
// The 64 px view: scale 0.45, origin at (32.8, 32.5).
constexpr int kSize = 64, kCx = 33, kCy = 32;
constexpr Matrix kIdentity{1, 0, 0, 1, 0, 0};
const std::vector<std::pair<int, Matrix>> kBodyRig{{3, kIdentity}};
const std::vector<std::pair<int, Matrix>> kHeadRig{{6, kIdentity}};

void FlatColourAndEdges() {
    std::array<Type, 8> types;
    FrameSpec red; Op fill; fill.rgba = {255, 0, 0, 255}; fill.loops = {Square(20)}; red.ops = {fill};
    types[0].frames = {red};
    assert(roomcats::LoadCatArtFromMemory(File(types, kBodyRig)));
    auto art = Art(); art.body.id = 1;
    PortraitImage image;
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(image.size == kSize && Pixel(image, kCx, kCy) == (std::array<std::uint8_t, 4>{255, 0, 0, 255}));
    assert(Pixel(image, 2, 2)[3] == 0 && Pixel(image, kSize - 3, kSize - 3)[3] == 0);
    // The square covers about 18 px of 64, so some edge pixel is only partly covered.
    bool partial = false;
    for (int x = 0; x < kSize; ++x) { const auto a = Pixel(image, x, kCy)[3]; partial |= a > 0 && a < 255; }
    assert(partial);
    art.body.id = 0;
    assert(!roomcats::RenderCatPortrait(art, kSize, image));
    art.body.id = 7;  // No such frame.
    assert(!roomcats::RenderCatPortrait(art, kSize, image));
    art.valid = false; art.body.id = 1;
    assert(!roomcats::RenderCatPortrait(art, kSize, image));
}

void EvenOddHoleAndPalette() {
    std::array<Type, 8> types;
    FrameSpec ring; Op fill; fill.palette = true; fill.column = 2; fill.loops = {Square(20), Square(8)}; ring.ops = {fill};
    types[0].frames = {ring};
    assert(roomcats::LoadCatArtFromMemory(File(types, kBodyRig, {10, 20, 30}, 3, 2)));
    auto art = Art(); art.body.id = 1; art.palette = 3;
    PortraitImage image;
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(Pixel(image, kCx, kCy)[3] == 0);                       // The inner loop is a hole.
    const auto ring_pixel = Pixel(image, kCx + 6, kCy);
    assert(ring_pixel == (std::array<std::uint8_t, 4>{10, 20, 30, 255}));
    art.palette = 4;  // Another row is black in this file.
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(Pixel(image, kCx + 6, kCy) == (std::array<std::uint8_t, 4>{0, 0, 0, 255}));
}

void ClipAndTexture() {
    std::array<Type, 8> types;
    FrameSpec body;
    body.clips = {{Square(20)}};
    Op slot; slot.texture = true; slot.clip = 0; body.ops = {slot};
    types[0].frames = {body};
    FrameSpec grain; Op fill; fill.palette = true; fill.column = 5; fill.loops = {Square(200)}; grain.ops = {fill};
    types[0].textures = {grain};
    assert(roomcats::LoadCatArtFromMemory(File(types, kBodyRig, {1, 2, 3}, 0, 5)));
    auto art = Art(); art.body.id = 1; art.body.texture = 1;
    PortraitImage image;
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(Pixel(image, kCx, kCy) == (std::array<std::uint8_t, 4>{1, 2, 3, 255}));
    assert(Pixel(image, kCx + 14, kCy)[3] == 0);                  // Outside the clip, though the texture is huge.
    art.body.texture = 9;                                         // Missing texture falls back to the cat's own, then to 1.
    art.texture = 1;
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(Pixel(image, kCx, kCy)[3] == 255);
}

void HeadAnchors() {
    std::array<Type, 8> types;
    FrameSpec head; Op skull; skull.rgba = {0, 255, 0, 255}; skull.loops = {Square(10)}; head.ops = {skull};
    head.anchors = {{4, {1, 0, 0, 1, 40, 0}}, {0, {1, 0, 0, 1, -40, 0}}};
    types[1].frames = {head};
    FrameSpec mouth; Op tongue; tongue.rgba = {0, 0, 255, 255}; tongue.loops = {Square(6)}; mouth.ops = {tongue};
    types[7].frames = {mouth};
    FrameSpec ear; Op ear_fill; ear_fill.rgba = {255, 255, 0, 255}; ear_fill.loops = {Square(6)}; ear.ops = {ear_fill};
    types[4].frames = {ear};
    assert(roomcats::LoadCatArtFromMemory(File(types, kHeadRig)));
    auto art = Art(); art.head.id = 1; art.mouth.id = 1; art.ear[0].id = 1;
    PortraitImage image;
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(Pixel(image, kCx, kCy)[1] == 255);                     // Head.
    assert(Pixel(image, kCx + 18, kCy) == (std::array<std::uint8_t, 4>{0, 0, 255, 255}));   // Mouth keeps only the anchor's offset.
    assert(Pixel(image, kCx - 18, kCy) == (std::array<std::uint8_t, 4>{255, 255, 0, 255})); // Left ear.
    art.mouth.id = 0;
    assert(roomcats::RenderCatPortrait(art, kSize, image));
    assert(Pixel(image, kCx + 18, kCy)[3] == 0);
}

void RejectsBrokenFiles() {
    assert(!roomcats::LoadCatArtFromMemory({}));
    assert(!roomcats::CatArtLoaded());
    std::array<Type, 8> types;
    FrameSpec red; Op fill; fill.loops = {Square(20)}; red.ops = {fill};
    types[0].frames = {red};
    const auto good = File(types, kBodyRig);
    assert(roomcats::LoadCatArtFromMemory(good));
    for (const std::size_t keep : {std::size_t{3}, std::size_t{9}, good.size() / 2, good.size() - 5}) {
        auto cut = good;
        cut.resize(keep);
        const bool loaded = roomcats::LoadCatArtFromMemory(cut);
        auto art = Art(); art.body.id = 1;
        PortraitImage image;
        if (loaded) roomcats::RenderCatPortrait(art, kSize, image);  // Must not crash on a cut frame blob.
        else assert(!roomcats::CatArtLoaded());
    }
    auto wrong = good;
    wrong[4] = 9;
    assert(!roomcats::LoadCatArtFromMemory(wrong));
    auto art = Art(); art.body.id = 1;
    PortraitImage image;
    assert(!roomcats::RenderCatPortrait(art, kSize, image));
}

// With the player's install baked (build/cat_art.bin, never tracked) draw a real cat and check it looks like one.
void RealArt() {
    const char* paths[] = {"cat_art.bin", "build/cat_art.bin"};
    bool found = false;
    for (const auto* path : paths) found = found || (std::filesystem::exists(path) && roomcats::LoadCatArt(path));
    if (!found) { std::cout << "cat_portrait_tests: no baked cat art, real-art checks skipped\n"; return; }
    auto art = Art();
    art.texture = 1; art.palette = 5;
    for (auto* part : {&art.body, &art.head, &art.tail, &art.mouth, &art.leg[0], &art.leg[1], &art.arm[0], &art.arm[1],
                       &art.eye[0], &art.eye[1], &art.brow[0], &art.brow[1], &art.ear[0], &art.ear[1]}) part->id = 1;
    PortraitImage image;
    const auto started = std::chrono::steady_clock::now();
    assert(roomcats::RenderCatPortrait(art, 256, image));
    const auto elapsed = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count();
    std::cout << "cat_portrait_tests: 256 px portrait in " << elapsed << " ms\n";
    assert(roomcats::RenderCatPortrait(art, 192, image));
    int opaque = 0;
    for (int y = 0; y < 192; ++y) for (int x = 0; x < 192; ++x) opaque += Pixel(image, x, y)[3] > 200;
    assert(opaque > 192 * 192 / 8 && opaque < 192 * 192 * 3 / 4);   // A cat fills part of the frame, not all of it.
    assert(Pixel(image, 0, 0)[3] == 0);
    PortraitImage other;
    art.palette = 40;
    assert(roomcats::RenderCatPortrait(art, 192, other));
    assert(other.rgba != image.rgba);                                // The palette row recolours the fur.
    art.palette = 5; art.body.id = 300; art.head.id = 12; art.ear[0].id = 8; art.ear[1].id = 8;
    assert(roomcats::RenderCatPortrait(art, 192, other));            // Mutated parts draw too.
    std::ofstream ppm("cat-portrait-cpp.ppm", std::ios::binary);
    ppm << "P6\n192 192\n255\n";
    for (int i = 0; i < 192 * 192; ++i) {
        const auto* p = &image.rgba[i * 4];
        for (int k = 0; k < 3; ++k) ppm.put(static_cast<char>(p[k] * p[3] / 255 + 236 * (255 - p[3]) / 255));
    }
}
}

int main() {
    FlatColourAndEdges();
    EvenOddHoleAndPalette();
    ClipAndTexture();
    HeadAnchors();
    RejectsBrokenFiles();
    RealArt();
    std::cout << "cat_portrait_tests passed\n";
}
