#include "WorldObjects.hpp"
#include "Entity.hpp"
#include "ItemDatabase.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>

WorldObjects::WorldObjects() {
    objectCount = 0;
    isTextureLoaded = false;
    objectsTexture = (Texture2D){ 0 };
    memset(spriteSets, 0, sizeof(spriteSets));
    memset(anchorBottom, 0, sizeof(anchorBottom));
    memset(defaultSolid, 0, sizeof(defaultSolid));
    memset(doorTypes, 0, sizeof(doorTypes));
    memset(climbableTypes, 0, sizeof(climbableTypes));
    memset(unscrewableTypes, 0, sizeof(unscrewableTypes));
    memset(objects, 0, sizeof(objects));
    memset(animatedTypes, 0, sizeof(animatedTypes));
    memset(actionAnimatedTypes, 0, sizeof(actionAnimatedTypes));

    for (int i = 0; i < 256; ++i) {
        animFrameDuration[i] = 0.15f;
    }
}

WorldObjects::~WorldObjects() {
    Unload();
}

void WorldObjects::Clear() {
    objectCount = 0;
    memset(objects, 0, sizeof(objects));
}

void WorldObjects::Unload() {
    if (isTextureLoaded) {
        UnloadTexture(objectsTexture);
        isTextureLoaded = false;
        objectsTexture = (Texture2D){ 0 };
    }
}

void WorldObjects::ParseRangeList(const char* listStr, bool targetArray[256]) {
    const char* ptr = listStr;
    while (*ptr != '\0') {
        while (*ptr == ' ' || *ptr == '\t' || *ptr == ',') ptr++;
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
                targetArray[id] = true;
            }
        }
    }
}

bool WorldObjects::IsDoorType(int typeId) const {
    return (typeId >= 0 && typeId < 256) ? doorTypes[typeId] : false;
}

bool WorldObjects::IsDefaultSolidType(int typeId) const {
    if (typeId < 0 || typeId >= 256) return false;
    return doorTypes[typeId] || defaultSolid[typeId];
}

bool WorldObjects::IsClimbableType(int typeId) const {
    return (typeId >= 0 && typeId < 256) ? climbableTypes[typeId] : false;
}

bool WorldObjects::IsUnscrewableType(int typeId) const {
    return (typeId >= 0 && typeId < 256) ? unscrewableTypes[typeId] : false;
}

bool WorldObjects::IsCuttableType(int typeId) const {
    return (typeId >= 0 && typeId < 256) ? cuttableTypes[typeId] : false;
}

