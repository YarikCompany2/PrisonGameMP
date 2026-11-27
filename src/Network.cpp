#if defined(_WIN32)
    #define WIN32_LEAN_AND_MEAN
    #define NOGDI
    #define NOUSER
    #define NOMINMAX
#endif

#include <enet/enet.h>
#include "Network.hpp"
#include <cmath>
#include <cstring>
#include <iostream>

Vector2 NetworkManager::GetPlayerSpawnPosition(int playerIndex) {
    switch (playerIndex) {
        case 0: return (Vector2){ 1920.0f, 1216.0f };
        case 1: return (Vector2){ 2080.0f, 1216.0f }; 
        case 2: return (Vector2){ 2240.0f, 1216.0f };
        case 3: return (Vector2){ 1920.0f, 1440.0f };
        default: return (Vector2){ 1920.0f, 1216.0f };
    }
}

NetworkManager::NetworkManager() {
    mode = NET_MODE_NONE;
    isInitialized = false;
    isConnected = false;
    hostPtr = nullptr;
    serverPeerPtr = nullptr;
    localPlayerIndex = -1;
    connectedPlayersCount = 0;
    syncTimer = 0.0f;
    hasNewWorldState = false;
    droppedItemsDirty = false;
    memset(playerButtons, 0, sizeof(playerButtons));
    memset(&latestWorldState, 0, sizeof(latestWorldState));
    memset(targetPositions, 0, sizeof(targetPositions));
    memset(hasTargetPosition, 0, sizeof(hasTargetPosition));
    memset(droppedItems, 0, sizeof(droppedItems));
}

NetworkManager::~NetworkManager() {
    Shutdown();
}

bool NetworkManager::Init() {
    if (isInitialized) return true;
    if (enet_initialize() != 0) {
        std::cerr << "[NET] Помилка ініціалізації ENet!" << std::endl;
        return false;
    }
    isInitialized = true;
    return true;
}

void NetworkManager::Shutdown() {
    if (serverPeerPtr != nullptr) {
        enet_peer_disconnect_now((ENetPeer*)serverPeerPtr, 0);
        serverPeerPtr = nullptr;
    }
    if (hostPtr != nullptr) {
        enet_host_destroy((ENetHost*)hostPtr);
        hostPtr = nullptr;
    }
    if (isInitialized) {
        enet_deinitialize();
        isInitialized = false;
    }
    mode = NET_MODE_NONE;
    isConnected = false;
    localPlayerIndex = -1;
    connectedPlayersCount = 0;
    memset(playerButtons, 0, sizeof(playerButtons));
    memset(hasTargetPosition, 0, sizeof(hasTargetPosition));
    memset(droppedItems, 0, sizeof(droppedItems));
}

bool NetworkManager::StartHost(Entity* entities, uint16_t port) {
    if (!Init()) return false;

    ENetAddress address;
    address.host = ENET_HOST_ANY;
    address.port = port;

    ENetHost* server = enet_host_create(&address, MAX_NET_PLAYERS - 1, 2, 0, 0);
    if (server == nullptr) {
        std::cerr << "[NET] Не вдалося створити сервер на порту " << port << std::endl;
        return false;
    }

    hostPtr = server;
    mode = NET_MODE_HOST;
    isConnected = true;
    localPlayerIndex = 0;
    connectedPlayersCount = 1;
    syncTimer = 0.0f;
    memset(droppedItems, 0, sizeof(droppedItems));

    entities[0].isActive = true;
    entities[0].transform.position = GetPlayerSpawnPosition(0);

    std::cout << "[NET] Сервер запущено на порту " << port << " (слотів: 4)." << std::endl;
    return true;
}

