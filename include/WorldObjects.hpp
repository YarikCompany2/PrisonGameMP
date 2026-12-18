#ifndef WORLD_OBJECTS_HPP
#define WORLD_OBJECTS_HPP

#include <raylib.h>
#include <cstdint>

class Tilemap;
class ItemDatabase;
struct Entity;

enum ObjectDirection : int {
    OBJ_DIR_DOWN  = 0,
    OBJ_DIR_RIGHT = 1,
    OBJ_DIR_UP    = 2,
    OBJ_DIR_LEFT  = 3,
    OBJ_DIR_COUNT = 4
};

struct ObjectAnimClip {
    int frameCount;
    Rectangle frames[16];
};

struct ObjectAnimSequence {
    int frames[32];
    int length;
};

struct ObjectSpriteSet {
    ObjectAnimClip dirs[OBJ_DIR_COUNT];
};

struct MapObject {
    int tileX;
    int tileY;
    int typeId;
    int layer;
    int dir;
    int currentFrame;
    int animStep;
    int state;
    int integrity;
    float animTimer;
    bool isOpen;
    bool isSolid;
    bool isCarried;
};

class WorldObjects {
public:
    static const int MAX_OBJECTS = 1024;
    static const int SOURCE_TILE_SIZE = 16;
    static const int SCREEN_TILE_SIZE = 32;

    WorldObjects();
    ~WorldObjects();

    void Clear();
    void Unload();

    bool LoadAtlas(const char* texturePath, const char* configPath);
    bool AddObject(int tileX, int tileY, int typeId, int layer);
    void ResolveOrientations(const Tilemap& map);

    void Update(float deltaTime, const Entity* entities = nullptr, int entityCount = 0, const ItemDatabase* itemDb = nullptr);
    void Draw(int activeLayer) const;
    void DrawDebug(int activeLayer) const;
    void DrawCarriedOverhead(const Entity& carrier) const;

    bool CheckCollisionAABB(Rectangle box, int layer, uint8_t keyMask = 0, bool isAI = false) const;
    bool FindClimbableOverlapping(Rectangle box, int* outTileX, int* outTileY) const;
    MapObject* FindCarriedObject();
    MapObject* GetObjectAt(int tileX, int tileY, int layer);
    const MapObject* GetObjectAt(int tileX, int tileY, int layer) const;

    uint8_t GetRequiredDoorKeyMask(int typeId) const;
    bool IsDoorType(int typeId) const;
    bool IsDefaultSolidType(int typeId) const;
    bool IsClimbableType(int typeId) const;
    bool IsUnscrewableType(int typeId) const;
    bool IsCuttableType(int typeId) const;
    bool IsAnimatedType(int typeId) const;
    bool IsActionAnimatedType(int typeId) const;

    int GetCount() const { return objectCount; }
    const MapObject& GetByIndex(int index) const { return objects[index]; }

private:
    Texture2D objectsTexture;
    bool isTextureLoaded;
    ObjectSpriteSet spriteSets[256];

    bool anchorBottom[256];
    bool defaultSolid[256];
    bool doorTypes[256];
    bool climbableTypes[256];
    bool unscrewableTypes[256];
    bool cuttableTypes[256];
    bool animatedTypes[256];
    bool actionAnimatedTypes[256];

    ObjectAnimSequence animSequences[256];
    float animFrameDuration[256];

    MapObject objects[MAX_OBJECTS];
    int objectCount;

    static void ParseRangeList(const char* listStr, bool targetArray[256]);
};

static const int GREEN_DOOR_BASE_ID = 27;
static const int GREEN_DOOR_IDS[] = { 27, 28, 29, 31, 83 };
static const int GREEN_DOOR_IDS_COUNT = sizeof(GREEN_DOOR_IDS) / sizeof(GREEN_DOOR_IDS[0]);

static inline bool IsGreenDoor(int typeId) {
    for (int i = 0; i < GREEN_DOOR_IDS_COUNT; ++i) {
        if (GREEN_DOOR_IDS[i] == typeId) {
            return true;
        }
    }
    return false;
}

#endif // WORLD_OBJECTS_HPP