bool WorldObjects::LoadAtlas(const char* texturePath, const char* configPath) {
    Unload();
    memset(spriteSets, 0, sizeof(spriteSets));
    memset(anchorBottom, 0, sizeof(anchorBottom));
    memset(defaultSolid, 0, sizeof(defaultSolid));
    memset(doorTypes, 0, sizeof(doorTypes));
    memset(climbableTypes, 0, sizeof(climbableTypes));
    memset(unscrewableTypes, 0, sizeof(unscrewableTypes));
    memset(cuttableTypes, 0, sizeof(cuttableTypes));
    memset(animSequences, 0, sizeof(animSequences));

    for (int i = 0; i < 256; ++i) {
        animFrameDuration[i] = 0.15f;
    }

    objectsTexture = LoadTexture(texturePath);
    isTextureLoaded = (objectsTexture.id > 0);
    if (!isTextureLoaded) {
        std::cerr << "Попередження: атлас об'єктів не знайдено: " << texturePath << std::endl;
        return false;
    }

    std::ifstream cfg(configPath);
    if (!cfg.is_open()) {
        std::cerr << "Попередження: конфіг об'єктів не знайдено: " << configPath << std::endl;
        return false;
    }

    std::string line;
    std::string section = "";
    int loadedCount = 0;

    while (std::getline(cfg, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }

        if (section == "AnchorBottom") {
            if (line.rfind("Ids=", 0) == 0) {
                ParseRangeList(line.c_str() + 4, anchorBottom);
            }
        }
        else if (section == "Collision") {
            if (line.rfind("Solid=", 0) == 0) {
                ParseRangeList(line.c_str() + 6, defaultSolid);
            } else if (line.rfind("Doors=", 0) == 0) {
                ParseRangeList(line.c_str() + 6, doorTypes);
            } else if (line.rfind("Climbable=", 0) == 0) {
                ParseRangeList(line.c_str() + 10, climbableTypes);
            } else if (line.rfind("Unscrewable=", 0) == 0) {
                ParseRangeList(line.c_str() + 12, unscrewableTypes);
            } else if (line.rfind("Cuttable=", 0) == 0) {
                ParseRangeList(line.c_str() + 9, cuttableTypes);
            }
        }
        else if (section == "Animation") {
            if (line.rfind("Animated=", 0) == 0) {
                ParseRangeList(line.c_str() + 9, animatedTypes);
            } else if (line.rfind("ActionAnimated=", 0) == 0) {
                ParseRangeList(line.c_str() + 15, actionAnimatedTypes);
            } else if (line.rfind("Seq_", 0) == 0) {
                int typeId = 0;
                const char* eq = std::strchr(line.c_str(), '=');
                if (eq && std::sscanf(line.c_str(), "Seq_%d=", &typeId) == 1 &&
                    typeId >= 0 && typeId < 256) {
                    const char* ptr = eq + 1;
                    int len = 0;
                    while (*ptr != '\0' && len < 32) {
                        while (*ptr == ' ' || *ptr == '\t' || *ptr == ',') ptr++;
                        if (*ptr == '\0' || *ptr == '#') break;
                        char* endPtr = nullptr;
                        long val = std::strtol(ptr, &endPtr, 10);
                        if (endPtr == ptr) break;
                        animSequences[typeId].frames[len++] = (int)val;
                        ptr = endPtr;
                    }
                    animSequences[typeId].length = len;
                }
            } else if (line.rfind("Speed_", 0) == 0) {
                int typeId = 0;
                float speed = 0.15f;
                if (std::sscanf(line.c_str(), "Speed_%d=%f", &typeId, &speed) == 2 &&
                    typeId >= 0 && typeId < 256 && speed > 0.01f) {
                    animFrameDuration[typeId] = speed;
                }
            }
            
        }
        else if (section == "Sprites") {
            int typeId = 0, dir = 0, frame = 0, x = 0, y = 0, w = 0, h = 0;
            if (std::sscanf(line.c_str(), "%d_%d_%d=%d_%d_%d_%d",
                            &typeId, &dir, &frame, &x, &y, &w, &h) == 7) {
                if (typeId >= 0 && typeId < 256 &&
                    dir >= 0 && dir < OBJ_DIR_COUNT &&
                    frame >= 0 && frame < 16) {
                    spriteSets[typeId].dirs[dir].frames[frame] = (Rectangle){
                        (float)x, (float)y, (float)w, (float)h
                    };
                    if (frame + 1 > spriteSets[typeId].dirs[dir].frameCount) {
                        spriteSets[typeId].dirs[dir].frameCount = frame + 1;
                    }
                    loadedCount++;
                }
            }
        }
    }

    if (GREEN_DOOR_BASE_ID >= 0 && GREEN_DOOR_BASE_ID < 256) {
        for (int i = 0; i < GREEN_DOOR_IDS_COUNT; ++i) {
            int id = GREEN_DOOR_IDS[i];
            if (id >= 0 && id < 256 && id != GREEN_DOOR_BASE_ID) {
                if (spriteSets[id].dirs[0].frameCount == 0) {
                    spriteSets[id] = spriteSets[GREEN_DOOR_BASE_ID];
                }
            }
        }
    }

    std::cout << "DEBUG GREEN DOORS: 27 frames=" << spriteSets[27].dirs[0].frameCount
              << ", 28 frames=" << spriteSets[28].dirs[0].frameCount
              << ", 29 frames=" << spriteSets[29].dirs[0].frameCount << std::endl;

    for (int i = 0; i < objectCount; ++i) {
        objects[i].isSolid = IsDefaultSolidType(objects[i].typeId);
    }

    std::cout << "Атлас об'єктів завантажено: " << loadedCount << " спрайтів" << std::endl;
    return true;
}

bool WorldObjects::AddObject(int tileX, int tileY, int typeId, int layer) {
    if (objectCount >= MAX_OBJECTS) return false;

    if (typeId == 54) typeId = 1;
    else if (typeId == 55) typeId = 9;

    MapObject& obj = objects[objectCount++];
    obj.tileX = tileX;
    obj.tileY = tileY;
    obj.typeId = typeId;
    obj.layer = layer;
    obj.dir = OBJ_DIR_DOWN;
    obj.currentFrame = 0;
    obj.animStep = 0;
    obj.state = 0;
    obj.integrity = 100;
    obj.animTimer = 0.0f;
    obj.isOpen = false;
    obj.isSolid = IsDefaultSolidType(typeId);
    obj.isCarried = false;
    return true;
}