bool NetworkManager::ConnectToHost(const char* ipAddress, uint16_t port) {
    if (!Init()) return false;

    ENetHost* client = enet_host_create(nullptr, 1, 2, 0, 0);
    if (client == nullptr) {
        std::cerr << "[NET] Не вдалося створити клієнт ENet!" << std::endl;
        return false;
    }

    ENetAddress address;
    enet_address_set_host(&address, ipAddress);
    address.port = port;

    ENetPeer* peer = enet_host_connect(client, &address, 2, 0);
    if (peer == nullptr) {
        std::cerr << "[NET] Немає вільних слотів для підключення!" << std::endl;
        enet_host_destroy(client);
        return false;
    }

    hostPtr = client;
    serverPeerPtr = peer;
    mode = NET_MODE_CLIENT;
    isConnected = false;
    localPlayerIndex = -1;
    memset(hasTargetPosition, 0, sizeof(hasTargetPosition));
    memset(droppedItems, 0, sizeof(droppedItems));
    std::cout << "[NET] Підключення до " << ipAddress << ":" << port << "..." << std::endl;
    return true;
}

uint8_t NetworkManager::GetPlayerInput(int playerIndex) const {
    if (playerIndex < 0 || playerIndex >= MAX_NET_PLAYERS) return 0;
    return playerButtons[playerIndex];
}

int NetworkManager::FindDroppedItemAtTile(int tileX, int tileY, int layer) const {
    for (int i = 0; i < MAX_DROPPED_ITEMS; ++i) {
        if (droppedItems[i].isActive &&
            droppedItems[i].tileX == tileX &&
            droppedItems[i].tileY == tileY &&
            droppedItems[i].layer == (uint8_t)layer) {
            return i;
        }
    }
    return -1;
}

bool NetworkManager::ExecuteHostDrop(Entity* entities, int playerIndex, int slotIndex) {
    if (playerIndex < 0 || playerIndex >= MAX_NET_PLAYERS) return false;
    if (slotIndex < 0 || slotIndex >= InventoryComponent::SLOT_COUNT) return false;

    Entity& player = entities[playerIndex];
    if (!player.isActive || !player.hasInventory) return false;

    ItemSlot& slot = player.inventory.slots[slotIndex];
    if (slot.itemId <= 0) return false;

    // Визначаємо тайл під центром хітбокса гравця (тайл = 32x32)
    float centerX = player.transform.position.x + player.transform.size.x * 0.5f;
    float centerY = player.transform.position.y + player.transform.size.y * 0.5f;
    int tileX = (int)floorf(centerX / 32.0f);
    int tileY = (int)floorf(centerY / 32.0f);

    // На одному тайлі може лежати тільки один предмет
    if (FindDroppedItemAtTile(tileX, tileY, player.currentLayer) != -1) {
        return false;
    }

    int freeDropIdx = -1;
    for (int i = 0; i < MAX_DROPPED_ITEMS; ++i) {
        if (!droppedItems[i].isActive) {
            freeDropIdx = i;
            break;
        }
    }
    if (freeDropIdx == -1) return false;

    droppedItems[freeDropIdx].itemId = (int16_t)slot.itemId;
    droppedItems[freeDropIdx].durability = (int16_t)slot.durability;
    droppedItems[freeDropIdx].tileX = (int16_t)tileX;
    droppedItems[freeDropIdx].tileY = (int16_t)tileY;
    droppedItems[freeDropIdx].layer = (uint8_t)player.currentLayer;
    droppedItems[freeDropIdx].isActive = 1;

    slot.itemId = 0;
    slot.durability = 0;
    if (player.inventory.selectedSlot == slotIndex) {
        player.inventory.selectedSlot = -1;
    }

    droppedItemsDirty = true;
    return true;
}

