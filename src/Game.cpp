#include "Game.hpp"
#include <cmath>
#include <cstring>

Game::Game(int windowWidth, int windowHeight, const char* windowTitle) {
    SetConfigFlags(FLAG_VSYNC_HINT);
    InitWindow(windowWidth, windowHeight, windowTitle);
    SetTargetFPS(60);

    prisonMap.LoadFromCmap("assets/maps/central_park.cmap", &worldObjects);
    shadowMap.Rebuild(prisonMap, worldObjects, Tilemap::LAYER_GROUND);
    itemDatabase.Load("assets/textures/items.png", "assets/items/items.cfg");
    inventoryUI.Load("assets/textures/ui.png", "assets/tilesets/ui.cfg");
    characterRenderer.Load("assets/textures/characters.png", "assets/characters/characters.cfg");

    entityCount = 0;
    memset(entities, 0, sizeof(entities));

    Color playerColors[4] = { BLUE, RED, GREEN, YELLOW };
    const char* playerNames[4] = { "Player 1", "Player 2", "Player 3", "Player 4" };

    for (int i = 0; i < NetworkManager::MAX_NET_PLAYERS; ++i) {
        ControllerType ctrl = (i == 0) ? CONTROLLER_LOCAL_PLAYER : CONTROLLER_NETWORK_PLAYER;
        entities[entityCount] = EntityFactory::CreatePlayer(
            i, playerNames[i], NetworkManager::GetPlayerSpawnPosition(i), playerColors[i], ctrl
        );
        entities[entityCount].isActive = false;
        entityCount++;
    }

    entities[entityCount++] = EntityFactory::CreateOfficer(
        4, (Vector2){ 2016.0f, 1312.0f }
    );

    currentState = STATE_MENU;
    strcpy(ipInputBuffer, "127.0.0.1");
    ipInputLength = (int)strlen(ipInputBuffer);
    showDebugObjects = false;

    viewWidth = windowWidth;
    viewHeight = windowHeight;
    virtualScreen = LoadRenderTexture(viewWidth, viewHeight);
    SetTextureFilter(virtualScreen.texture, TEXTURE_FILTER_POINT);

    activeLayer = Tilemap::LAYER_GROUND;

    gameCamera.Init(viewWidth, viewHeight, 1.5f);
    float sidebarHalfW = ((float)viewHeight / 240.0f) * 11.0f;
    Vector2 startCenter = {
        entities[0].transform.position.x + entities[0].transform.size.x * 0.5f,
        entities[0].transform.position.y + entities[0].transform.size.y * 0.5f
    };
    gameCamera.SetTargetImmediate(
        startCenter,
        sidebarHalfW,
        (float)(prisonMap.GetWidth() * Tilemap::SCREEN_TILE_SIZE),
        (float)(prisonMap.GetHeight() * Tilemap::SCREEN_TILE_SIZE)
    );
}

Game::~Game() {
    network.Shutdown();
    characterRenderer.Unload();
    inventoryUI.Unload();
    itemDatabase.Unload();
    worldObjects.Unload();
    prisonMap.Unload();
    UnloadRenderTexture(virtualScreen);
    CloseWindow();
}

void Game::ToggleStretchFullscreen() {
    if (!IsWindowFullscreen()) {
        int monitor = GetCurrentMonitor();
        SetWindowSize(GetMonitorWidth(monitor), GetMonitorHeight(monitor));
        ToggleFullscreen();
    } else {
        ToggleFullscreen();
        SetWindowSize(viewWidth, viewHeight);
    }
}

uint8_t Game::ReadLocalInput() const {
    uint8_t buttons = INPUT_NONE;

    if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP))    buttons |= INPUT_UP;
    if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN))  buttons |= INPUT_DOWN;
    if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT))  buttons |= INPUT_LEFT;
    if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) buttons |= INPUT_RIGHT;
    if (IsKeyPressed(KEY_E))                      buttons |= INPUT_INTERACT;
    if (IsKeyPressed(KEY_SPACE))                  buttons |= INPUT_ATTACK;

    return buttons;
}

