#pragma once
#include "raylib.h"
#include <cstdint>

enum ItemCategory {
    ITEM_CAT_NONE = 0,
    ITEM_CAT_ITEM,
    ITEM_CAT_WEAPON,
    ITEM_CAT_OUTFIT,
    ITEM_CAT_TOOL,
    ITEM_CAT_KEY
};

enum KeyMaskFlags : uint8_t {
    KEY_MASK_NONE   = 0,
    KEY_MASK_PURPLE = 1 << 0, // Фіолетовий ключ (двері typeId 25)
    KEY_MASK_ORANGE = 1 << 1, // Помаранчевий / робочий ключ (двері typeId 26)
    KEY_MASK_RED    = 1 << 2, // Червоний ключ (двері typeId 30)
    KEY_MASK_YELLOW = 1 << 3, // Жовтий ключ камер (двері typeId 24)
    KEY_MASK_GREEN  = 1 << 4, // Зелений ключ (двері typeId 27, 28, 29, 31, 83)
    KEY_MASK_WHITE  = 1 << 5, // Біла ключ-картка (двері typeId 75)
    KEY_MASK_ALL    = 0xFF
};

enum ToolActionType : uint8_t {
    TOOL_ACTION_NONE        = 0,
    TOOL_ACTION_CHIP_WALL   = 1, // Виделка, лом, кирка (довбання стін)
    TOOL_ACTION_CUT_FENCE   = 2, // Напилок, кусачки (різання решіток/сіток)
    TOOL_ACTION_DIG_FLOOR   = 3, // Лопата, ложка (підкоп підлоги)
    TOOL_ACTION_UNSCREW     = 4  // Викрутка (відкручування вентиляції)
};

struct ItemDefinition {
    static const int MAX_FRAMES = 8;

    int id;
    char name[48];
    ItemCategory category;
    int damage;
    int defense;
    int maxDurability;
    float animSpeed;

    // Взаємодія зі світом
    uint8_t keyMask;
    ToolActionType actionType;
    int toolPower;
    int durabilityCost;
    bool isContraband;
    bool blocksContraband;

    Rectangle frames[MAX_FRAMES];
    int frameCount;
    bool hasCustomSprite;
};

struct ItemSlot {
    int itemId;
    int durability;
};

struct InventoryComponent {
    static const int SLOT_COUNT = 6;

    ItemSlot slots[SLOT_COUNT];
    ItemSlot equippedWeapon;
    ItemSlot equippedOutfit;
    int selectedSlot;
};

class ItemDatabase {
public:
    static const int MAX_ITEMS = 256;

    ItemDatabase();
    ~ItemDatabase();

    bool Load(const char* texturePath, const char* configPath);
    void Unload();

    const ItemDefinition* GetItem(int itemId) const;
    void DrawItemIcon(int itemId, Rectangle destRect, float alpha = 1.0f) const;

    // Допоміжні перевірки інвентаря гравця
    uint8_t GetInventoryKeyMask(const InventoryComponent& inv) const;
    bool HasContraband(const InventoryComponent& inv) const;

private:
    ItemDefinition items[MAX_ITEMS];
    Texture2D atlasTexture;
    bool isTextureLoaded;
};