bool NetworkManager::ExecuteHostPickup(Entity* entities, int playerIndex, int droppedIndex) {
    if (playerIndex < 0 || playerIndex >= MAX_NET_PLAYERS) return false;
    if (droppedIndex < 0 || droppedIndex >= MAX_DROPPED_ITEMS) return false;

    Entity& player = entities[playerIndex];
    if (!player.isActive || !player.hasInventory) return false;

    DroppedItem& drop = droppedItems[droppedIndex];
    if (!drop.isActive || drop.layer != (uint8_t)player.currentLayer) return false;

    // Перевіряємо дистанцію від гравця до центру тайла з предметом (до ~1.9 тайла = 60px)
    float playerCenterX = player.transform.position.x + player.transform.size.x * 0.5f;
    float playerCenterY = player.transform.position.y + player.transform.size.y * 0.5f;
    float itemCenterX = drop.tileX * 32.0f + 16.0f;
    float itemCenterY = drop.tileY * 32.0f + 16.0f;

    float dx = itemCenterX - playerCenterX;
    float dy = itemCenterY - playerCenterY;
    if (dx * dx + dy * dy > 60.0f * 60.0f) {
        return false;
    }

    // Шукаємо перший вільний слот в інвентарі гравця
    int freeSlot = -1;
    for (int s = 0; s < InventoryComponent::SLOT_COUNT; ++s) {
        if (player.inventory.slots[s].itemId == 0) {
            freeSlot = s;
            break;
        }
    }
    if (freeSlot == -1) return false;

    player.inventory.slots[freeSlot].itemId = drop.itemId;
    player.inventory.slots[freeSlot].durability = drop.durability;

    drop.isActive = 0;
    drop.itemId = 0;
    drop.durability = 0;

    droppedItemsDirty = true;
    return true;
}

bool NetworkManager::TryDropItem(Entity* entities, int entityCount, int playerIndex, int slotIndex, bool isTileBlocked) {
    if (isTileBlocked) return false;
    if (playerIndex < 0 || playerIndex >= entityCount) return false;

    if (mode == NET_MODE_HOST) {
        return ExecuteHostDrop(entities, playerIndex, slotIndex);
    } else if (mode == NET_MODE_CLIENT) {
        // Попередня локальна перевірка, чи вільний тайл
        const Entity& player = entities[playerIndex];
        if (!player.hasInventory || slotIndex < 0 || slotIndex >= InventoryComponent::SLOT_COUNT) return false;
        if (player.inventory.slots[slotIndex].itemId <= 0) return false;

        float centerX = player.transform.position.x + player.transform.size.x * 0.5f;
        float centerY = player.transform.position.y + player.transform.size.y * 0.5f;
        int tileX = (int)floorf(centerX / 32.0f);
        int tileY = (int)floorf(centerY / 32.0f);
        if (FindDroppedItemAtTile(tileX, tileY, player.currentLayer) != -1) return false;

        SendItemAction(ITEM_ACTION_DROP, (int16_t)slotIndex);
        return true;
    }
    return false;
}

bool NetworkManager::TryPickupItem(Entity* entities, int entityCount, int playerIndex, int droppedIndex) {
    if (playerIndex < 0 || playerIndex >= entityCount) return false;
    if (droppedIndex < 0 || droppedIndex >= MAX_DROPPED_ITEMS) return false;

    if (mode == NET_MODE_HOST) {
        return ExecuteHostPickup(entities, playerIndex, droppedIndex);
    } else if (mode == NET_MODE_CLIENT) {
        const Entity& player = entities[playerIndex];
        if (!player.hasInventory) return false;

        bool hasFreeSlot = false;
        for (int s = 0; s < InventoryComponent::SLOT_COUNT; ++s) {
            if (player.inventory.slots[s].itemId == 0) {
                hasFreeSlot = true;
                break;
            }
        }
        if (!hasFreeSlot) return false;

        SendItemAction(ITEM_ACTION_PICKUP, (int16_t)droppedIndex);
        return true;
    }
    return false;
}

void NetworkManager::SendItemAction(uint8_t actionType, int16_t slotOrIndex) {
    if (mode != NET_MODE_CLIENT || !isConnected || localPlayerIndex < 0 || serverPeerPtr == nullptr) return;

    ItemActionPacket pkt = { PACKET_ITEM_ACTION, actionType, slotOrIndex };
    ENetPacket* packet = enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE);
    enet_peer_send((ENetPeer*)serverPeerPtr, 1, packet);
}