void Game::SimulateEntityMovement(Entity& entity, uint8_t inputButtons, float deltaTime) {
    float rawX = 0.0f;
    float rawY = 0.0f;

    if (inputButtons & INPUT_UP)    rawY -= 1.0f;
    if (inputButtons & INPUT_DOWN)  rawY += 1.0f;
    if (inputButtons & INPUT_LEFT)  rawX -= 1.0f;
    if (inputButtons & INPUT_RIGHT) rawX += 1.0f;

    if (rawX == 0.0f && rawY == 0.0f) return;

    float movementSpeed = 160.0f;
    if (entity.hasAttributes) {
        movementSpeed += entity.attributes.speed * 2.5f;
    }

    auto isBlocked = [&](float testX, float testY) -> bool {
        if (entity.isNoclip) return false;
        Rectangle box = { testX, testY, entity.transform.size.x, entity.transform.size.y };
        return prisonMap.CheckCollisionAABB(box, entity.currentLayer) ||
               worldObjects.CheckCollisionAABB(box, entity.currentLayer);
    };

    float totalStep = movementSpeed * deltaTime;
    int subSteps = (int)ceilf(totalStep);
    if (subSteps < 1) subSteps = 1;
    float step = totalStep / (float)subSteps;

    const float maxCornerSnap = 10.0f;

    for (int s = 0; s < subSteps; ++s) {
        bool canMoveX = (rawX != 0.0f) && !isBlocked(entity.transform.position.x + rawX * step, entity.transform.position.y);
        bool canMoveY = (rawY != 0.0f) && !isBlocked(entity.transform.position.x, entity.transform.position.y + rawY * step);

        float moveX = canMoveX ? rawX : 0.0f;
        float moveY = canMoveY ? rawY : 0.0f;

        if (moveX != 0.0f && moveY != 0.0f) {
            const float invSqrt2 = 0.70710678f;
            moveX *= invSqrt2;
            moveY *= invSqrt2;
        }

        bool movedX = false;
        bool movedY = false;

        if (moveX != 0.0f) {
            float nextX = entity.transform.position.x + moveX * step;
            if (!isBlocked(nextX, entity.transform.position.y)) {
                entity.transform.position.x = nextX;
                movedX = true;
            }
        }

        if (moveY != 0.0f) {
            float nextY = entity.transform.position.y + moveY * step;
            if (!isBlocked(entity.transform.position.x, nextY)) {
                entity.transform.position.y = nextY;
                movedY = true;
            }
        }

        // Corner Correction спрацьовує ТІЛЬКИ якщо ми ще не рухалися по перпендикулярній осі (!movedX / !movedY),
        // щоб ніколи не подвоювати крок і не створювати ривків вздовж стін.
        if (rawY != 0.0f && !canMoveY && !movedX) {
            float probeY = entity.transform.position.y + rawY * step;
            for (float offset = 1.0f; offset <= maxCornerSnap; offset += 1.0f) {
                if (rawX <= 0.0f &&
                    !isBlocked(entity.transform.position.x - offset, probeY) &&
                    !isBlocked(entity.transform.position.x - offset, entity.transform.position.y)) {
                    float slide = (step < offset) ? step : offset;
                    entity.transform.position.x -= slide;
                    break;
                }
                if (rawX >= 0.0f &&
                    !isBlocked(entity.transform.position.x + offset, probeY) &&
                    !isBlocked(entity.transform.position.x + offset, entity.transform.position.y)) {
                    float slide = (step < offset) ? step : offset;
                    entity.transform.position.x += slide;
                    break;
                }
            }
        } else if (rawX != 0.0f && !canMoveX && !movedY) {
            float probeX = entity.transform.position.x + rawX * step;
            for (float offset = 1.0f; offset <= maxCornerSnap; offset += 1.0f) {
                if (rawY <= 0.0f &&
                    !isBlocked(probeX, entity.transform.position.y - offset) &&
                    !isBlocked(entity.transform.position.x, entity.transform.position.y - offset)) {
                    float slide = (step < offset) ? step : offset;
                    entity.transform.position.y -= slide;
                    break;
                }
                if (rawY >= 0.0f &&
                    !isBlocked(probeX, entity.transform.position.y + offset) &&
                    !isBlocked(entity.transform.position.x, entity.transform.position.y + offset)) {
                    float slide = (step < offset) ? step : offset;
                    entity.transform.position.y += slide;
                    break;
                }
            }
        }
    }
}