void WorldObjects::ResolveOrientations(const Tilemap& map) {
    for (int i = 0; i < objectCount; ++i) {
        MapObject& obj = objects[i];
        obj.dir = OBJ_DIR_DOWN;
        obj.currentFrame = 0;

        bool wallLeft   = map.IsSolidAt(obj.tileX - 1, obj.tileY, obj.layer);
        bool wallRight  = map.IsSolidAt(obj.tileX + 1, obj.tileY, obj.layer);
        bool wallTop    = map.IsSolidAt(obj.tileX, obj.tileY - 1, obj.layer);
        bool wallBottom = map.IsSolidAt(obj.tileX, obj.tileY + 1, obj.layer);

        if (obj.typeId == 3) {
            if (wallRight && !wallLeft) {
                obj.dir = OBJ_DIR_LEFT;
            } else if (wallLeft && !wallRight) {
                obj.dir = OBJ_DIR_RIGHT;
            }
        }
        else if (obj.typeId == 51) {
            if ((wallTop && wallBottom) || ((wallTop || wallBottom) && !wallLeft && !wallRight)) {
                obj.dir = OBJ_DIR_RIGHT;
            } else {
                obj.dir = OBJ_DIR_DOWN;
            }
        }
    }
}

uint8_t WorldObjects::GetRequiredDoorKeyMask(int typeId) const {
    if (typeId == 24) return KEY_MASK_YELLOW;
    if (typeId == 25) return KEY_MASK_PURPLE;
    if (typeId == 26) return KEY_MASK_ORANGE;
    if (typeId == 30) return KEY_MASK_RED;
    if (typeId == 75) return KEY_MASK_WHITE;
    if (IsGreenDoor(typeId)) return KEY_MASK_GREEN;
    return KEY_MASK_NONE;
}

void WorldObjects::Update(float deltaTime, const Entity* entities, int entityCount, const ItemDatabase* itemDb) {
    const float scale = (float)SCREEN_TILE_SIZE / (float)SOURCE_TILE_SIZE;

    for (int i = 0; i < objectCount; ++i) {
        MapObject& obj = objects[i];
        if (obj.typeId < 0 || obj.typeId >= 256) continue;

        if (IsDoorType(obj.typeId)) {
            bool someonePassingThrough = false;

            if (entities != nullptr && entityCount > 0) {
                uint8_t requiredKey = GetRequiredDoorKeyMask(obj.typeId);

                float colW = (float)SCREEN_TILE_SIZE;
                float colH = (float)SCREEN_TILE_SIZE;
                int spriteTypeId = IsGreenDoor(obj.typeId) ? GREEN_DOOR_BASE_ID : obj.typeId;
                if (spriteTypeId >= 0 && spriteTypeId < 256 && !anchorBottom[spriteTypeId]) {
                    int dir = (spriteSets[spriteTypeId].dirs[obj.dir].frameCount > 0) ? obj.dir : OBJ_DIR_DOWN;
                    const ObjectAnimClip& clip = spriteSets[spriteTypeId].dirs[dir];
                    if (clip.frameCount > 0) {
                        if (clip.frames[0].width > 0.0f)  colW = clip.frames[0].width * scale;
                        if (clip.frames[0].height > 0.0f) colH = clip.frames[0].height * scale;
                    }
                }

                Rectangle doorZone = {
                    (float)(obj.tileX * SCREEN_TILE_SIZE),
                    (float)(obj.tileY * SCREEN_TILE_SIZE),
                    colW,
                    colH
                };

                for (int e = 0; e < entityCount; ++e) {
                    const Entity& ent = entities[e];
                    if (!ent.isActive || ent.currentLayer != obj.layer) continue;

                    // Дотик до стіни не рахується, але й до середини проходу доходити не треба:
                    // досить заступити в двері приблизно на 4 пікселі.
                    const float enterInset = 4.0f;
                    float probeW = ent.transform.size.x - enterInset * 2.0f;
                    float probeH = ent.transform.size.y - enterInset * 2.0f;
                    if (probeW < 1.0f) probeW = 1.0f;
                    if (probeH < 1.0f) probeH = 1.0f;
                    Rectangle probe = {
                        ent.transform.position.x + (ent.transform.size.x - probeW) * 0.5f,
                        ent.transform.position.y + (ent.transform.size.y - probeH) * 0.5f,
                        probeW,
                        probeH
                    };
                    if (!CheckCollisionRecs(probe, doorZone)) continue;

                    bool hasAccess = (ent.controller == CONTROLLER_AI) || (requiredKey == KEY_MASK_NONE);
                    if (!hasAccess && ent.hasInventory && itemDb != nullptr) {
                        hasAccess = ((itemDb->GetInventoryKeyMask(ent.inventory) & requiredKey) != 0);
                    }

                    if (hasAccess) {
                        someonePassingThrough = true;
                        break;
                    }
                }
            }

            obj.isOpen = someonePassingThrough;
            obj.currentFrame = obj.isOpen ? 1 : 0;
            obj.isSolid = true;
        }
        else if (IsUnscrewableType(obj.typeId) || IsCuttableType(obj.typeId)) {
            obj.currentFrame = obj.isOpen ? 1 : 0;
            if (IsDefaultSolidType(obj.typeId)) {
                obj.isSolid = !obj.isOpen;
            }
        }
        else if (IsAnimatedType(obj.typeId) || IsActionAnimatedType(obj.typeId)) {
            if (IsActionAnimatedType(obj.typeId) && !obj.isOpen) {
                obj.currentFrame = 0;
                obj.animStep = 0;
                obj.animTimer = 0.0f;
                continue;
            }

            int dir = obj.dir;
            if (spriteSets[obj.typeId].dirs[dir].frameCount == 0) {
                dir = OBJ_DIR_DOWN;
            }

            int count = spriteSets[obj.typeId].dirs[dir].frameCount;
            const ObjectAnimSequence& seq = animSequences[obj.typeId];
            float frameDuration = animFrameDuration[obj.typeId];

            if (seq.length > 0) {
                obj.animTimer += deltaTime;
                if (obj.animTimer >= frameDuration) {
                    obj.animTimer -= frameDuration;
                    obj.animStep = (obj.animStep + 1) % seq.length;
                }
                int frame = seq.frames[obj.animStep];
                obj.currentFrame = (frame >= 0 && frame < count) ? frame : 0;
            }
            else if (count > 1) {
                obj.animTimer += deltaTime;
                if (obj.animTimer >= frameDuration) {
                    obj.animTimer -= frameDuration;
                    obj.currentFrame = (obj.currentFrame + 1) % count;
                }
            }
        }
    }
}

