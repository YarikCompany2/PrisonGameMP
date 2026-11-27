#pragma once
#include "Entity.hpp"
#include <cstdint>

enum NetworkMode {
    NET_MODE_NONE = 0,
    NET_MODE_HOST,
    NET_MODE_CLIENT
};

enum PacketType : uint8_t {
    PACKET_WELCOME       = 1,
    PACKET_INPUT         = 2,
    PACKET_WORLD_STATE   = 3,
    PACKET_ITEM_ACTION   = 4,
    PACKET_DROPPED_ITEMS = 5
};

enum ItemActionType : uint8_t {
    ITEM_ACTION_DROP   = 1,
    ITEM_ACTION_PICKUP = 2
};

#pragma pack(push, 1)

struct DroppedItem {
    int16_t itemId;
    int16_t durability;
    int16_t tileX;
    int16_t tileY;
    uint8_t layer;
    uint8_t isActive;
};

struct ItemActionPacket {
    uint8_t type;        // PACKET_ITEM_ACTION
    uint8_t actionType;  // ITEM_ACTION_DROP або ITEM_ACTION_PICKUP
    int16_t slotOrIndex; // slotIndex для DROP, droppedIndex для PICKUP
};

struct DroppedItemsPacket {
    uint8_t type;        // PACKET_DROPPED_ITEMS
    uint8_t count;
    DroppedItem items[64];
};

struct WelcomePacket {
    uint8_t type;
    uint8_t playerIndex;
};

struct InputPacket {
    uint8_t type; 
    uint8_t buttons;
    uint8_t layer;
    uint8_t noclip;
};

struct NetEntityState {
    int16_t id;
    float x;
    float y;
    int16_t currentHealth;
    uint8_t fatigue;
    uint8_t heat;
    uint8_t isActive;
    uint8_t currentLayer;
    ItemSlot slots[6];
};

struct WorldStatePacket {
    uint8_t type;
    uint8_t entityCount;
    NetEntityState entities[32];
};

#pragma pack(pop)

class NetworkManager {
public:
    static const int MAX_NET_PLAYERS = 4;
    static const int MAX_DROPPED_ITEMS = 64;
    static const uint16_t DEFAULT_PORT = 7777;

    NetworkManager();
    ~NetworkManager();

    bool Init();
    void Shutdown();

    bool StartHost(Entity* entities, uint16_t port = DEFAULT_PORT);
    bool ConnectToHost(const char* ipAddress, uint16_t port = DEFAULT_PORT);

    void Sync(Entity* entities, int entityCount, uint8_t localInputButtons, float deltaTime);

    // Скидання та підбір предметів на землі
    bool TryDropItem(Entity* entities, int entityCount, int playerIndex, int slotIndex, bool isTileBlocked);
    bool TryPickupItem(Entity* entities, int entityCount, int playerIndex, int droppedIndex);
    int FindDroppedItemAtTile(int tileX, int tileY, int layer) const;
    const DroppedItem* GetDroppedItems() const { return droppedItems; }
    int GetDroppedItemCount() const { return MAX_DROPPED_ITEMS; }

    NetworkMode GetMode() const { return mode; }
    bool IsConnected() const { return isConnected; }
    int GetConnectedCount() const { return connectedPlayersCount; }
    int GetLocalPlayerIndex() const { return localPlayerIndex; }
    uint8_t GetPlayerInput(int playerIndex) const;

    static Vector2 GetPlayerSpawnPosition(int playerIndex);

private:
    void PollEvents(Entity* entities);
    void SendInput(uint8_t buttons, uint8_t layer, bool noclip);
    void SendItemAction(uint8_t actionType, int16_t slotOrIndex);
    void BroadcastWorldState(const Entity* entities, int entityCount);
    void BroadcastDroppedItems();
    void ApplyWorldState(Entity* entities, int entityCount);
    void InterpolateEntities(Entity* entities, int entityCount, float deltaTime) const;

    bool ExecuteHostDrop(Entity* entities, int playerIndex, int slotIndex);
    bool ExecuteHostPickup(Entity* entities, int playerIndex, int droppedIndex);

    NetworkMode mode;
    bool isInitialized;
    bool isConnected;

    void* hostPtr;
    void* serverPeerPtr; 

    int localPlayerIndex; 
    int connectedPlayersCount;
    uint8_t playerButtons[MAX_NET_PLAYERS];

    float syncTimer;
    WorldStatePacket latestWorldState;
    bool hasNewWorldState;

    Vector2 targetPositions[32];
    bool hasTargetPosition[32];

    DroppedItem droppedItems[MAX_DROPPED_ITEMS];
    bool droppedItemsDirty;
};