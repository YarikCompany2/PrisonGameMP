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

    Image img = LoadImage(texturePath);
    if (img.data != nullptr) {
        ImageColorReplace(&img, WHITE, BLANK);
        uiTexture = LoadTextureFromImage(img);
        UnloadImage(img);
    }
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

Rectangle InventoryUI::GetSlotScreenRect(int slotIndex, int screenWidth, int screenHeight) const {
    // Базовий розмір рамки [11] = 320x240, права колонка починається на x = 296 (ширина 24px)
    float scaleX = (float)screenWidth / 320.0f;
    float scaleY = (float)screenHeight / 240.0f;

    float baseX = 297.0f; // 1px відступ всередині 24px колонки під 22px слот
    float baseY = 3.0f + slotIndex * 23.0f; // 6 слотів по 22px + 1px зазор = до y=140

    return (Rectangle){
        baseX * scaleX,
        baseY * scaleY,
        22.0f * scaleX,
        22.0f * scaleY
    };
}

Rectangle InventoryUI::GetTabsScreenRect(int screenWidth, int screenHeight) const {
    float scaleX = (float)screenWidth / 320.0f;
    float scaleY = (float)screenHeight / 240.0f;

    float baseX = 297.0f;
    float baseY = 144.0f; // Одразу під 6-м слотом, висота 91px (до y=235, якраз над нижньою планкою)

    return (Rectangle){
        baseX * scaleX,
        baseY * scaleY,
        22.0f * scaleX,
        91.0f * scaleY
    };
}

bool InventoryUI::IsSlotSelectable(const InventoryComponent& inv, const ItemDatabase& itemDb, int slotIndex) const {
    if (slotIndex < 0 || slotIndex >= InventoryComponent::SLOT_COUNT) return false;
    return itemDb.GetItem(inv.slots[slotIndex].itemId) != nullptr;
}

