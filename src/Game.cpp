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

    uint8_t entityKeyMask = entity.hasInventory ? itemDatabase.GetInventoryKeyMask(entity.inventory) : KEY_MASK_NONE;
    bool entityIsAI = (entity.controller == CONTROLLER_AI);

    auto isBlocked = [&](float testX, float testY) -> bool {
        if (entity.isNoclip) return false;
        Rectangle box = { testX, testY, entity.transform.size.x, entity.transform.size.y };
        return prisonMap.CheckCollisionAABB(box, entity.currentLayer) ||
               worldObjects.CheckCollisionAABB(box, entity.currentLayer, entityKeyMask, entityIsAI);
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
    int localPlayerIdx = network.GetLocalPlayerIndex();
    if (localPlayerIdx < 0 && network.GetMode() == NET_MODE_NONE) {
        localPlayerIdx = 0;
    }

    // 1. Зчитуємо локальний ввід та сервісні клавіші (F1 — дебаг, F2 — шари, F5 — ключі, V — noclip)
    uint8_t localInputButtons = 0;
    if (localPlayerIdx >= 0 && localPlayerIdx < entityCount) {
        Entity& me = entities[localPlayerIdx];

        if (inventoryUI.GetActiveTab() == HUD_TAB_NONE) {
            localInputButtons = ReadLocalInput();
        }

        if (IsKeyPressed(KEY_F1)) {
            me.isNoclip = !me.isNoclip;
            showDebugObjects = me.isNoclip;
        }

        if (IsKeyPressed(KEY_F2)) {
            activeLayer = (activeLayer + 1) % Tilemap::LAYER_COUNT;
            me.currentLayer = activeLayer;
            shadowMap.Rebuild(prisonMap, worldObjects, activeLayer);
        }

        if (IsKeyPressed(KEY_F5) && me.hasInventory) {
            for (int k = 0; k < 5 && k < InventoryComponent::SLOT_COUNT; ++k) {
                me.inventory.slots[k] = (ItemSlot){ k + 1, 100 };
            }
        }

        if (IsKeyPressed(KEY_V)) {
            me.isNoclip = !me.isNoclip;
        }
    }

    // Запам'ятовуємо позиції до симуляції/мережі для точного розрахунку напрямку й швидкості анімації
    Vector2 prevPositions[MAX_ENTITIES];
    for (int i = 0; i < entityCount; ++i) {
        prevPositions[i] = entities[i].transform.position;
    }

    // 2. Синхронізація мережі (ENet) + передача карти/об'єктів/бази предметів
    network.Sync(entities, entityCount, localInputButtons, deltaTime, &prisonMap, &worldObjects, &itemDatabase);

    // 3. Оновлення об'єктів світу (включаючи автоматичне відкривання дверей за ключами в інвентарі)
    worldObjects.Update(deltaTime, entities, entityCount, &itemDatabase);

    // 4. Оновлення руху, колізій та анімації всіх активних сутностей
    for (int i = 0; i < entityCount; ++i) {
        Entity& ent = entities[i];
        if (!ent.isActive) continue;

        uint8_t buttons = 0;
        if (ent.controller == CONTROLLER_LOCAL_PLAYER) {
            buttons = localInputButtons;
        } else if (ent.controller == CONTROLLER_NETWORK_PLAYER) {
            buttons = (network.GetMode() == NET_MODE_HOST) ? network.GetPlayerInput(i) : 0;
        }

        if (network.GetMode() != NET_MODE_CLIENT || i == localPlayerIdx) {
            SimulateEntityMovement(ent, buttons, deltaTime);
        }

        Vector2 moveDelta = {
            ent.transform.position.x - prevPositions[i].x,
            ent.transform.position.y - prevPositions[i].y
        };
        characterRenderer.UpdateEntityAnimation(ent, moveDelta, deltaTime);
    }

    // 5. Оновлення HUD інвентаря + скидання предмета по ПКМ на слоту
    int dropSlot = -1;
    if (localPlayerIdx >= 0 && localPlayerIdx < entityCount && entities[localPlayerIdx].hasInventory) {
        Entity& me = entities[localPlayerIdx];
        bool dropRequested = inventoryUI.Update(me.inventory, itemDatabase, viewWidth, viewHeight, deltaTime, &dropSlot);

        if (dropRequested && dropSlot >= 0) {
            float centerX = me.transform.position.x + me.transform.size.x * 0.5f;
            float centerY = me.transform.position.y + me.transform.size.y * 0.5f;
            int tileX = (int)floorf(centerX / (float)Tilemap::SCREEN_TILE_SIZE);
            int tileY = (int)floorf(centerY / (float)Tilemap::SCREEN_TILE_SIZE);

            bool isBlocked = prisonMap.IsSolidAt(tileX, tileY, me.currentLayer) ||
                             (worldObjects.GetObjectAt(tileX, tileY, me.currentLayer) != nullptr);

            network.TryDropItem(entities, entityCount, localPlayerIdx, dropSlot, isBlocked);
        }
    }

    // 6. Взаємодія мишею в ігровому полі (зліва від панелі HUD)
    if (localPlayerIdx >= 0 && localPlayerIdx < entityCount && inventoryUI.GetActiveTab() == HUD_TAB_NONE) {
        Entity& me = entities[localPlayerIdx];
        Vector2 rawMouse = GetMousePosition();
        float scaleX = (GetScreenWidth() > 0) ? ((float)viewWidth / (float)GetScreenWidth()) : 1.0f;
        float scaleY = (GetScreenHeight() > 0) ? ((float)viewHeight / (float)GetScreenHeight()) : 1.0f;
        Vector2 virtualMouse = { rawMouse.x * scaleX, rawMouse.y * scaleY };
        float worldAreaMaxX = (float)viewWidth * (296.0f / 320.0f);

        if (virtualMouse.x < worldAreaMaxX) {
            Vector2 worldMouse = gameCamera.ScreenToWorld(virtualMouse);
            int targetTileX = (int)floorf(worldMouse.x / (float)Tilemap::SCREEN_TILE_SIZE);
            int targetTileY = (int)floorf(worldMouse.y / (float)Tilemap::SCREEN_TILE_SIZE);

            // ЛКМ вибраним інструментом: довбання стін, різання решіток, відкручування вентиляції
            if (IsMouseButtonPressed(MOUSE_LEFT_BUTTON) && me.hasInventory && me.inventory.selectedSlot >= 0) {
                network.TryUseToolAtTile(
                    entities, entityCount, localPlayerIdx,
                    targetTileX, targetTileY, me.currentLayer, me.inventory.selectedSlot,
                    prisonMap, worldObjects, itemDatabase
                );
            }

            // ПКМ по предмету на землі: підбір у вільний слот інвентаря
            if (IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
                int droppedIdx = network.FindDroppedItemAtTile(targetTileX, targetTileY, me.currentLayer);
                if (droppedIdx != -1) {
                    network.TryPickupItem(entities, entityCount, localPlayerIdx, droppedIdx);
                }
            }
        }
    }

    // 7. Оновлення камери за локальним гравцем
    if (localPlayerIdx >= 0 && localPlayerIdx < entityCount) {
        const Entity& me = entities[localPlayerIdx];
        Vector2 playerCenter = {
            me.transform.position.x + me.transform.size.x * 0.5f,
            me.transform.position.y + me.transform.size.y * 0.5f
        };
        float sidebarHalfWidth = ((float)viewHeight / 240.0f) * 11.0f;
        float mapPixelW = (float)(prisonMap.GetWidth() * Tilemap::SCREEN_TILE_SIZE);
        float mapPixelH = (float)(prisonMap.GetHeight() * Tilemap::SCREEN_TILE_SIZE);

        gameCamera.Update(playerCenter, sidebarHalfWidth, mapPixelW, mapPixelH, deltaTime);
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