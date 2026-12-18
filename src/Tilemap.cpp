#include "Tilemap.hpp"
#include "WorldObjects.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

enum TileFlagType {
    TILE_FLAG_SOLID = 0,
    TILE_FLAG_CUTTABLE = 1,
    TILE_FLAG_CHIPPABLE = 2,
    TILE_FLAG_SHADOW = 3
};

Tilemap::Tilemap() {
    mapWidth = 0;
    mapHeight = 0;
    prisonName[0] = '\0';
    tilesetName[0] = '\0';
    memset(tiles, 0, sizeof(tiles));
    memset(solidGrid, 0, sizeof(solidGrid));

    isTextureLoaded = false;
    tilesetTexture = (Texture2D){ 0 };

    ResetTileDatabase();
}

Tilemap::~Tilemap() {
    Unload();
}

void Tilemap::ResetTileDatabase() {
    memset(tileDatabase, 0, sizeof(tileDatabase));
}

bool Tilemap::LoadTileset(const char* texturePath) {
    if (isTextureLoaded) {
        Unload();
    }

    Image img = LoadImage(texturePath);
    if (img.data != nullptr) {
        ImageColorReplace(&img, WHITE, BLANK);
        tilesetTexture = LoadTextureFromImage(img);
        UnloadImage(img);
    } else {
        tilesetTexture = (Texture2D){ 0 };
    }

    isTextureLoaded = (tilesetTexture.id > 0);

    if (isTextureLoaded) {
        SetTextureFilter(tilesetTexture, TEXTURE_FILTER_POINT);
        std::cout << "Текстуру тайлсету завантажено: " << texturePath
                  << " [" << tilesetTexture.width << "x" << tilesetTexture.height << "]" << std::endl;
        return true;
    } else {
        std::cerr << "Помилка: не вдалося завантажити текстуру: " << texturePath << std::endl;
        return false;
    }
}

void Tilemap::Unload() {
    if (isTextureLoaded) {
        UnloadTexture(tilesetTexture);
        isTextureLoaded = false;
        tilesetTexture = (Texture2D){ 0 };
    }
}

void Tilemap::ApplyRangeListToDatabase(const char* listStr, int flagType) {
    const char* ptr = listStr;

    while (*ptr != '\0') {
        while (*ptr == ' ' || *ptr == '\t' || *ptr == ',') {
            ptr++;
        }
        if (*ptr == '\0' || *ptr == '#') break;

        char* endPtr = nullptr;
        long startId = std::strtol(ptr, &endPtr, 10);
        if (endPtr == ptr) {
            ptr++;
            continue;
        }
        ptr = endPtr;

        long endId = startId;
        while (*ptr == ' ' || *ptr == '\t') ptr++;

        if (*ptr == '-') {
            ptr++;
            long parsedEnd = std::strtol(ptr, &endPtr, 10);
            if (endPtr != ptr) {
                endId = parsedEnd;
                ptr = endPtr;
            }
        }

        if (startId > endId) {
            long tmp = startId;
            startId = endId;
            endId = tmp;
        }

        for (long id = startId; id <= endId; ++id) {
            if (id >= 0 && id < 256) {
                if (flagType == TILE_FLAG_SOLID)     tileDatabase[id].isSolid = true;
                if (flagType == TILE_FLAG_CUTTABLE)  tileDatabase[id].isCuttable = true;
                if (flagType == TILE_FLAG_CHIPPABLE) tileDatabase[id].isChippable = true;
                if (flagType == TILE_FLAG_SHADOW)    tileDatabase[id].castsShadow = true;
            }
        }
    }
}

bool Tilemap::LoadTilesetConfig(const char* configPath) {
    std::ifstream fileStream(configPath);
    if (!fileStream.is_open()) {
        std::cerr << "Попередження: конфіг колізій не знайдено: " << configPath << std::endl;
        return false;
    }

    ResetTileDatabase();

    std::string line;
    std::string section = "";

    while (std::getline(fileStream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }

        if (section == "Collision") {
            size_t eqPos = line.find('=');
            if (eqPos == std::string::npos) continue;

            std::string key = line.substr(0, eqPos);
            std::string val = line.substr(eqPos + 1);

            if (key == "Solid") {
                ApplyRangeListToDatabase(val.c_str(), TILE_FLAG_SOLID);
            } else if (key == "Cuttable") {
                ApplyRangeListToDatabase(val.c_str(), TILE_FLAG_CUTTABLE);
            } else if (key == "Chippable") {
                ApplyRangeListToDatabase(val.c_str(), TILE_FLAG_CHIPPABLE);
            } else if (key == "Shadow") {
                ApplyRangeListToDatabase(val.c_str(), TILE_FLAG_SHADOW);
            }
        }
    }

    fileStream.close();
    RebuildSolidGrid();
    std::cout << "Конфіг тайлсету завантажено: " << configPath << std::endl;
    return true;
}