bool InventoryUI::Update(InventoryComponent& inv, const ItemDatabase& itemDb, int screenWidth, int screenHeight, float deltaTime, int* outDropSlot) {
    if (outDropSlot) *outDropSlot = -1;
    bool dropRequested = false;

    pulseTimer += deltaTime;

    auto canSelectSlot = [&](int idx) -> bool {
        if (idx < 0 || idx >= InventoryComponent::SLOT_COUNT) return false;
        return itemDb.GetItem(inv.slots[idx].itemId) != nullptr;
    };

    Vector2 rawMouse = GetMousePosition();
    float scaleX = (GetScreenWidth() > 0) ? ((float)screenWidth / (float)GetScreenWidth()) : 1.0f;
    float scaleY = (GetScreenHeight() > 0) ? ((float)screenHeight / (float)GetScreenHeight()) : 1.0f;
    Vector2 mouse = { rawMouse.x * scaleX, rawMouse.y * scaleY };

    if (activeTab == HUD_TAB_NONE) {
        for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
            if (IsKeyPressed(KEY_ONE + i) || IsKeyPressed(KEY_KP_1 + i)) {
                if (canSelectSlot(i)) {
                    inv.selectedSlot = (inv.selectedSlot == i) ? -1 : i;
                    pulseTimer = 0.0f;
                }
            }
        }

        float wheel = GetMouseWheelMove();
        if (wheel != 0.0f) {
            int dir = (wheel < 0.0f) ? 1 : -1;
            int start = canSelectSlot(inv.selectedSlot)
                ? inv.selectedSlot
                : (dir > 0 ? InventoryComponent::SLOT_COUNT - 1 : 0);

            for (int step = 1; step <= InventoryComponent::SLOT_COUNT; ++step) {
                int candidate = (start + dir * step + InventoryComponent::SLOT_COUNT * 2) % InventoryComponent::SLOT_COUNT;
                if (canSelectSlot(candidate)) {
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

    hoveredSlot = -1;
    bool clickedOnSlot = false;

    for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
        Rectangle r = GetSlotScreenRect(i, screenWidth, screenHeight);
        if (CheckCollisionPointRec(mouse, r)) {
            hoveredSlot = i;

            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                clickedOnSlot = true;
                if (canSelectSlot(i)) {
                    // Повторний ЛКМ по вже вибраному одягу/зброї одягає його; перший ЛКМ — виділяє
                    const ItemDefinition* def = itemDb.GetItem(inv.slots[i].itemId);
                    if (inv.selectedSlot == i && def && def->category == ITEM_CAT_WEAPON) {
                        ItemSlot tmp = inv.equippedWeapon;
                        inv.equippedWeapon = inv.slots[i];
                        inv.slots[i] = tmp;
                    } else if (inv.selectedSlot == i && def && def->category == ITEM_CAT_OUTFIT) {
                        ItemSlot tmp = inv.equippedOutfit;
                        inv.equippedOutfit = inv.slots[i];
                        inv.slots[i] = tmp;
                    } else {
                        inv.selectedSlot = (inv.selectedSlot == i) ? -1 : i;
                        pulseTimer = 0.0f;
                    }
                } else {
                    inv.selectedSlot = -1;
                }
            }

            // ПКМ по непорожньому слоту — запит на скидання предмета на землю
            if (IsMouseButtonPressed(MOUSE_RIGHT_BUTTON) && canSelectSlot(i)) {
                if (outDropSlot) *outDropSlot = i;
                dropRequested = true;
            }
        }
    }

    if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && !clickedOnSlot) {
        inv.selectedSlot = -1;
    }

    if (inv.selectedSlot != -1 && !canSelectSlot(inv.selectedSlot)) {
        inv.selectedSlot = -1;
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

    return dropRequested;
}

void InventoryUI::Draw(const InventoryComponent& inv, const ItemDatabase& itemDb,
                       const char* playerName, int money, int health, int heat, int fatigue,
                       int strength, int speed, int intellect,
                       int screenWidth, int screenHeight) const {
    if (!isTextureLoaded) return;

    if (elements[11].frameCount > 0) {
        Rectangle fullScreen = { 0.0f, 0.0f, (float)screenWidth, (float)screenHeight };
        DrawTexturePro(uiTexture, elements[11].frames[0], fullScreen, (Vector2){ 0, 0 }, 0.0f, WHITE);
    }

    float scaleX = (float)screenWidth / 320.0f;
    float scaleY = (float)screenHeight / 240.0f;
    float hudScale = (scaleX < scaleY) ? scaleX : scaleY;

    float statX = 4.0f * scaleX;
    float statY = 4.0f * scaleY;
    float rowStep = 14.0f * scaleY;

    DrawGlyphStat(12, money, statX, statY, hudScale);
    DrawGlyphStat(13, health, statX, statY + rowStep, hudScale);
    DrawGlyphPercentStat(14, heat, statX, statY + rowStep * 2.0f, hudScale, true);
    DrawGlyphPercentStat(15, fatigue, statX, statY + rowStep * 3.0f, hudScale, true);

    int barFontSize = (int)(7.0f * scaleY);
    if (barFontSize < 12) barFontSize = 12;
    DrawText("08:00 - Morning Roll Call", (int)(26.0f * scaleX), (int)(229.0f * scaleY), barFontSize, RAYWHITE);

    for (int i = 0; i < InventoryComponent::SLOT_COUNT; ++i) {
        int elemId = i + 1;
        const UiSpriteElement& elem = elements[elemId];
        if (elem.frameCount <= 0) continue;

        bool isSelected = (i == inv.selectedSlot) && IsSlotSelectable(inv, itemDb, i);
        int frameIdx = 0;
        if (isSelected && elem.frameCount >= 3) {
            int phase = (int)(pulseTimer / elem.animSpeed) % 2;
            frameIdx = (phase == 0) ? 1 : 2;
        } else if (isSelected && elem.frameCount == 2) {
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

void InventoryUI::DrawGlyphStat(int elemId, int value, float x, float y, float scale) const {
    if (elemId <= 0 || elemId >= MAX_UI_ELEMENTS) return;
    const UiSpriteElement& elem = elements[elemId];
    if (elem.frameCount < 11) return;

    // 1. Знаходимо найбільшу висоту в рядку для вирівнювання по нижньому краю (baseline)
    float rowH = 0.0f;
    for (int f = 0; f < elem.frameCount; ++f) {
        if (elem.frames[f].height > rowH) rowH = elem.frames[f].height;
    }

    // 2. Іконка центрується у фіксованій колонці шириною 12px (базових), щоб цифри у всіх рядках стартували з одного X
    const float iconColW = 10.0f * scale;
    Rectangle iconSrc = elem.frames[0];
    float iconW = iconSrc.width * scale;
    float iconOffsetX = (iconColW - iconW) * 0.5f;
    if (iconOffsetX < 0.0f) iconOffsetX = 0.0f;
    float iconOffsetY = (rowH - iconSrc.height) * scale;

    DrawTexturePro(uiTexture, iconSrc, (Rectangle){ x + iconOffsetX, y + iconOffsetY, iconW, iconSrc.height * scale }, (Vector2){ 0, 0 }, 0.0f, WHITE);

    // 3. Цифри починаються одразу після 10px колонки іконки (+1px зазор) з рівним кроком
    float maxDigitW = 0.0f;
    for (int d = 1; d <= 10; ++d) {
        if (elem.frames[d].width > maxDigitW) maxDigitW = elem.frames[d].width;
    }
    const float charAdvance = (maxDigitW + 2.0f) * scale;
    float cursorX = x + 11.0f * scale;

    const char* numStr = TextFormat("%d", value);
    for (int i = 0; numStr[i] != '\0'; ++i) {
        int digit = numStr[i] - '0';
        if (digit >= 0 && digit <= 9) {
            Rectangle dSrc = elem.frames[digit + 1];
            float drawW = dSrc.width * scale;
            float offsetX = (charAdvance - drawW) * 0.5f;
            float offsetY = (rowH - dSrc.height) * scale;

            if (i == 0) cursorX -= offsetX;

            DrawTexturePro(uiTexture, dSrc, (Rectangle){ cursorX + offsetX, y + offsetY, drawW, dSrc.height * scale }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            cursorX += charAdvance;
        }
    }
}

void InventoryUI::DrawGlyphPercentStat(int elemId, int value, float x, float y, float scale, bool percentFirst) const {
    if (elemId <= 0 || elemId >= MAX_UI_ELEMENTS) return;
    const UiSpriteElement& elem = elements[elemId];
    if (elem.frameCount < 12) return;

    int pctIdx = percentFirst ? 0 : 11;
    int iconIdx = percentFirst ? 1 : 0;
    int digitOffset = percentFirst ? 2 : 1;

    float rowH = 0.0f;
    for (int f = 0; f < elem.frameCount; ++f) {
        if (elem.frames[f].height > rowH) rowH = elem.frames[f].height;
    }

    // 1. Іконка у тій самій фіксованій колонці 12px
    const float iconColW = 10.0f * scale;
    Rectangle iconSrc = elem.frames[iconIdx];
    float iconW = iconSrc.width * scale;
    float iconOffsetX = (iconColW - iconW) * 0.5f;
    if (iconOffsetX < 0.0f) iconOffsetX = 0.0f;
    float iconOffsetY = (rowH - iconSrc.height) * scale;

    DrawTexturePro(uiTexture, iconSrc, (Rectangle){ x + iconOffsetX, y + iconOffsetY, iconW, iconSrc.height * scale }, (Vector2){ 0, 0 }, 0.0f, WHITE);

    // 2. Цифри стартують з того ж X (11px), що й у грошей/здоров'я
    float maxDigitW = 0.0f;
    for (int d = 0; d < 10; ++d) {
        if (elem.frames[d + digitOffset].width > maxDigitW) maxDigitW = elem.frames[d + digitOffset].width;
    }
    const float charAdvance = (maxDigitW + 2.0f) * scale;
    float cursorX = x + 11.0f * scale;

    const char* numStr = TextFormat("%d", value);
    for (int i = 0; numStr[i] != '\0'; ++i) {
        int digit = numStr[i] - '0';
        if (digit >= 0 && digit <= 9) {
            Rectangle dSrc = elem.frames[digit + digitOffset];
            float drawW = dSrc.width * scale;
            float offsetX = (charAdvance - drawW) * 0.5f;
            float offsetY = (rowH - dSrc.height) * scale;

            if (i == 0) cursorX -= offsetX;

            DrawTexturePro(uiTexture, dSrc, (Rectangle){ cursorX + offsetX, y + offsetY, drawW, dSrc.height * scale }, (Vector2){ 0, 0 }, 0.0f, WHITE);
            cursorX += charAdvance;
        }
    }

    // 3. Знак '%' вирівняний по нижньому краю рядка
    Rectangle pctSrc = elem.frames[pctIdx];
    float pctW = pctSrc.width * scale;
    float pctOffsetX = (charAdvance - pctW) * 0.5f;
    if (pctOffsetX < 0.0f) pctOffsetX = 0.0f;
    float pctOffsetY = (rowH - pctSrc.height) * scale;

    DrawTexturePro(uiTexture, pctSrc, (Rectangle){ cursorX + pctOffsetX, y + pctOffsetY, pctW, pctSrc.height * scale }, (Vector2){ 0, 0 }, 0.0f, WHITE);
}