void NetworkManager::BroadcastDroppedItems() {
    if (mode != NET_MODE_HOST || hostPtr == nullptr || connectedPlayersCount <= 1) return;

    DroppedItemsPacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.type = PACKET_DROPPED_ITEMS;
    pkt.count = MAX_DROPPED_ITEMS;
    memcpy(pkt.items, droppedItems, sizeof(droppedItems));

    ENetPacket* packet = enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_RELIABLE);
    enet_host_broadcast((ENetHost*)hostPtr, 1, packet);
}

void NetworkManager::PollEvents(Entity* entities) {
    if (hostPtr == nullptr) return;

    ENetHost* host = (ENetHost*)hostPtr;
    ENetEvent event;

    while (enet_host_service(host, &event, 0) > 0) {
        switch (event.type) {
            case ENET_EVENT_TYPE_CONNECT: {
                if (mode == NET_MODE_HOST) {
                    int assignedSlot = -1;
                    for (int i = 1; i < MAX_NET_PLAYERS; ++i) {
                        if (!entities[i].isActive) {
                            assignedSlot = i;
                            break;
                        }
                    }

                    if (assignedSlot == -1) {
                        std::cout << "[NET] Сервер переповнений, відхилено підключення." << std::endl;
                        enet_peer_disconnect_now(event.peer, 0);
                        break;
                    }

                    event.peer->data = (void*)(intptr_t)assignedSlot;

                    entities[assignedSlot].isActive = true;
                    entities[assignedSlot].currentLayer = 1;
                    entities[assignedSlot].isNoclip = false;
                    entities[assignedSlot].transform.position = GetPlayerSpawnPosition(assignedSlot);
                    if (entities[assignedSlot].hasHealth) {
                        entities[assignedSlot].health.currentHealth = entities[assignedSlot].health.maxHealth;
                    }
                    playerButtons[assignedSlot] = 0;
                    connectedPlayersCount++;

                    WelcomePacket welcomePkt = { PACKET_WELCOME, (uint8_t)assignedSlot };
                    ENetPacket* packet = enet_packet_create(&welcomePkt, sizeof(welcomePkt), ENET_PACKET_FLAG_RELIABLE);
                    enet_peer_send(event.peer, 1, packet);

                    // Надсилаємо новому гравцю поточний стан предметів на землі
                    droppedItemsDirty = true;

                    std::cout << "[NET] Гравець підключився у слот " << assignedSlot
                              << " (" << connectedPlayersCount << "/4)." << std::endl;
                }
                else if (mode == NET_MODE_CLIENT) {
                    isConnected = true;
                    std::cout << "[NET] З'єднано з сервером, очікування призначення слоту..." << std::endl;
                }
                break;
            }

            case ENET_EVENT_TYPE_RECEIVE: {
                if (event.packet->dataLength >= 1) {
                    uint8_t packetType = event.packet->data[0];

                    if (mode == NET_MODE_HOST) {
                        int slot = (int)(intptr_t)event.peer->data;
                        if (slot >= 1 && slot < MAX_NET_PLAYERS) {
                            if (packetType == PACKET_INPUT && event.packet->dataLength == sizeof(InputPacket)) {
                                InputPacket* pkt = (InputPacket*)event.packet->data;
                                playerButtons[slot] = pkt->buttons;
                                entities[slot].currentLayer = pkt->layer;
                                entities[slot].isNoclip = (pkt->noclip != 0);
                            }
                            else if (packetType == PACKET_ITEM_ACTION && event.packet->dataLength == sizeof(ItemActionPacket)) {
                                ItemActionPacket* pkt = (ItemActionPacket*)event.packet->data;
                                if (pkt->actionType == ITEM_ACTION_DROP) {
                                    ExecuteHostDrop(entities, slot, pkt->slotOrIndex);
                                } else if (pkt->actionType == ITEM_ACTION_PICKUP) {
                                    ExecuteHostPickup(entities, slot, pkt->slotOrIndex);
                                }
                            }
                        }
                    }
                    else if (mode == NET_MODE_CLIENT) {
                        if (packetType == PACKET_WELCOME && event.packet->dataLength == sizeof(WelcomePacket)) {
                            WelcomePacket* pkt = (WelcomePacket*)event.packet->data;
                            localPlayerIndex = pkt->playerIndex;
                            if (localPlayerIndex >= 0 && localPlayerIndex < MAX_NET_PLAYERS) {
                                entities[localPlayerIndex].isActive = true;
                                entities[localPlayerIndex].transform.position = GetPlayerSpawnPosition(localPlayerIndex);
                            }
                            std::cout << "[NET] Отримано слот гравця: Player " << (localPlayerIndex + 1) << std::endl;
                        }
                        else if (packetType == PACKET_WORLD_STATE && event.packet->dataLength == sizeof(WorldStatePacket)) {
                            memcpy(&latestWorldState, event.packet->data, sizeof(WorldStatePacket));
                            hasNewWorldState = true;
                        }
                        else if (packetType == PACKET_DROPPED_ITEMS && event.packet->dataLength == sizeof(DroppedItemsPacket)) {
                            DroppedItemsPacket* pkt = (DroppedItemsPacket*)event.packet->data;
                            int copyCount = (pkt->count < MAX_DROPPED_ITEMS) ? pkt->count : MAX_DROPPED_ITEMS;
                            memcpy(droppedItems, pkt->items, sizeof(DroppedItem) * copyCount);
                        }
                    }
                }
                enet_packet_destroy(event.packet);
                break;
            }

            case ENET_EVENT_TYPE_DISCONNECT: {
                if (mode == NET_MODE_HOST) {
                    int slot = (int)(intptr_t)event.peer->data;
                    if (slot >= 1 && slot < MAX_NET_PLAYERS && entities[slot].isActive) {
                        entities[slot].isActive = false;
                        playerButtons[slot] = 0;
                        connectedPlayersCount--;
                        std::cout << "[NET] Гравець зі слоту " << slot
                                  << " вийшов (" << connectedPlayersCount << "/4)." << std::endl;
                    }
                    event.peer->data = nullptr;
                }
                else if (mode == NET_MODE_CLIENT) {
                    std::cout << "[NET] Відключено від сервера." << std::endl;
                    isConnected = false;
                    localPlayerIndex = -1;
                    serverPeerPtr = nullptr;
                }
                break;
            }

            default:
                break;
        }
    }
}

