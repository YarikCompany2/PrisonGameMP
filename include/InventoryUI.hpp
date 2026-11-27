#pragma once
#include "raylib.h"
#include "ItemDatabase.hpp"

enum HudTabType {
    HUD_TAB_NONE = -1,
    HUD_TAB_CHARACTER = 0,
    HUD_TAB_JOURNAL   = 1,
    HUD_TAB_CRAFTING  = 2,
    HUD_TAB_MENU      = 3
};

struct UiSpriteElement {
    static const int MAX_FRAMES = 16;
    Rectangle frames[MAX_FRAMES];
    int frameCount;
    float animSpeed;
};

class InventoryUI {
public:
    static const int MAX_UI_ELEMENTS = 32;

    InventoryUI();
    ~InventoryUI();

    bool Load(const char* texturePath, const char* configPath);
    void Unload();

    bool Update(InventoryComponent& inv, const ItemDatabase& itemDb, int screenWidth, int screenHeight, float deltaTime, int* outDropSlot = nullptr);
    void Draw(const InventoryComponent& inv, const ItemDatabase& itemDb,
              const char* playerName, int money, int health, int heat, int fatigue,
              int strength, int speed, int intellect,
              int screenWidth, int screenHeight) const;

    bool IsModalOpen() const { return activeTab != HUD_TAB_NONE; }
    HudTabType GetActiveTab() const { return activeTab; }

private:
    Texture2D uiTexture;
    bool isTextureLoaded;
    UiSpriteElement elements[MAX_UI_ELEMENTS];

    float pulseTimer;
    HudTabType activeTab;
    int hoveredSlot;

    void ParseFrames(const char* str, UiSpriteElement& outElem);
    bool IsSlotSelectable(const InventoryComponent& inv, const ItemDatabase& itemDb, int slotIndex) const;
    Rectangle GetSlotScreenRect(int slotIndex, int screenWidth, int screenHeight) const;
    Rectangle GetTabsScreenRect(int screenWidth, int screenHeight) const;
    void DrawGlyphStat(int elemId, int value, float x, float y, float scale) const;
    void DrawGlyphPercentStat(int elemId, int value, float x, float y, float scale, bool percentFirst = true) const;
};