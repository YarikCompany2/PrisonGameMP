#include "ItemDatabase.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <string>

ItemDatabase::ItemDatabase() {
    memset(items, 0, sizeof(items));
    atlasTexture = (Texture2D){ 0 };
    isTextureLoaded = false;
}

ItemDatabase::~ItemDatabase() {
    Unload();
}

void ItemDatabase::Unload() {
    if (isTextureLoaded) {
        UnloadTexture(atlasTexture);
        atlasTexture = (Texture2D){ 0 };
        isTextureLoaded = false;
    }
}

bool ItemDatabase::Load(const char* texturePath, const char* configPath) {
    Unload();
    memset(items, 0, sizeof(items));

    if (FileExists(texturePath)) {
        Image img = LoadImage(texturePath);
        if (img.data != nullptr) {
            ImageColorReplace(&img, WHITE, BLANK);
            atlasTexture = LoadTextureFromImage(img);
            UnloadImage(img);
            isTextureLoaded = (atlasTexture.id > 0);
            if (isTextureLoaded) {
                SetTextureFilter(atlasTexture, TEXTURE_FILTER_POINT);
            }
        }
    }

    std::ifstream file(configPath);
    if (!file.is_open()) {
        std::cerr << "Попередження: не знайдено конфіг предметів: " << configPath << std::endl;
        return false;
    }

    std::string line;
    int currentId = -1;

    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        if (line.front() == '[' && line.back() == ']') {
            int parsedId = std::atoi(line.substr(1, line.size() - 2).c_str());
            if (parsedId > 0 && parsedId < MAX_ITEMS) {
                currentId = parsedId;
                items[currentId].id = currentId;
                items[currentId].category = ITEM_CAT_ITEM;
                items[currentId].animSpeed = 0.22f;
                items[currentId].frameCount = 0;
                items[currentId].durabilityCost = 10;
                std::snprintf(items[currentId].name, sizeof(items[currentId].name), "Item #%d", currentId);
            } else {
                currentId = -1;
            }
            continue;
        }

        if (currentId <= 0) continue;

        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;

        std::string key = line.substr(0, eq);
        std::string val = line.substr(eq + 1);

        if (key == "Name") {
            std::strncpy(items[currentId].name, val.c_str(), sizeof(items[currentId].name) - 1);
            items[currentId].name[sizeof(items[currentId].name) - 1] = '\0';
        } else if (key == "Category") {
            if (val == "Weapon")      items[currentId].category = ITEM_CAT_WEAPON;
            else if (val == "Outfit") items[currentId].category = ITEM_CAT_OUTFIT;
            else if (val == "Tool")   items[currentId].category = ITEM_CAT_TOOL;
            else if (val == "Key")    items[currentId].category = ITEM_CAT_KEY;
            else                      items[currentId].category = ITEM_CAT_ITEM;
        } else if (key == "KeyColor") {
            if (val == "Purple")      items[currentId].keyMask = KEY_MASK_PURPLE;
            else if (val == "Orange") items[currentId].keyMask = KEY_MASK_ORANGE;
            else if (val == "Red")    items[currentId].keyMask = KEY_MASK_RED;
            else if (val == "Yellow") items[currentId].keyMask = KEY_MASK_YELLOW;
            else if (val == "Green")  items[currentId].keyMask = KEY_MASK_GREEN;
            else if (val == "White")  items[currentId].keyMask = KEY_MASK_WHITE;
            else if (val == "All")    items[currentId].keyMask = KEY_MASK_ALL;
        } else if (key == "ActionType") {
            if (val == "ChipWall")      items[currentId].actionType = TOOL_ACTION_CHIP_WALL;
            else if (val == "CutFence") items[currentId].actionType = TOOL_ACTION_CUT_FENCE;
            else if (val == "DigFloor") items[currentId].actionType = TOOL_ACTION_DIG_FLOOR;
            else if (val == "Unscrew")  items[currentId].actionType = TOOL_ACTION_UNSCREW;
        } else if (key == "ToolPower") {
            items[currentId].toolPower = std::atoi(val.c_str());
        } else if (key == "DurabilityCost") {
            items[currentId].durabilityCost = std::atoi(val.c_str());
        } else if (key == "Contraband") {
            items[currentId].isContraband = (std::atoi(val.c_str()) != 0);
        } else if (key == "BlocksContraband") {
            items[currentId].blocksContraband = (std::atoi(val.c_str()) != 0);
        } else if (key == "Damage") {
            int dmg = std::atoi(val.c_str());
            if (dmg < 1) dmg = 1;
            if (dmg > 5) dmg = 5;
            items[currentId].damage = dmg;
        } else if (key == "Defense") {
            items[currentId].defense = std::atoi(val.c_str());
        } else if (key == "MaxDurability") {
            items[currentId].maxDurability = std::atoi(val.c_str());
        } else if (key == "AnimSpeed") {
            items[currentId].animSpeed = (float)std::atof(val.c_str());
            if (items[currentId].animSpeed <= 0.01f) items[currentId].animSpeed = 0.22f;
        } else if (key == "Frames" || key == "Sprite") {
            items[currentId].frameCount = 0;
            const char* ptr = val.c_str();
            while (*ptr != '\0' && items[currentId].frameCount < ItemDefinition::MAX_FRAMES) {
                while (*ptr == ' ' || *ptr == '|' || *ptr == '\t') ptr++;
                if (*ptr == '\0') break;

                float x = 0, y = 0, w = 16, h = 16;
                if (std::sscanf(ptr, "%f,%f,%f,%f", &x, &y, &w, &h) == 4) {
                    items[currentId].frames[items[currentId].frameCount++] = (Rectangle){ x, y, w, h };
                    items[currentId].hasCustomSprite = true;
                }
                while (*ptr != '\0' && *ptr != '|') ptr++;
            }
        }
    }

    std::cout << "Базу предметів завантажено: " << configPath << std::endl;
    return true;
}