void NetworkManager::SendInput(uint8_t buttons, uint8_t layer, bool noclip) {
    if (mode != NET_MODE_CLIENT || !isConnected || localPlayerIndex < 0 || serverPeerPtr == nullptr) return;

    InputPacket pkt = { PACKET_INPUT, buttons, layer, (uint8_t)(noclip ? 1 : 0) };
    ENetPacket* packet = enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_UNSEQUENCED);
    enet_peer_send((ENetPeer*)serverPeerPtr, 0, packet);
}

void NetworkManager::BroadcastWorldState(const Entity* entities, int entityCount) {
    if (mode != NET_MODE_HOST || hostPtr == nullptr || connectedPlayersCount <= 1) return;

    WorldStatePacket pkt;
    memset(&pkt, 0, sizeof(pkt));
    pkt.type = PACKET_WORLD_STATE;
    pkt.entityCount = (uint8_t)((entityCount < 32) ? entityCount : 32);

    for (int i = 0; i < pkt.entityCount; ++i) {
        const Entity& e = entities[i];
        pkt.entities[i].id = (int16_t)e.id;
        pkt.entities[i].x = e.transform.position.x;
        pkt.entities[i].y = e.transform.position.y;
        pkt.entities[i].currentHealth = e.hasHealth ? (int16_t)e.health.currentHealth : 100;
        pkt.entities[i].fatigue = e.hasPlayerNeeds ? (uint8_t)e.playerNeeds.fatigue : 0;
        pkt.entities[i].heat = e.hasPlayerNeeds ? (uint8_t)e.playerNeeds.heat : 0;
        pkt.entities[i].isActive = e.isActive ? 1 : 0;
        pkt.entities[i].currentLayer = (uint8_t)e.currentLayer;

        if (e.hasInventory) {
            memcpy(pkt.entities[i].slots, e.inventory.slots, sizeof(ItemSlot) * 6);
        }
    }

    ENetPacket* packet = enet_packet_create(&pkt, sizeof(pkt), ENET_PACKET_FLAG_UNSEQUENCED);
    enet_host_broadcast((ENetHost*)hostPtr, 0, packet);
}

