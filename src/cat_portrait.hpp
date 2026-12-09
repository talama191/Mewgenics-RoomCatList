#pragma once
#include "cat_details.hpp"
#include <cstdint>
#include <filesystem>
#include <vector>

namespace roomcats {
// Straight-alpha RGBA8, size x size.
struct PortraitImage {
    int size = 0;
    std::vector<std::uint8_t> rgba;
};

// Reads build/cat_art.bin (tools/build_cat_art.py), the game's cat parts baked to polygons from the player's own install.
bool LoadCatArt(const std::filesystem::path& path);
bool LoadCatArtFromMemory(std::vector<unsigned char> bytes);
bool CatArtLoaded();
// Draws the cat the way the game assembles it. False when the art is missing or the ids describe no drawable part.
bool RenderCatPortrait(const CatArt& art, int size, PortraitImage& out);
}
