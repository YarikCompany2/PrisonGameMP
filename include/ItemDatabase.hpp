#pragma once
#include "raylib.h"

enum ItemCategory {
    ITEM_CAT_NONE = 0,
    ITEM_CAT_ITEM,
    ITEM_CAT_WEAPON,
    ITEM_CAT_OUTFIT,
    ITEM_CAT_TOOL,
    ITEM_CAT_KEY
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

private:
    ItemDefinition items[MAX_ITEMS];
    Texture2D atlasTexture;
    bool isTextureLoaded;
};