void NetworkManager::ApplyWorldState(Entity* entities, int entityCount) {
    int count = (latestWorldState.entityCount < entityCount) ? latestWorldState.entityCount : entityCount;

    for (int i = 0; i < count; ++i) {
        Entity& e = entities[i];
        const NetEntityState& net = latestWorldState.entities[i];

        bool wasActive = e.isActive;
        e.isActive = (net.isActive != 0);

        if (i != localPlayerIndex) {
            e.currentLayer = net.currentLayer;
        }

        if (e.hasHealth) e.health.currentHealth = net.currentHealth;
        if (e.hasPlayerNeeds) {
            e.playerNeeds.fatigue = net.fatigue;
            e.playerNeeds.heat = net.heat;
        }
        if (e.hasInventory) {
            memcpy(e.inventory.slots, net.slots, sizeof(ItemSlot) * 6);
        }

        if (!wasActive || !hasTargetPosition[i]) {
            e.transform.position.x = net.x;
            e.transform.position.y = net.y;
        }

        targetPositions[i] = (Vector2){ net.x, net.y };
        hasTargetPosition[i] = true;
    }
}

void NetworkManager::InterpolateEntities(Entity* entities, int entityCount, float deltaTime) const {
    int count = (entityCount < 32) ? entityCount : 32;
    const float lerpRate = 30.0f;
    float alpha = 1.0f - expf(-lerpRate * deltaTime);

    for (int i = 0; i < count; ++i) {
        if (!entities[i].isActive || !hasTargetPosition[i]) continue;

        float dx = targetPositions[i].x - entities[i].transform.position.x;
        float dy = targetPositions[i].y - entities[i].transform.position.y;
        float distSq = dx * dx + dy * dy;

        if (i == localPlayerIndex) {
            if (distSq > 64.0f * 64.0f) {
                entities[i].transform.position = targetPositions[i];
            }
        } else {
            if (distSq > 160.0f * 160.0f || distSq < 0.25f) {
                entities[i].transform.position = targetPositions[i];
            } else {
                entities[i].transform.position.x += dx * alpha;
                entities[i].transform.position.y += dy * alpha;
            }
        }
    }
}

void NetworkManager::Sync(Entity* entities, int entityCount, uint8_t localInputButtons, float deltaTime) {
    PollEvents(entities);

    if (mode == NET_MODE_HOST) {
        if (droppedItemsDirty) {
            BroadcastDroppedItems();
            droppedItemsDirty = false;
        }

        syncTimer += deltaTime;
        if (syncTimer >= (1.0f / 60.0f)) {
            syncTimer = 0.0f;
            BroadcastWorldState(entities, entityCount);
        }
    }
    else if (mode == NET_MODE_CLIENT) {
        uint8_t myLayer = 1;
        bool myNoclip = false;
        if (localPlayerIndex >= 0 && localPlayerIndex < entityCount) {
            myLayer = (uint8_t)entities[localPlayerIndex].currentLayer;
            myNoclip = entities[localPlayerIndex].isNoclip;
        }

        SendInput(localInputButtons, myLayer, myNoclip);
        if (hasNewWorldState) {
            ApplyWorldState(entities, entityCount);
            hasNewWorldState = false;
        }
        InterpolateEntities(entities, entityCount, deltaTime);
    }
}