const ItemDefinition* ItemDatabase::GetItem(int itemId) const {
    if (itemId <= 0 || itemId >= MAX_ITEMS) return nullptr;
    if (items[itemId].id == 0) return nullptr;
    return &items[itemId];
}

uint8_t ItemDatabase::GetInventoryKeyMask(const InventoryComponent& inv) const {
    uint8_t mask = KEY_MASK_NONE;
    for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
        const ItemDefinition* def = GetItem(inv.slots[i].itemId);
        if (def) {
            mask |= def->keyMask;
        }
    }
    return mask;
}

bool ItemDatabase::HasContraband(const InventoryComponent& inv) const {
    bool hasIllegal = false;
    bool hasBlocker = false;

    for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
        const ItemDefinition* def = GetItem(inv.slots[i].itemId);
        if (!def) continue;
        if (def->blocksContraband) hasBlocker = true;
        if (def->isContraband) hasIllegal = true;
    }

    if (!hasIllegal && inv.equippedWeapon.itemId > 0) {
        const ItemDefinition* wDef = GetItem(inv.equippedWeapon.itemId);
        if (wDef && wDef->isContraband) hasIllegal = true;
    }

    if (hasBlocker) return false;
    return hasIllegal;
}

void ItemDatabase::DrawItemIcon(int itemId, Rectangle destRect, float alpha) const {
    const ItemDefinition* def = GetItem(itemId);
    if (!def) return;

    if (isTextureLoaded && def->hasCustomSprite && def->frameCount > 0) {
        int frameIdx = 0;
        if (def->frameCount > 1) {
            frameIdx = (int)(GetTime() / def->animSpeed) % def->frameCount;
        }
        DrawTexturePro(atlasTexture, def->frames[frameIdx], destRect, (Vector2){ 0, 0 }, 0.0f, Fade(WHITE, alpha));
    } else {
        Color badgeColor = SKYBLUE;
        if (def->category == ITEM_CAT_WEAPON)      badgeColor = RED;
        else if (def->category == ITEM_CAT_OUTFIT) badgeColor = ORANGE;
        else if (def->category == ITEM_CAT_TOOL)   badgeColor = LIME;
        else if (def->category == ITEM_CAT_KEY)    badgeColor = GOLD;

        DrawRectangleRec(destRect, Fade(badgeColor, 0.85f * alpha));
        DrawRectangleLinesEx(destRect, 1.0f, Fade(WHITE, 0.8f * alpha));
        DrawText(TextFormat("%c", def->name[0]), (int)destRect.x + 8, (int)destRect.y + 6, 16, Fade(BLACK, alpha));
    }
}