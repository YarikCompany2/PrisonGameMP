#include "ShadowMap.hpp"
#include "WorldObjects.hpp"
#include <cstring>

ShadowMap::ShadowMap() {
    width = 0;
    height = 0;
    Clear();
}

void ShadowMap::Clear() {
    memset(casters, 0, sizeof(casters));
    memset(cells, 0, sizeof(cells));
}

void ShadowMap::Rebuild(const Tilemap& map, const WorldObjects& objects, int layer) {
    Clear();
    width = map.GetWidth();
    height = map.GetHeight();

    if (width <= 0 || height <= 0) return;

    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            casters[r][c] = map.CastsShadowAt(c, r, layer);
        }
    }

    for (int i = 0; i < objects.GetCount(); ++i) {
        const MapObject& obj = objects.GetByIndex(i);
        if (obj.layer == layer && objects.IsDoorType(obj.typeId) && !obj.isOpen) {
            if (obj.tileX >= 0 && obj.tileX < width && obj.tileY >= 0 && obj.tileY < height) {
                casters[obj.tileY][obj.tileX] = true;
            }
        }
    }

    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            if (casters[r][c]) {
                cells[r][c] = SHADOW_NONE;
                continue;
            }

            bool wallTopLeft = (r > 0 && c > 0) && casters[r - 1][c - 1];
            bool wallTop     = (r > 0) && casters[r - 1][c];
            bool wallLeft    = (c > 0) && casters[r][c - 1];

            if (wallTopLeft || (wallTop && wallLeft)) {
                cells[r][c] = SHADOW_FULL;
            } else if (wallTop) {
                cells[r][c] = SHADOW_DIAG_TOP;
            } else if (wallLeft) {
                cells[r][c] = SHADOW_DIAG_LEFT;
            } else {
                cells[r][c] = SHADOW_NONE;
            }
        }
    }
}

void ShadowMap::Draw(float alpha) const {
    if (alpha <= 0.01f) return;

    Color shadowColor = Fade(BLACK, 0.24f * alpha);
    const float s = (float)Tilemap::SCREEN_TILE_SIZE;

    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            ShadowCellType type = cells[r][c];
            if (type == SHADOW_NONE) continue;

            float x = (float)(c * Tilemap::SCREEN_TILE_SIZE);
            float y = (float)(r * Tilemap::SCREEN_TILE_SIZE);

            if (type == SHADOW_FULL) {
                DrawRectangle((int)x, (int)y, (int)s, (int)s, shadowColor);
            } else if (type == SHADOW_DIAG_TOP) {
                DrawTriangle(
                    (Vector2){ x, y },
                    (Vector2){ x + s, y + s },
                    (Vector2){ x + s, y },
                    shadowColor
                );
            } else if (type == SHADOW_DIAG_LEFT) {
                DrawTriangle(
                    (Vector2){ x, y },
                    (Vector2){ x, y + s },
                    (Vector2){ x + s, y + s },
                    shadowColor
                );
            }
        }
    }
}