#include "InventoryUI.hpp"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

InventoryUI::InventoryUI() {
    uiTexture = (Texture2D){ 0 };
    isTextureLoaded = false;
    memset(elements, 0, sizeof(elements));
    pulseTimer = 0.0f;
    activeTab = HUD_TAB_NONE;
    hoveredSlot = -1;
}

InventoryUI::~InventoryUI() {
    Unload();
}

void InventoryUI::Unload() {
    if (isTextureLoaded) {
        UnloadTexture(uiTexture);
        uiTexture = (Texture2D){ 0 };
        isTextureLoaded = false;
    }
}

void InventoryUI::ParseFrames(const char* str, UiSpriteElement& outElem) {
    outElem.frameCount = 0;
    std::stringstream ss(str);
    std::string token;

    while (std::getline(ss, token, '|')) {
        if (outElem.frameCount >= UiSpriteElement::MAX_FRAMES) break;
        float x = 0, y = 0, w = 0, h = 0;
        if (std::sscanf(token.c_str(), " %f,%f,%f,%f", &x, &y, &w, &h) == 4) {
            outElem.frames[outElem.frameCount++] = (Rectangle){ x, y, w, h };
        }
    }
}

bool InventoryUI::Load(const char* texturePath, const char* configPath) {
    Unload();
    memset(elements, 0, sizeof(elements));

    uiTexture = LoadTexture(texturePath);
    isTextureLoaded = (uiTexture.id > 0);
    if (!isTextureLoaded) {
        std::cerr << "Помилка: не вдалося завантажити UI атлас: " << texturePath << std::endl;
        return false;
    }
    SetTextureFilter(uiTexture, TEXTURE_FILTER_POINT);

    std::ifstream file(configPath);
    if (!file.is_open()) {
        std::cerr << "Помилка: не знайдено конфіг UI: " << configPath << std::endl;
        return false;
    }

    std::string line;
    int currentId = -1;

    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;

        if (line.front() == '[' && line.back() == ']') {
            int id = std::atoi(line.substr(1, line.size() - 2).c_str());
            if (id > 0 && id < MAX_UI_ELEMENTS) {
                currentId = id;
                elements[currentId].animSpeed = 0.35f;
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

        if (key == "Frames") {
            ParseFrames(val.c_str(), elements[currentId]);
        } else if (key == "AnimSpeed") {
            float spd = (float)std::atof(val.c_str());
            if (spd > 0.01f) elements[currentId].animSpeed = spd;
        }
    }

    std::cout << "UI-атлас інвентарю завантажено: " << configPath << std::endl;
    return true;
}

float InventoryUI::GetHudScale(int screenHeight) const {
    // 6 слотів по 22px (132) + 5 проміжків по 2px (10) + відступ до вкладок 5px + вкладки 91px + відступи верх/низ 4px = 242px
    float s = (float)screenHeight / 242.0f;
    if (s < 1.5f) s = 1.5f;
    return s;
}

Rectangle InventoryUI::GetSidebarRect(int screenWidth, int screenHeight) const {
    float scale = GetHudScale(screenHeight);
    float barW = 22.0f * scale + 8.0f;
    return (Rectangle){
        (float)screenWidth - barW,
        0.0f,
        barW,
        (float)screenHeight
    };
}

Rectangle InventoryUI::GetSlotScreenRect(int slotIndex, int screenWidth, int screenHeight) const {
    float scale = GetHudScale(screenHeight);
    float slotSize = 22.0f * scale;
    float spacing = 2.0f * scale;
    float marginRight = 4.0f;
    float startY = 2.0f * scale;

    return (Rectangle){
        (float)screenWidth - slotSize - marginRight,
        startY + slotIndex * (slotSize + spacing),
        slotSize,
        slotSize
    };
}

Rectangle InventoryUI::GetTabsScreenRect(int screenWidth, int screenHeight) const {
    float scale = GetHudScale(screenHeight);
    float tabW = 22.0f * scale;
    float tabH = 91.0f * scale;
    float marginRight = 4.0f;

    return (Rectangle){
        (float)screenWidth - tabW - marginRight,
        (float)screenHeight - tabH - 2.0f * scale,
        tabW,
        tabH
    };
}

void InventoryUI::Update(InventoryComponent& inv, const ItemDatabase& itemDb, int screenWidth, int screenHeight, float deltaTime) {
    pulseTimer += deltaTime;

    if (activeTab == HUD_TAB_NONE) {
        for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
            if (IsKeyPressed(KEY_ONE + i) || IsKeyPressed(KEY_KP_1 + i)) {
                if (inv.slots[i].itemId > 0 && inv.selectedSlot != i) {
                    inv.selectedSlot = i;
                    pulseTimer = 0.0f;
                }
            }
        }

        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) {
            int dir = (wheel < 0.0f) ? 1 : -1;
            int start = (inv.selectedSlot >= 0 && inv.selectedSlot < InventoryComponent::SLOT_COUNT)
                ? inv.selectedSlot
                : (dir > 0 ? InventoryComponent::SLOT_COUNT - 1 : 0);

            for (int step = 1; step <= InventoryComponent::SLOT_COUNT; ++step) {
                int candidate = (start + dir * step + InventoryComponent::SLOT_COUNT * 2) % InventoryComponent::SLOT_COUNT;
                if (inv.slots[candidate].itemId > 0) {
                    if (inv.selectedSlot != candidate) {
                        inv.selectedSlot = candidate;
                        pulseTimer = 0.0f;
                    }
                    break;
                }
            }
        }
    }

    if (IsKeyPressed(KEY_TAB)) {
        activeTab = (activeTab == HUD_TAB_CHARACTER) ? HUD_TAB_NONE : HUD_TAB_CHARACTER;
    }
    if (IsKeyPressed(KEY_ESCAPE) && activeTab != HUD_TAB_NONE) {
        activeTab = HUD_TAB_NONE;
    }

    Vector2 mouse = GetMousePosition();
    hoveredSlot = -1;

    for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
        Rectangle r = GetSlotScreenRect(i, screenWidth, screenHeight);
        if (CheckCollisionPointRec(mouse, r)) {
            hoveredSlot = i;

            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && inv.slots[i].itemId > 0) {
                if (inv.selectedSlot != i) {
                    inv.selectedSlot = i;
                    pulseTimer = 0.0f;
                }
            }

            if (IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
                const ItemDefinition* def = itemDb.GetItem(inv.slots[i].itemId);
                if (def && def->category == ITEM_CAT_WEAPON) {
                    ItemSlot tmp = inv.equippedWeapon;
                    inv.equippedWeapon = inv.slots[i];
                    inv.slots[i] = tmp;
                } else if (def && def->category == ITEM_CAT_OUTFIT) {
                    ItemSlot tmp = inv.equippedOutfit;
                    inv.equippedOutfit = inv.slots[i];
                    inv.slots[i] = tmp;
                }
            }
        }
    }

    if (inv.selectedSlot < 0 || inv.selectedSlot >= InventoryComponent::SLOT_COUNT || inv.slots[inv.selectedSlot].itemId <= 0) {
        int fallbackSlot = -1;
        for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
            if (inv.slots[i].itemId > 0) {
                fallbackSlot = i;
                break;
            }
        }
        if (inv.selectedSlot != fallbackSlot) {
            inv.selectedSlot = fallbackSlot;
            pulseTimer = 0.0f;
        }
    }

    Rectangle tabsRect = GetTabsScreenRect(screenWidth, screenHeight);
    if (CheckCollisionPointRec(mouse, tabsRect) && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
        float relY = mouse.y - tabsRect.y;
        int clickedTab = (int)(relY / (tabsRect.height / 4.0f));
        if (clickedTab >= 0 && clickedTab < 4) {
            HudTabType target = (HudTabType)clickedTab;
            activeTab = (activeTab == target) ? HUD_TAB_NONE : target;
        }
    }

    if (activeTab == HUD_TAB_CHARACTER) {
        float panelW = 340.0f;
        float panelH = 290.0f;
        float px = (screenWidth - panelW) * 0.5f;
        float py = (screenHeight - panelH) * 0.5f;

        Rectangle outfitRect = { px + 76.0f, py + 175.0f, 64.0f, 64.0f };
        Rectangle weaponRect = { px + 200.0f, py + 175.0f, 64.0f, 64.0f };

        if (CheckCollisionPointRec(mouse, outfitRect)) {
            hoveredSlot = 6;
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && inv.equippedOutfit.itemId > 0) {
                for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
                    if (inv.slots[i].itemId == 0) {
                        inv.slots[i] = inv.equippedOutfit;
                        inv.equippedOutfit = (ItemSlot){ 0, 0 };
                        break;
                    }
                }
            }
        } else if (CheckCollisionPointRec(mouse, weaponRect)) {
            hoveredSlot = 7;
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && inv.equippedWeapon.itemId > 0) {
                for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
                    if (inv.slots[i].itemId == 0) {
                        inv.slots[i] = inv.equippedWeapon;
                        inv.equippedWeapon = (ItemSlot){ 0, 0 };
                        break;
                    }
                }
            }
        }
    }
}