void Game::UpdateMenu() {
    if (IsKeyPressed(KEY_ONE) || IsKeyPressed(KEY_KP_1)) {
        if (network.StartHost(entities)) currentState = STATE_PLAYING;
    }
    else if (IsKeyPressed(KEY_TWO) || IsKeyPressed(KEY_KP_2)) {
        if (network.ConnectToHost("127.0.0.1")) currentState = STATE_PLAYING;
    }
    else if (IsKeyPressed(KEY_THREE) || IsKeyPressed(KEY_KP_3)) {
        ipInputBuffer[0] = '\0';
        ipInputLength = 0;
        currentState = STATE_ENTER_IP;
    }
}

void Game::UpdateEnterIP() {
    int key = GetCharPressed();
    while (key > 0) {
        if (((key >= '0' && key <= '9') || key == '.') && ipInputLength < 30) {
            ipInputBuffer[ipInputLength++] = (char)key;
            ipInputBuffer[ipInputLength] = '\0';
        }
        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE) && ipInputLength > 0) {
        ipInputBuffer[--ipInputLength] = '\0';
    }

    if (IsKeyPressed(KEY_ENTER) && ipInputLength > 0) {
        if (network.ConnectToHost(ipInputBuffer)) currentState = STATE_PLAYING;
    }

    if (IsKeyPressed(KEY_ESCAPE)) {
        currentState = STATE_MENU;
    }
}

void Game::UpdatePlaying(float deltaTime) {
    int myIdx = network.GetLocalPlayerIndex();

    if (IsKeyPressed(KEY_F1)) {
        showDebugObjects = !showDebugObjects;
        if (myIdx >= 0 && myIdx < entityCount) {
            entities[myIdx].isNoclip = showDebugObjects;
        }
    }

    if (IsKeyPressed(KEY_F2)) {
        activeLayer = (activeLayer + 1) % Tilemap::LAYER_COUNT;
        if (myIdx >= 0 && myIdx < entityCount) {
            entities[myIdx].currentLayer = activeLayer;
        }
    }

    if (IsKeyPressed(KEY_F5)) {
        if (myIdx >= 0 && myIdx < entityCount && entities[myIdx].hasInventory) {
            InventoryComponent& inv = entities[myIdx].inventory;
            for (int keyId = 1; keyId <= 5; ++keyId) {
                bool alreadyHas = false;
                for (int s = 0; s < InventoryComponent::SLOT_COUNT; ++s) {
                    if (inv.slots[s].itemId == keyId) {
                        alreadyHas = true;
                        break;
                    }
                }
                if (alreadyHas) continue;

                for (int s = 0; s < InventoryComponent::SLOT_COUNT; ++s) {
                    if (inv.slots[s].itemId == 0) {
                        const ItemDefinition* def = itemDatabase.GetItem(keyId);
                        inv.slots[s].itemId = keyId;
                        inv.slots[s].durability = (def && def->maxDurability > 0) ? def->maxDurability : 100;
                        break;
                    }
                }
            }
        }
    }

    worldObjects.Update(deltaTime);

    uint8_t localButtons = ReadLocalInput();

    Vector2 prevPositions[MAX_ENTITIES];
    for (int i = 0; i < entityCount; ++i) {
        prevPositions[i] = entities[i].transform.position;
    }

    if (network.GetMode() == NET_MODE_HOST) {
        if (entities[0].isActive) {
            SimulateEntityMovement(entities[0], localButtons, deltaTime);
        }
        for (int i = 1; i < NetworkManager::MAX_NET_PLAYERS; ++i) {
            if (entities[i].isActive) {
                SimulateEntityMovement(entities[i], network.GetPlayerInput(i), deltaTime);
            }
        }
    } else if (network.GetMode() == NET_MODE_CLIENT) {
        if (myIdx >= 0 && myIdx < entityCount && entities[myIdx].isActive) {
            SimulateEntityMovement(entities[myIdx], localButtons, deltaTime);
        }
    }

    network.Sync(entities, entityCount, localButtons, deltaTime);

    for (int i = 0; i < entityCount; ++i) {
        if (entities[i].isActive) {
            Vector2 moveDelta = {
                entities[i].transform.position.x - prevPositions[i].x,
                entities[i].transform.position.y - prevPositions[i].y
            };
            characterRenderer.UpdateEntityAnimation(entities[i], moveDelta, deltaTime);
        }
    }

    myIdx = network.GetLocalPlayerIndex();
    if (myIdx >= 0 && myIdx < entityCount) {
        entities[myIdx].currentLayer = activeLayer;
        entities[myIdx].isNoclip = showDebugObjects;

        float sidebarHalfW = ((float)viewHeight / 242.0f) * 11.0f;
        Vector2 playerCenter = {
            entities[myIdx].transform.position.x + entities[myIdx].transform.size.x * 0.5f,
            entities[myIdx].transform.position.y + entities[myIdx].transform.size.y * 0.5f
        };
        gameCamera.Update(
            playerCenter,
            sidebarHalfW,
            (float)(prisonMap.GetWidth() * Tilemap::SCREEN_TILE_SIZE),
            (float)(prisonMap.GetHeight() * Tilemap::SCREEN_TILE_SIZE),
            deltaTime
        );

        int dropSlot = -1;
        bool droppedFromUI = false;
        if (entities[myIdx].hasInventory) {
            droppedFromUI = inventoryUI.Update(entities[myIdx].inventory, itemDatabase, viewWidth, viewHeight, deltaTime, &dropSlot);
        }

        // 1. Скидання предмета на поточний тайл при ПКМ по слоту інвентаря
        if (droppedFromUI && dropSlot >= 0) {
            int tileX = (int)floorf(playerCenter.x / (float)Tilemap::SCREEN_TILE_SIZE);
            int tileY = (int)floorf(playerCenter.y / (float)Tilemap::SCREEN_TILE_SIZE);
            Rectangle tileBox = {
                tileX * (float)Tilemap::SCREEN_TILE_SIZE + 4.0f,
                tileY * (float)Tilemap::SCREEN_TILE_SIZE + 4.0f,
                (float)Tilemap::SCREEN_TILE_SIZE - 8.0f,
                (float)Tilemap::SCREEN_TILE_SIZE - 8.0f
            };
            bool blocked = prisonMap.CheckCollisionAABB(tileBox, entities[myIdx].currentLayer);
            network.TryDropItem(entities, entityCount, myIdx, dropSlot, blocked);
        }
        // 2. Підбір лежачого предмета з землі при ПКМ у ігровому світі
        else if (IsMouseButtonPressed(MOUSE_RIGHT_BUTTON) && !inventoryUI.IsModalOpen()) {
            Vector2 rawMouse = GetMousePosition();
            float scaleX = (GetScreenWidth() > 0) ? ((float)viewWidth / (float)GetScreenWidth()) : 1.0f;
            float scaleY = (GetScreenHeight() > 0) ? ((float)viewHeight / (float)GetScreenHeight()) : 1.0f;
            Vector2 virtualMouse = { rawMouse.x * scaleX, rawMouse.y * scaleY };

            Vector2 worldMouse = GetScreenToWorld2D(virtualMouse, gameCamera.GetRaw());
            int hoverTileX = (int)floorf(worldMouse.x / (float)Tilemap::SCREEN_TILE_SIZE);
            int hoverTileY = (int)floorf(worldMouse.y / (float)Tilemap::SCREEN_TILE_SIZE);

            int droppedIdx = network.FindDroppedItemAtTile(hoverTileX, hoverTileY, entities[myIdx].currentLayer);
            if (droppedIdx != -1) {
                network.TryPickupItem(entities, entityCount, myIdx, droppedIdx);
            }
        }
    }
}