void Tilemap::RebuildSolidGrid() {
    for (int layer = 0; layer < LAYER_COUNT; ++layer) {
        for (int row = 0; row < MAX_MAP_HEIGHT; ++row) {
            for (int col = 0; col < MAX_MAP_WIDTH; ++col) {
                tileHp[layer][row][col] = 100;
                int tileId = tiles[layer][row][col];
                if (tileId == 0) {
                    solidGrid[layer][row][col] = (layer != LAYER_GROUND);
                } else if (tileId > 0 && tileId < 256) {
                    solidGrid[layer][row][col] = tileDatabase[tileId].isSolid;
                } else {
                    solidGrid[layer][row][col] = true;
                }
            }
        }
    }
}

bool Tilemap::LoadFromCmap(const char* filePath, WorldObjects* outObjects) {
    std::ifstream fileStream(filePath);
    if (!fileStream.is_open()) {
        std::cerr << "Помилка: не вдалося відкрити файл карти: " << filePath << std::endl;
        return false;
    }

    char mapDirectory[192];
    char mapStem[64];
    const char* slash = std::strrchr(filePath, '/');
    if (slash) {
        int length = (int)(slash - filePath + 1);
        if (length >= (int)sizeof(mapDirectory)) length = (int)sizeof(mapDirectory) - 1;
        std::memcpy(mapDirectory, filePath, (size_t)length);
        mapDirectory[length] = '\0';
    } else {
        mapDirectory[0] = '\0';
    }
    const char* baseName = slash ? slash + 1 : filePath;
    std::strncpy(mapStem, baseName, sizeof(mapStem) - 1);
    mapStem[sizeof(mapStem) - 1] = '\0';
    char* dot = std::strrchr(mapStem, '.');
    if (dot) *dot = '\0';

    std::string currentLine;
    std::string currentSection = "";
    mapWidth = 0;
    mapHeight = 0;
    memset(tiles, 0, sizeof(tiles));

    if (outObjects) {
        outObjects->Clear();
    }

    while (std::getline(fileStream, currentLine)) {
        if (!currentLine.empty() && currentLine.back() == '\r') currentLine.pop_back();
        if (currentLine.empty()) continue;

        if (currentLine.front() == '[' && currentLine.back() == ']') {
            currentSection = currentLine.substr(1, currentLine.size() - 2);
            continue;
        }

        if (currentSection == "Info") {
            size_t separatorPos = currentLine.find('=');
            if (separatorPos != std::string::npos) {
                std::string key = currentLine.substr(0, separatorPos);
                std::string value = currentLine.substr(separatorPos + 1);

                if (key == "MapName" || key == "Name") {
                    strncpy(prisonName, value.c_str(), sizeof(prisonName) - 1);
                    prisonName[sizeof(prisonName) - 1] = '\0';
                } else if (key == "Tileset") {
                    strncpy(tilesetName, value.c_str(), sizeof(tilesetName) - 1);
                    tilesetName[sizeof(tilesetName) - 1] = '\0';

                    char pathBuffer[256];
                    std::snprintf(pathBuffer, sizeof(pathBuffer), "%stiles.png", mapDirectory);
                    LoadTileset(pathBuffer);

                    std::snprintf(pathBuffer, sizeof(pathBuffer), "%s%s.cfg", mapDirectory, mapStem);
                    LoadTilesetConfig(pathBuffer);
                }
            }
        }
        else if (currentSection == "Tiles" ||
                 currentSection == "Vents" ||
                 currentSection == "Roof"  ||
                 currentSection == "Underground") {
            
            int targetLayer = LAYER_GROUND;
            if (currentSection == "Vents") {
                targetLayer = LAYER_VENTS;
            } else if (currentSection == "Roof") {
                targetLayer = LAYER_ROOF;
            } else if (currentSection == "Underground") {
                targetLayer = LAYER_UNDERGROUND;
            }

            size_t separatorPos = currentLine.find('=');
            if (separatorPos != std::string::npos) {
                int rowIndex = std::stoi(currentLine.substr(0, separatorPos));
                std::string tileDataString = currentLine.substr(separatorPos + 1);

                if (rowIndex < 0 || rowIndex >= MAX_MAP_HEIGHT) continue;

                std::stringstream stringStream(tileDataString);
                std::string tileToken;
                int columnIndex = 0;

                while (std::getline(stringStream, tileToken, '_')) {
                    if (tileToken.empty()) continue;

                    if (columnIndex < MAX_MAP_WIDTH) {
                        tiles[targetLayer][rowIndex][columnIndex] = std::stoi(tileToken);
                        columnIndex++;
                    }
                }

                if (columnIndex > mapWidth) mapWidth = columnIndex;
                if (rowIndex + 1 > mapHeight) mapHeight = rowIndex + 1;
            }
        }
        else if (currentSection == "Objects") {
            if (!outObjects) continue;

            size_t separatorPos = currentLine.find('=');
            if (separatorPos == std::string::npos) continue;

            int tileX = 0;
            int tileY = 0;
            int typeId = 0;
            int layer = 0;
            if (std::sscanf(currentLine.c_str() + separatorPos + 1, "%dx%dx%dx%d",
                            &tileX, &tileY, &typeId, &layer) == 4) {
                outObjects->AddObject(tileX, tileY, typeId, layer);
            }
        }
    }

    fileStream.close();
    RebuildSolidGrid();

    if (outObjects) {
        outObjects->LoadAtlas("assets/objects/objects.png", "assets/objects/objects.cfg");
        outObjects->ResolveOrientations(*this);

        for (int i = 0; i < outObjects->GetCount(); ++i) {
            const MapObject& obj = outObjects->GetByIndex(i);
            if (obj.layer == LAYER_VENTS && !outObjects->IsDefaultSolidType(obj.typeId)) {
                SetSolidAt(obj.tileX, obj.tileY, false, LAYER_VENTS);
            }
        }
    }

    std::cout << "Успішно завантажено оригінальну карту: \"" << prisonName << "\" ["
              << mapWidth << "x" << mapHeight << " тайлів, "
              << (outObjects ? outObjects->GetCount() : 0) << " об'єктів]" << std::endl;
    return true;
}

