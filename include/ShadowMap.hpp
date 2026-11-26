#pragma once
#include "raylib.h"
#include "Tilemap.hpp"

class WorldObjects;

enum ShadowCellType {
    SHADOW_NONE = 0,
    SHADOW_FULL = 1,
    SHADOW_DIAG_TOP = 2,
    SHADOW_DIAG_LEFT = 3
};

class ShadowMap {
public:
    ShadowMap();

    void Clear();
    void Rebuild(const Tilemap& map, const WorldObjects& objects, int layer = Tilemap::LAYER_GROUND);
    void Draw(float alpha = 1.0f) const;

private:
    int width;
    int height;
    bool casters[Tilemap::MAX_MAP_HEIGHT][Tilemap::MAX_MAP_WIDTH];
    ShadowCellType cells[Tilemap::MAX_MAP_HEIGHT][Tilemap::MAX_MAP_WIDTH];
};