void Game::DrawMenu() {
    ClearBackground((Color){ 24, 28, 36, 255 });

    DrawText("PRISON GAME - MULTIPLAYER", 80, 80, 36, GOLD);
    DrawText(TextFormat("Loaded Map: %s", prisonMap.GetPrisonName()), 80, 130, 20, LIGHTGRAY);

    DrawText("[1] Host Game (Listen Server - Player 1)", 80, 210, 22, SKYBLUE);
    DrawText("[2] Join Localhost 127.0.0.1 (Player 2)", 80, 250, 22, GREEN);
    DrawText("[3] Join by IP Address", 80, 290, 22, ORANGE);
}

void Game::DrawEnterIP() {
    ClearBackground((Color){ 24, 28, 36, 255 });

    DrawText("Enter Host IP Address:", 80, 120, 26, GOLD);
    DrawRectangle(80, 170, 360, 44, DARKGRAY);
    DrawRectangleLines(80, 170, 360, 44, WHITE);
    DrawText(ipInputBuffer, 95, 180, 24, RAYWHITE);

    DrawText("Press ENTER to connect | ESC to go back", 80, 235, 18, LIGHTGRAY);
}

void Game::DrawPlaying() {
    ClearBackground(BLACK);

    auto drawDroppedLayer = [&](int layer) {
        const DroppedItem* items = network.GetDroppedItems();
        int maxItems = network.GetDroppedItemCount();
        const float tileSize = (float)Tilemap::SCREEN_TILE_SIZE;

        for (int i = 0; i < maxItems; ++i) {
            if (!items[i].isActive || items[i].layer != (uint8_t)layer) continue;

            Rectangle itemRect = {
                items[i].tileX * tileSize,
                items[i].tileY * tileSize,
                tileSize,
                tileSize
            };
            itemDatabase.DrawItemIcon(items[i].itemId, itemRect, 1.0f);
        }
    };

    BeginMode2D(gameCamera.GetRaw());

        if (activeLayer == Tilemap::LAYER_VENTS) {
            prisonMap.Draw(Tilemap::LAYER_GROUND, 1.0f);
            shadowMap.Draw(1.0f);
            worldObjects.Draw(Tilemap::LAYER_GROUND);
            drawDroppedLayer(Tilemap::LAYER_GROUND);

            for (int i = 0; i < entityCount; ++i) {
                if (entities[i].isActive && entities[i].currentLayer == Tilemap::LAYER_GROUND) {
                    DrawEntity(entities[i]);
                }
            }

            DrawRectangle(
                0, 0,
                prisonMap.GetWidth() * Tilemap::SCREEN_TILE_SIZE,
                prisonMap.GetHeight() * Tilemap::SCREEN_TILE_SIZE,
                Fade(BLACK, 0.55f)
            );

            prisonMap.Draw(Tilemap::LAYER_VENTS, 0.85f);
            worldObjects.Draw(Tilemap::LAYER_VENTS);
            drawDroppedLayer(Tilemap::LAYER_VENTS);

            for (int i = 0; i < entityCount; ++i) {
                if (entities[i].isActive && entities[i].currentLayer == Tilemap::LAYER_VENTS) {
                    DrawEntity(entities[i]);
                }
            }
        } else {
            prisonMap.Draw(activeLayer, 1.0f);

            if (activeLayer == Tilemap::LAYER_GROUND) {
                shadowMap.Draw(1.0f);
            }

            worldObjects.Draw(activeLayer);
            drawDroppedLayer(activeLayer);

            for (int i = 0; i < entityCount; ++i) {
                if (entities[i].isActive && entities[i].currentLayer == activeLayer) {
                    DrawEntity(entities[i]);
                }
            }
        }

        if (showDebugObjects) {
            prisonMap.DrawSolidDebug(activeLayer);
            worldObjects.DrawDebug(activeLayer);
        }

    EndMode2D();

    int myIdx = network.GetLocalPlayerIndex();

    if (myIdx >= 0 && myIdx < entityCount && entities[myIdx].hasInventory) {
        const Entity& me = entities[myIdx];
        inventoryUI.Draw(
            me.inventory, itemDatabase, me.name,
            me.playerNeeds.money, me.health.currentHealth, me.playerNeeds.heat, me.playerNeeds.fatigue,
            me.attributes.strength, me.attributes.speed, me.attributes.intellect,
            viewWidth, viewHeight
        );
    }
}