void Tilemap::Draw(int activeLayer, float alpha) const {
    if (activeLayer < 0 || activeLayer >= LAYER_COUNT) activeLayer = LAYER_GROUND;
    const int TILES_PER_COLUMN = 25;
    const int VOID_TILE_ID = 100;
    const float uvInset = 0.05f;

    Color tint = Fade(WHITE, alpha);

    for (int row = 0; row < mapHeight; ++row) {
        for (int column = 0; column < mapWidth; ++column) {
            int tileId = tiles[activeLayer][row][column];

            if (activeLayer == LAYER_VENTS && tileId == VOID_TILE_ID) {
                continue;
            }

            Rectangle destinationRectangle = {
                (float)(column * SCREEN_TILE_SIZE),
                (float)(row * SCREEN_TILE_SIZE),
                (float)SCREEN_TILE_SIZE,
                (float)SCREEN_TILE_SIZE
            };

            if (tileId == 0) {
                if (activeLayer == LAYER_GROUND && isTextureLoaded) {
                    Rectangle grassSource = {
                        (float)(1 * SOURCE_TILE_SIZE) + uvInset,
                        (float)(24 * SOURCE_TILE_SIZE) + uvInset,
                        (float)SOURCE_TILE_SIZE - uvInset * 2.0f,
                        (float)SOURCE_TILE_SIZE - uvInset * 2.0f
                    };
                    DrawTexturePro(tilesetTexture, grassSource, destinationRectangle, (Vector2){ 0, 0 }, 0.0f, tint);
                }
            } else {
                int atlasColumn = (tileId - 1) / TILES_PER_COLUMN;
                int atlasRow    = (tileId - 1) % TILES_PER_COLUMN;
                if (atlasColumn >= 4) atlasColumn = 3;

                Rectangle sourceRectangle = {
                    (float)(atlasColumn * SOURCE_TILE_SIZE) + uvInset,
                    (float)(atlasRow * SOURCE_TILE_SIZE) + uvInset,
                    (float)SOURCE_TILE_SIZE - uvInset * 2.0f,
                    (float)SOURCE_TILE_SIZE - uvInset * 2.0f
                };

                if (isTextureLoaded) {
                    DrawTexturePro(tilesetTexture, sourceRectangle, destinationRectangle, (Vector2){ 0, 0 }, 0.0f, tint);
                }

                // Візуалізація пошкодження стіни / решітки, якщо міцність зменшена
                int hp = tileHp[activeLayer][row][column];
                if (hp > 0 && hp < 100) {
                    float dmgRatio = 1.0f - (float)hp / 100.0f;
                    DrawRectangleRec(destinationRectangle, Fade(BLACK, 0.25f * dmgRatio * alpha));

                    int px = column * SCREEN_TILE_SIZE;
                    int py = row * SCREEN_TILE_SIZE;
                    DrawLine(px + 6, py + 6, px + 14, py + 15, Fade(BLACK, 0.75f * alpha));
                    if (dmgRatio > 0.35f) {
                        DrawLine(px + 14, py + 15, px + 24, py + 11, Fade(BLACK, 0.8f * alpha));
                        DrawLine(px + 14, py + 15, px + 11, py + 26, Fade(BLACK, 0.8f * alpha));
                    }
                    if (dmgRatio > 0.7f) {
                        DrawLine(px + 22, py + 5, px + 16, py + 18, Fade(BLACK, 0.85f * alpha));
                    }

                    DrawRectangle(px + 3, py + SCREEN_TILE_SIZE - 6, SCREEN_TILE_SIZE - 6, 3, Fade(BLACK, 0.7f * alpha));
                    DrawRectangle(px + 3, py + SCREEN_TILE_SIZE - 6, (int)((SCREEN_TILE_SIZE - 6) * (hp / 100.0f)), 3, Fade(ORANGE, alpha));
                }
            }
        }
    }
}