void InventoryUI::Draw(const InventoryComponent& inv, const ItemDatabase& itemDb,
                       const char* playerName, int strength, int speed, int intellect,
                       int screenWidth, int screenHeight) const {
    if (!isTextureLoaded) return;
    
    Rectangle sidebar = GetSidebarRect(screenWidth, screenHeight);
    DrawRectangleRec(sidebar, (Color){ 20, 20, 20, 240 });
    DrawLine((int)sidebar.x, 0, (int)sidebar.x, screenHeight, (Color){ 10, 10, 10, 255 });

    for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
        int elemId = i + 1;
        const UiSpriteElement& elem = elements[elemId];
        if (elem.frameCount <= 0) continue;

        int frameIdx = 0;
        if (i == inv.selectedSlot && elem.frameCount >= 3) {
            int phase = (int)(pulseTimer / elem.animSpeed) % 2;
            frameIdx = (phase == 0) ? 1 : 2;
        } else if (i == inv.selectedSlot && elem.frameCount == 2) {
            frameIdx = 1;
        }

        Rectangle dest = GetSlotScreenRect(i, screenWidth, screenHeight);
        DrawTexturePro(uiTexture, elem.frames[frameIdx], dest, (Vector2){ 0, 0 }, 0.0f, WHITE);

        if (inv.slots[i].itemId > 0) {
            float pad = dest.width * 0.14f;
            Rectangle iconRect = { dest.x + pad, dest.y + pad, dest.width - pad * 2.0f, dest.height - pad * 2.0f };
            itemDb.DrawItemIcon(inv.slots[i].itemId, iconRect, 1.0f);
        }
    }

    if (elements[10].frameCount > 0) {
        Rectangle tabsDest = GetTabsScreenRect(screenWidth, screenHeight);
        DrawTexturePro(uiTexture, elements[10].frames[0], tabsDest, (Vector2){ 0, 0 }, 0.0f, WHITE);
    }

    if (activeTab == HUD_TAB_CHARACTER) {
        float panelW = 340.0f;
        float panelH = 290.0f;
        float px = (screenWidth - panelW) * 0.5f;
        float py = (screenHeight - panelH) * 0.5f;

        DrawRectangleRounded((Rectangle){ px, py, panelW, panelH }, 0.08f, 8, (Color){ 48, 48, 48, 245 });
        DrawRectangleRoundedLinesEx((Rectangle){ px, py, panelW, panelH }, 0.08f, 8, 2.0f, (Color){ 20, 20, 20, 255 });

        int nameW = MeasureText(playerName, 20);
        DrawText(playerName, (int)(px + (panelW - nameW) * 0.5f), (int)py + 16, 20, ORANGE);

        const char* statLabels[3] = { "Strength", "Speed", "Intellect" };
        int statValues[3] = { strength, speed, intellect };

        for (int s = 0; s < 3; ++s) {
            float rowY = py + 62.0f + s * 28.0f;
            DrawText(statLabels[s], (int)px + 42, (int)rowY, 16, LIGHTGRAY);

            Rectangle barBg = { px + 145.0f, rowY + 2.0f, 140.0f, 14.0f };
            DrawRectangleRec(barBg, (Color){ 28, 28, 28, 255 });
            DrawRectangleLinesEx(barBg, 1.0f, GRAY);

            float pct = (float)statValues[s] / 100.0f;
            if (pct < 0.0f) pct = 0.0f;
            if (pct > 1.0f) pct = 1.0f;
            DrawRectangle((int)barBg.x + 2, (int)barBg.y + 2, (int)((barBg.width - 4) * pct), (int)barBg.height - 4, (Color){ 65, 115, 215, 255 });
        }

        Rectangle outfitRect = { px + 76.0f, py + 175.0f, 64.0f, 64.0f };
        Rectangle weaponRect = { px + 200.0f, py + 175.0f, 64.0f, 64.0f };

        DrawRectangleRec(outfitRect, (Color){ 32, 32, 32, 255 });
        DrawRectangleLinesEx(outfitRect, 2.0f, (Color){ 22, 22, 22, 255 });
        DrawText("outfit", (int)outfitRect.x + 12, (int)outfitRect.y + 70, 16, LIGHTGRAY);

        DrawRectangleRec(weaponRect, (Color){ 32, 32, 32, 255 });
        DrawRectangleLinesEx(weaponRect, 2.0f, (Color){ 22, 22, 22, 255 });
        DrawText("weapon", (int)weaponRect.x + 6, (int)weaponRect.y + 70, 16, LIGHTGRAY);

        if (inv.equippedOutfit.itemId > 0) {
            itemDb.DrawItemIcon(inv.equippedOutfit.itemId, (Rectangle){ outfitRect.x + 8, outfitRect.y + 8, 48, 48 }, 1.0f);
        }
        if (inv.equippedWeapon.itemId > 0) {
            itemDb.DrawItemIcon(inv.equippedWeapon.itemId, (Rectangle){ weaponRect.x + 8, weaponRect.y + 8, 48, 48 }, 1.0f);
        }
    }

    int inspectItemId = 0;
    if (hoveredSlot >= 0 && hoveredSlot < InventoryComponent::SLOT_COUNT) {
        inspectItemId = inv.slots[hoveredSlot].itemId;
    } else if (hoveredSlot == 6) {
        inspectItemId = inv.equippedOutfit.itemId;
    } else if (hoveredSlot == 7) {
        inspectItemId = inv.equippedWeapon.itemId;
    }

    if (inspectItemId > 0) {
        const ItemDefinition* def = itemDb.GetItem(inspectItemId);
        if (def) {
            const char* tipText = (def->category == ITEM_CAT_WEAPON)
                ? TextFormat("%s (Weapon: %d / 5)", def->name, def->damage)
                : def->name;

            Color tipColor = (def->category == ITEM_CAT_WEAPON) ? RED : RAYWHITE;
            int textW = MeasureText(tipText, 16);
            Vector2 mouse = GetMousePosition();

            float tipX = mouse.x - textW - 18.0f;
            float tipY = mouse.y - 8.0f;
            if (tipX < 8.0f) tipX = mouse.x + 16.0f;

            DrawRectangle((int)tipX - 6, (int)tipY - 4, textW + 12, 24, Fade(BLACK, 0.85f));
            DrawRectangleLines((int)tipX - 6, (int)tipY - 4, textW + 12, 24, DARKGRAY);
            DrawText(tipText, (int)tipX, (int)tipY, 16, tipColor);
        }
    }
}