void WorldObjects::Draw(int activeLayer) const {
    if (!isTextureLoaded) return;
    if (activeLayer < 0 || activeLayer >= Tilemap::LAYER_COUNT) activeLayer = Tilemap::LAYER_GROUND;

    const float scale = (float)SCREEN_TILE_SIZE / (float)SOURCE_TILE_SIZE;

    for (int i = 0; i < objectCount; ++i) {
        const MapObject& obj = objects[i];
        if (obj.layer != activeLayer || obj.isCarried) continue;
        if (obj.typeId < 0 || obj.typeId >= 256) continue;

        // Як у The Escapists: спрайт дверей зникає, поки хтось у проході, і повертається, коли вийшли.
        if (IsDoorType(obj.typeId) && obj.isOpen) continue;

        int spriteTypeId = obj.typeId;
        if (IsGreenDoor(obj.typeId) &&
            GREEN_DOOR_BASE_ID >= 0 && GREEN_DOOR_BASE_ID < 256 &&
            spriteSets[GREEN_DOOR_BASE_ID].dirs[0].frameCount > 0) {
            spriteTypeId = GREEN_DOOR_BASE_ID;
        }

        const ObjectSpriteSet& set = spriteSets[spriteTypeId];
        int dir = obj.dir;
        if (set.dirs[dir].frameCount == 0) {
            dir = OBJ_DIR_DOWN;
        }

        const ObjectAnimClip& clip = set.dirs[dir];
        if (clip.frameCount == 0) continue;

        int frameIdx = obj.currentFrame;
        if (frameIdx < 0 || frameIdx >= clip.frameCount) frameIdx = 0;

        Rectangle src = clip.frames[frameIdx];
        float dstW = src.width * scale;
        float dstH = src.height * scale;

        float drawX = (float)(obj.tileX * SCREEN_TILE_SIZE);
        float drawY = (float)(obj.tileY * SCREEN_TILE_SIZE);

        if (obj.typeId == 49) {
            drawX = (float)(obj.tileX * SCREEN_TILE_SIZE) + ((float)SCREEN_TILE_SIZE - dstW) * 0.5f;
            drawY = (float)(obj.tileY * SCREEN_TILE_SIZE) + ((float)SCREEN_TILE_SIZE - dstH) * 0.5f;
            Rectangle dst = { drawX, drawY, dstW, dstH };

            BeginBlendMode(BLEND_ADDITIVE);
            DrawTexturePro(objectsTexture, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, Fade(WHITE, 0.35f));
            EndBlendMode();
            continue;
        }

        if (anchorBottom[spriteTypeId]) {
            drawY = (float)((obj.tileY + 1) * SCREEN_TILE_SIZE) - dstH;
        }

        Rectangle dst = { drawX, drawY, dstW, dstH };

        DrawTexturePro(objectsTexture, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }
}

void WorldObjects::DrawCarriedOverhead(const Entity& carrier) const {
    if (!isTextureLoaded) return;

    for (int i = 0; i < objectCount; ++i) {
        const MapObject& obj = objects[i];
        if (!obj.isCarried || obj.typeId < 0 || obj.typeId >= 256) continue;

        const ObjectSpriteSet& set = spriteSets[obj.typeId];
        int dir = (set.dirs[obj.dir].frameCount > 0) ? obj.dir : OBJ_DIR_DOWN;
        const ObjectAnimClip& clip = set.dirs[dir];
        if (clip.frameCount == 0) continue;

        int frameIdx = (obj.currentFrame >= 0 && obj.currentFrame < clip.frameCount) ? obj.currentFrame : 0;
        Rectangle src = clip.frames[frameIdx];
        const float scale = (float)SCREEN_TILE_SIZE / (float)SOURCE_TILE_SIZE;
        float dstW = src.width * scale;
        float dstH = src.height * scale;

        float centerX = carrier.transform.position.x + carrier.transform.size.x * 0.5f;
        float feetY = carrier.transform.position.y + carrier.transform.size.y;
        float headTop = feetY - 64.0f;
        float drawX = centerX - dstW * 0.5f;
        float drawY = headTop - dstH + 16.0f;

        Rectangle dst = { drawX, drawY, dstW, dstH };
        DrawTexturePro(objectsTexture, src, dst, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        return;
    }
}

void WorldObjects::DrawDebug(int activeLayer) const {
    if (activeLayer < 0 || activeLayer >= Tilemap::LAYER_COUNT) activeLayer = Tilemap::LAYER_GROUND;

    for (int i = 0; i < objectCount; ++i) {
        const MapObject& obj = objects[i];
        if (obj.layer != activeLayer || obj.isCarried) continue;

        float px = (float)(obj.tileX * SCREEN_TILE_SIZE);
        float py = (float)(obj.tileY * SCREEN_TILE_SIZE);

        Color markerColor = Fade(YELLOW, 0.35f);
        if (IsDoorType(obj.typeId)) {
            markerColor = Fade(SKYBLUE, 0.65f);
        } else if (IsClimbableType(obj.typeId)) {
            markerColor = Fade(ORANGE, 0.65f);
        } else if (IsUnscrewableType(obj.typeId) || IsCuttableType(obj.typeId)) {
            markerColor = Fade(PURPLE, 0.65f);
        } else if (obj.typeId == 50 || obj.typeId == 51 || obj.typeId == 52 || obj.typeId == 53) {
            markerColor = Fade(BROWN, 0.65f);
        } else if (obj.typeId == 61) {
            markerColor = Fade(LIME, 0.7f);
        }

        int boxW = SCREEN_TILE_SIZE;
        int boxH = SCREEN_TILE_SIZE;
        if (obj.typeId >= 0 && obj.typeId < 256 && obj.isSolid && !anchorBottom[obj.typeId]) {
            int dir = (spriteSets[obj.typeId].dirs[obj.dir].frameCount > 0) ? obj.dir : OBJ_DIR_DOWN;
            if (spriteSets[obj.typeId].dirs[dir].frameCount > 0) {
                const float scale = (float)SCREEN_TILE_SIZE / (float)SOURCE_TILE_SIZE;
                boxW = (int)(spriteSets[obj.typeId].dirs[dir].frames[0].width * scale);
                boxH = (int)(spriteSets[obj.typeId].dirs[dir].frames[0].height * scale);
            }
        }

        DrawRectangle((int)px + 4, (int)py + 4, boxW - 8, boxH - 8, markerColor);
        DrawText(TextFormat("%d", obj.typeId), (int)px + 6, (int)py + 10, 10, WHITE);
    }
}

bool WorldObjects::CheckCollisionAABB(Rectangle box, int layer, uint8_t keyMask, bool isAI) const {
    if (layer < 0 || layer >= Tilemap::LAYER_COUNT) layer = Tilemap::LAYER_GROUND;

    const float scale = (float)SCREEN_TILE_SIZE / (float)SOURCE_TILE_SIZE;

    for (int i = 0; i < objectCount; ++i) {
        const MapObject& obj = objects[i];
        if (obj.layer != layer || !obj.isSolid || obj.isCarried) continue;

        if (IsDoorType(obj.typeId)) {
            uint8_t requiredKey = GetRequiredDoorKeyMask(obj.typeId);
            if (isAI || requiredKey == KEY_MASK_NONE || (keyMask & requiredKey) != 0) {
                continue;
            }
        }

        float colW = (float)SCREEN_TILE_SIZE;
        float colH = (float)SCREEN_TILE_SIZE;

        int spriteTypeId = obj.typeId;
        if (IsGreenDoor(obj.typeId) &&
            GREEN_DOOR_BASE_ID >= 0 && GREEN_DOOR_BASE_ID < 256 &&
            spriteSets[GREEN_DOOR_BASE_ID].dirs[0].frameCount > 0) {
            spriteTypeId = GREEN_DOOR_BASE_ID;
        }

        if (spriteTypeId >= 0 && spriteTypeId < 256 && !anchorBottom[spriteTypeId]) {
            int dir = obj.dir;
            if (spriteSets[spriteTypeId].dirs[dir].frameCount == 0) {
                dir = OBJ_DIR_DOWN;
            }
            const ObjectAnimClip& clip = spriteSets[spriteTypeId].dirs[dir];
            if (clip.frameCount > 0) {
                int frameIdx = (obj.currentFrame >= 0 && obj.currentFrame < clip.frameCount) ? obj.currentFrame : 0;
                Rectangle src = clip.frames[frameIdx];
                if (src.width > 0.0f)  colW = src.width * scale;
                if (src.height > 0.0f) colH = src.height * scale;
            }
        }

        Rectangle objRect = {
            (float)(obj.tileX * SCREEN_TILE_SIZE),
            (float)(obj.tileY * SCREEN_TILE_SIZE),
            colW,
            colH
        };

        if (CheckCollisionRecs(box, objRect)) {
            return true;
        }
    }
    return false;
}

bool WorldObjects::FindClimbableOverlapping(Rectangle box, int* outTileX, int* outTileY) const {
    for (int i = 0; i < objectCount; ++i) {
        const MapObject& obj = objects[i];
        if (obj.layer != Tilemap::LAYER_GROUND || obj.isCarried || !IsClimbableType(obj.typeId)) continue;

        Rectangle tile = {
            (float)(obj.tileX * SCREEN_TILE_SIZE),
            (float)(obj.tileY * SCREEN_TILE_SIZE),
            (float)SCREEN_TILE_SIZE,
            (float)SCREEN_TILE_SIZE
        };
        if (!CheckCollisionRecs(box, tile)) continue;

        if (outTileX) *outTileX = obj.tileX;
        if (outTileY) *outTileY = obj.tileY;
        return true;
    }
    return false;
}

MapObject* WorldObjects::FindCarriedObject() {
    for (int i = 0; i < objectCount; ++i) {
        if (objects[i].isCarried) return &objects[i];
    }
    return nullptr;
}

MapObject* WorldObjects::GetObjectAt(int tileX, int tileY, int layer) {
    for (int i = 0; i < objectCount; ++i) {
        if (!objects[i].isCarried &&
            objects[i].layer == layer &&
            objects[i].tileX == tileX &&
            objects[i].tileY == tileY) {
            return &objects[i];
        }
    }
    return nullptr;
}

const MapObject* WorldObjects::GetObjectAt(int tileX, int tileY, int layer) const {
    for (int i = 0; i < objectCount; ++i) {
        if (!objects[i].isCarried &&
            objects[i].layer == layer &&
            objects[i].tileX == tileX &&
            objects[i].tileY == tileY) {
            return &objects[i];
        }
    }
    return nullptr;
}

bool WorldObjects::IsAnimatedType(int typeId) const {
    return (typeId >= 0 && typeId < 256) ? animatedTypes[typeId] : false;
}

bool WorldObjects::IsActionAnimatedType(int typeId) const {
    return (typeId >= 0 && typeId < 256) ? actionAnimatedTypes[typeId] : false;
}