void Game::DrawEntity(const Entity& currentEntity) const {
    characterRenderer.DrawEntity(currentEntity);
}

void Game::Run() {
    while (!WindowShouldClose()) {
        float deltaTime = GetFrameTime();

        bool altEnter = IsKeyPressed(KEY_ENTER) && (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT));
        if (IsKeyPressed(KEY_F11) || altEnter) {
            ToggleStretchFullscreen();
        }

        if (currentState == STATE_MENU) {
            UpdateMenu();
        } else if (currentState == STATE_ENTER_IP) {
            UpdateEnterIP();
        } else {
            UpdatePlaying(deltaTime);
        }

        BeginTextureMode(virtualScreen);
            if (currentState == STATE_MENU) {
                DrawMenu();
            } else if (currentState == STATE_ENTER_IP) {
                DrawEnterIP();
            } else {
                DrawPlaying();
            }
        EndTextureMode();

        BeginDrawing();
            ClearBackground(BLACK);
            Rectangle source = {
                0.0f,
                0.0f,
                (float)virtualScreen.texture.width,
                -(float)virtualScreen.texture.height
            };
            Rectangle destination = {
                0.0f,
                0.0f,
                (float)GetScreenWidth(),
                (float)GetScreenHeight()
            };
            DrawTexturePro(virtualScreen.texture, source, destination, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        EndDrawing();
    }
}