void Tilemap::DrawSolidDebug(int activeLayer) const {
    if (activeLayer < 0 || activeLayer >= LAYER_COUNT) activeLayer = LAYER_GROUND;

    for (int row = 0; row < mapHeight; ++row) {
        for (int col = 0; col < mapWidth; ++col) {
            if (solidGrid[activeLayer][row][col]) {
                DrawRectangleLines(
                    col * SCREEN_TILE_SIZE,
                    row * SCREEN_TILE_SIZE,
                    SCREEN_TILE_SIZE,
                    SCREEN_TILE_SIZE,
                    Fade(RED, 0.7f)
                );
            }
        }
    }
}

bool Tilemap::IsSolidAt(int gridColumn, int gridRow, int layer) const {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) {
        return true;
    }
    return solidGrid[layer][gridRow][gridColumn];
}

void Tilemap::SetSolidAt(int gridColumn, int gridRow, bool solid, int layer) {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) {
        return;
    }
    solidGrid[layer][gridRow][gridColumn] = solid;
}

bool Tilemap::CheckCollisionAABB(Rectangle box, int layer) const {
    int leftTile   = (int)(box.x / SCREEN_TILE_SIZE);
    int rightTile  = (int)((box.x + box.width - 0.01f) / SCREEN_TILE_SIZE);
    int topTile    = (int)(box.y / SCREEN_TILE_SIZE);
    int bottomTile = (int)((box.y + box.height - 0.01f) / SCREEN_TILE_SIZE);

    for (int row = topTile; row <= bottomTile; ++row) {
        for (int col = leftTile; col <= rightTile; ++col) {
            if (IsSolidAt(col, row, layer)) {
                return true;
            }
        }
    }
    return false;
}

bool Tilemap::CastsShadowAt(int gridColumn, int gridRow, int layer) const {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) {
        return true;
    }
    int tileId = tiles[layer][gridRow][gridColumn];
    if (tileId > 0 && tileId < 256) {
        return tileDatabase[tileId].castsShadow;
    }
    return false;
}

bool Tilemap::IsChippableAt(int gridColumn, int gridRow, int layer) const {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) return false;
    int tileId = tiles[layer][gridRow][gridColumn];
    return (tileId > 0 && tileId < 256) ? tileDatabase[tileId].isChippable : false;
}

bool Tilemap::IsCuttableAt(int gridColumn, int gridRow, int layer) const {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) return false;
    int tileId = tiles[layer][gridRow][gridColumn];
    return (tileId > 0 && tileId < 256) ? tileDatabase[tileId].isCuttable : false;
}

int Tilemap::GetTileIdAt(int gridColumn, int gridRow, int layer) const {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) return 0;
    return tiles[layer][gridRow][gridColumn];
}

int Tilemap::GetTileHpAt(int gridColumn, int gridRow, int layer) const {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) return 0;
    return tileHp[layer][gridRow][gridColumn];
}

bool Tilemap::DamageTile(int gridColumn, int gridRow, int layer, int damage, int brokenTileId) {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) return false;
    if (damage <= 0) return false;

    int& hp = tileHp[layer][gridRow][gridColumn];
    if (hp <= 0) return false;

    hp -= damage;
    if (hp <= 0) {
        hp = 0;
        tiles[layer][gridRow][gridColumn] = brokenTileId;
        solidGrid[layer][gridRow][gridColumn] = false;
    }
    return true;
}

void Tilemap::SetTileState(int gridColumn, int gridRow, int layer, int tileId, int hp, bool isSolid) {
    if (layer < 0 || layer >= LAYER_COUNT) layer = LAYER_GROUND;
    if (gridColumn < 0 || gridColumn >= mapWidth || gridRow < 0 || gridRow >= mapHeight) return;

    tiles[layer][gridRow][gridColumn] = tileId;
    tileHp[layer][gridRow][gridColumn] = hp;
    solidGrid[layer][gridRow][gridColumn] = isSolid;
}