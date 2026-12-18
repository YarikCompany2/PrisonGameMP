#include "Game.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define Rectangle Rectangle_Win32
#define CloseWindow CloseWindow_Win32
#define ShowCursor ShowCursor_Win32
#include <windows.h>
#undef Rectangle
#undef CloseWindow
#undef ShowCursor
#undef DrawText
#elif defined(__APPLE__)
#include <objc/message.h>
#include <objc/runtime.h>
#elif defined(GAME_HAS_X11)
#define Font X11Font
#include <X11/Xlib.h>
#undef Font
#endif

namespace {

const int kWorldScale = 4;

struct FocusHint {
    bool hasName;
    char name[64];
    bool hasPoint;
    float x;
    float y;
};

#if !defined(_WIN32) && !defined(__APPLE__)
bool ExtractQuoted(const char* text, char* out, int outSize) {
    if (!text || outSize <= 1) return false;
    const char* open = strchr(text, '"');
    if (!open) return false;
    open++;
    const char* close = strchr(open, '"');
    if (!close) return false;
    int length = (int)(close - open);
    if (length <= 0 || length >= outSize) return false;
    memcpy(out, open, (size_t)length);
    out[length] = '\0';
    return true;
}

bool ReadPipe(const char* command, char* out, int outSize) {
    FILE* pipe = popen(command, "r");
    if (!pipe) return false;
    int used = 0;
    out[0] = '\0';
    while (used < outSize - 1) {
        size_t got = fread(out + used, 1, (size_t)(outSize - 1 - used), pipe);
        if (got == 0) break;
        used += (int)got;
    }
    out[used] = '\0';
    int status = pclose(pipe);
    return status == 0 && used > 0;
}

bool NameBesideFocused(const char* json, char* out, int outSize) {
    const char* cursor = json;
    while (cursor && (cursor = strstr(cursor, "\"focused\"")) != nullptr) {
        const char* colon = strchr(cursor, ':');
        if (!colon) return false;
        const char* value = colon + 1;
        while (*value == ' ' || *value == '\t' || *value == '\n') value++;
        if (strncmp(value, "true", 4) != 0) {
            cursor += 9;
            continue;
        }

        const char* backFrom = cursor - json > 1500 ? cursor - 1500 : json;
        const char* nameKey = nullptr;
        for (const char* scan = backFrom; scan < cursor; ) {
            const char* found = strstr(scan, "\"name\"");
            if (!found || found >= cursor) break;
            nameKey = found;
            scan = found + 6;
        }
        if (!nameKey) {
            const char* found = strstr(cursor, "\"name\"");
            if (found && found - cursor < 500) nameKey = found;
        }
        if (nameKey) {
            const char* nameColon = strchr(nameKey, ':');
            if (nameColon && ExtractQuoted(nameColon + 1, out, outSize)) return true;
        }
        cursor += 9;
    }
    return false;
}
#endif

void ProbeFocusedScreen(FocusHint* hint) {
    hint->hasName = false;
    hint->hasPoint = false;
    hint->name[0] = '\0';
    hint->x = 0.0f;
    hint->y = 0.0f;

#if defined(_WIN32)
    HWND foreground = GetForegroundWindow();
    RECT rect;
    if (foreground && GetWindowRect(foreground, &rect)) {
        int width = rect.right - rect.left;
        int height = rect.bottom - rect.top;
        if (width > 16 && height > 16) {
            hint->x = (rect.left + rect.right) * 0.5f;
            hint->y = (rect.top + rect.bottom) * 0.5f;
            hint->hasPoint = true;
            return;
        }
    }
    POINT cursor;
    if (GetCursorPos(&cursor)) {
        hint->x = (float)cursor.x;
        hint->y = (float)cursor.y;
        hint->hasPoint = true;
    }
#elif defined(__APPLE__)
    Class screenClass = objc_getClass("NSScreen");
    if (!screenClass) return;
    using Msg = id (*)(id, SEL);
    id screen = ((Msg)objc_msgSend)((id)screenClass, sel_registerName("mainScreen"));
    if (!screen) return;
    id name = ((Msg)objc_msgSend)(screen, sel_registerName("localizedName"));
    if (!name) return;
    const char* utf8 = ((const char* (*)(id, SEL))objc_msgSend)(name, sel_registerName("UTF8String"));
    if (!utf8 || !utf8[0]) return;
    strncpy(hint->name, utf8, sizeof(hint->name) - 1);
    hint->name[sizeof(hint->name) - 1] = '\0';
    hint->hasName = true;
#else
    char buffer[16384];
    if (ReadPipe("timeout 1 busctl --user call org.kde.KWin /KWin org.kde.KWin activeOutputName 2>/dev/null", buffer, (int)sizeof(buffer))
        && ExtractQuoted(buffer, hint->name, (int)sizeof(hint->name))) {
        hint->hasName = true;
        return;
    }
    if (getenv("SWAYSOCK")
        && ReadPipe("timeout 1 swaymsg -t get_outputs 2>/dev/null", buffer, (int)sizeof(buffer))
        && NameBesideFocused(buffer, hint->name, (int)sizeof(hint->name))) {
        hint->hasName = true;
        return;
    }
    if (getenv("HYPRLAND_INSTANCE_SIGNATURE")
        && ReadPipe("timeout 1 hyprctl monitors -j 2>/dev/null", buffer, (int)sizeof(buffer))
        && NameBesideFocused(buffer, hint->name, (int)sizeof(hint->name))) {
        hint->hasName = true;
        return;
    }
#if defined(GAME_HAS_X11)
    const char* displayName = getenv("DISPLAY");
    Display* display = XOpenDisplay(displayName);
    if (!display) return;
    Window root = DefaultRootWindow(display);
    bool found = false;
    Atom activeAtom = XInternAtom(display, "_NET_ACTIVE_WINDOW", True);
    if (activeAtom != None) {
        Atom actualType = None;
        int format = 0;
        unsigned long count = 0;
        unsigned long bytesAfter = 0;
        unsigned char* data = nullptr;
        if (XGetWindowProperty(display, root, activeAtom, 0, 1, False, AnyPropertyType,
                               &actualType, &format, &count, &bytesAfter, &data) == Success
            && data && count >= 1) {
            Window active = *reinterpret_cast<Window*>(data);
            XFree(data);
            XWindowAttributes attributes;
            int rootX = 0;
            int rootY = 0;
            Window child = None;
            if (active
                && XGetWindowAttributes(display, active, &attributes)
                && attributes.width > 16 && attributes.height > 16
                && XTranslateCoordinates(display, active, root, attributes.width / 2, attributes.height / 2, &rootX, &rootY, &child)) {
                hint->x = (float)rootX;
                hint->y = (float)rootY;
                hint->hasPoint = true;
                found = true;
            }
        }
    }
    if (!found) {
        Window child = None;
        int rootX = 0;
        int rootY = 0;
        int winX = 0;
        int winY = 0;
        unsigned int mask = 0;
        if (XQueryPointer(display, root, &root, &child, &rootX, &rootY, &winX, &winY, &mask)) {
            hint->x = (float)rootX;
            hint->y = (float)rootY;
            hint->hasPoint = true;
        }
    }
    XCloseDisplay(display);
#endif
#endif
}

void PlaceWindowOnFocusedScreen(const FocusHint& hint, int windowWidth, int windowHeight) {
    int monitorCount = GetMonitorCount();
    int index = -1;

    if (hint.hasName) {
        for (int i = 0; i < monitorCount; ++i) {
            const char* monitorName = GetMonitorName(i);
            if (monitorName && strcmp(monitorName, hint.name) == 0) {
                index = i;
                break;
            }
        }
    }

    if (index < 0 && hint.hasPoint) {
        for (int i = 0; i < monitorCount; ++i) {
            Vector2 origin = GetMonitorPosition(i);
            float width = (float)GetMonitorWidth(i);
            float height = (float)GetMonitorHeight(i);
            if (hint.x >= origin.x && hint.y >= origin.y
                && hint.x < origin.x + width && hint.y < origin.y + height) {
                index = i;
                break;
            }
        }
    }

    if (index < 0) return;

    Vector2 origin = GetMonitorPosition(index);
    int x = (int)origin.x + (GetMonitorWidth(index) - windowWidth) / 2;
    int y = (int)origin.y + (GetMonitorHeight(index) - windowHeight) / 2;
    if (x < (int)origin.x) x = (int)origin.x;
    if (y < (int)origin.y) y = (int)origin.y;
    SetWindowPosition(x, y);
    TraceLog(LOG_INFO, "WINDOW: Opened on focused monitor [%i] %s", index, GetMonitorName(index));
}

}

Game::Game(int windowWidth, int windowHeight, const char* windowTitle) {
    FocusHint focusHint;
    ProbeFocusedScreen(&focusHint);

    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_HIDDEN);
    InitWindow(windowWidth, windowHeight, windowTitle);
    PlaceWindowOnFocusedScreen(focusHint, windowWidth, windowHeight);
    ClearWindowState(FLAG_WINDOW_HIDDEN);
    SetTargetFPS(60);

    prisonMap.LoadFromCmap("assets/maps/central_park/central_park.cmap", &worldObjects);
    shadowMap.Rebuild(prisonMap, worldObjects, Tilemap::LAYER_GROUND);
    itemDatabase.Load("assets/items/items.png", "assets/items/items.cfg");
    inventoryUI.Load("assets/ui/ui.png", "assets/ui/ui.cfg");
    characterRenderer.Load("assets/characters/characters.png", "assets/characters/characters.cfg");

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

    currentState = STATE_MENU;
    strcpy(ipInputBuffer, "127.0.0.1");
    ipInputLength = (int)strlen(ipInputBuffer);
    showDebugObjects = false;

    viewWidth = windowWidth;
    viewHeight = windowHeight;
    virtualScreen = LoadRenderTexture(viewWidth, viewHeight);
    SetTextureFilter(virtualScreen.texture, TEXTURE_FILTER_POINT);

    worldScreen = LoadRenderTexture(viewWidth * kWorldScale, viewHeight * kWorldScale);
    SetTextureFilter(worldScreen.texture, TEXTURE_FILTER_POINT);
    worldDownscale = LoadShader(nullptr, "assets/shaders/world_downscale.fs");
    worldDownscaleSizeLoc = GetShaderLocation(worldDownscale, "srcSize");
    if (worldDownscale.id == 0) {
        TraceLog(LOG_WARNING, "World downscale shader failed to compile");
    }

    activeLayer = Tilemap::LAYER_GROUND;
    ceilingView = false;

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
    if (worldDownscale.id != 0) UnloadShader(worldDownscale);
    UnloadRenderTexture(worldScreen);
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

int Game::ReadClimbTapDirection() const {
    if (IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP)) return 0;
    if (IsKeyPressed(KEY_S) || IsKeyPressed(KEY_DOWN)) return 1;
    if (IsKeyPressed(KEY_A) || IsKeyPressed(KEY_LEFT)) return 2;
    if (IsKeyPressed(KEY_D) || IsKeyPressed(KEY_RIGHT)) return 3;
    return -1;
}

bool Game::CanStand(const Entity& entity, float x, float y, int layer) const {
    Rectangle box = { x, y, entity.transform.size.x, entity.transform.size.y };
    uint8_t keyMask = entity.hasInventory ? itemDatabase.GetInventoryKeyMask(entity.inventory) : KEY_MASK_NONE;
    bool entityIsAI = (entity.controller == CONTROLLER_AI);
    return !prisonMap.CheckCollisionAABB(box, layer) &&
           !worldObjects.CheckCollisionAABB(box, layer, keyMask, entityIsAI);
}

void Game::PlaceOnTile(Entity& entity, int tileX, int tileY) const {
    float tile = (float)Tilemap::SCREEN_TILE_SIZE;
    entity.transform.position.x = tileX * tile + (tile - entity.transform.size.x) * 0.5f;
    entity.transform.position.y = tileY * tile + (tile - entity.transform.size.y) * 0.5f;
}

bool Game::IsStandingOnClimbable(const Entity& entity) const {
    float tile = (float)Tilemap::SCREEN_TILE_SIZE;
    int tileX = (int)floorf((entity.transform.position.x + entity.transform.size.x * 0.5f) / tile);
    int tileY = (int)floorf((entity.transform.position.y + entity.transform.size.y * 0.5f) / tile);
    const MapObject* under = worldObjects.GetObjectAt(tileX, tileY, Tilemap::LAYER_GROUND);
    return under != nullptr && worldObjects.IsClimbableType(under->typeId);
}

bool Game::TryLeaveCeiling(Entity& entity, int stepX, int stepY) {
    float tile = (float)Tilemap::SCREEN_TILE_SIZE;
    int originX = (int)floorf((entity.transform.position.x + entity.transform.size.x * 0.5f) / tile);
    int originY = (int)floorf((entity.transform.position.y + entity.transform.size.y * 0.5f) / tile);

    const int order[4][2] = {
        { stepX, stepY },
        { -stepX, -stepY },
        { 1, 0 },
        { 0, 1 }
    };

    for (int i = 0; i < 4; ++i) {
        int dx = order[i][0];
        int dy = order[i][1];
        if (dx == 0 && dy == 0) continue;
        int tileX = originX + dx;
        int tileY = originY + dy;
        float x = tileX * tile + (tile - entity.transform.size.x) * 0.5f;
        float y = tileY * tile + (tile - entity.transform.size.y) * 0.5f;
        if (!CanStand(entity, x, y, Tilemap::LAYER_GROUND)) continue;

        PlaceOnTile(entity, tileX, tileY);
        ceilingView = false;
        return true;
    }

    for (int dy = -1; dy <= 1 && ceilingView; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if ((dx != 0) == (dy != 0)) continue;
            int tileX = originX + dx;
            int tileY = originY + dy;
            float x = tileX * tile + (tile - entity.transform.size.x) * 0.5f;
            float y = tileY * tile + (tile - entity.transform.size.y) * 0.5f;
            if (!CanStand(entity, x, y, Tilemap::LAYER_GROUND)) continue;
            PlaceOnTile(entity, tileX, tileY);
            ceilingView = false;
            return true;
        }
    }
    return false;
}

bool Game::TryDropFromVent(Entity& entity, int stepX, int stepY) {
    const float nudge = 4.0f;
    bool pushingIntoWall = !CanStand(
        entity,
        entity.transform.position.x + stepX * nudge,
        entity.transform.position.y + stepY * nudge,
        Tilemap::LAYER_VENTS);
    if (!pushingIntoWall) return false;

    float tile = (float)Tilemap::SCREEN_TILE_SIZE;
    float centerX = entity.transform.position.x + entity.transform.size.x * 0.5f;
    float centerY = entity.transform.position.y + entity.transform.size.y * 0.5f;
    int playerX = (int)floorf(centerX / tile);
    int playerY = (int)floorf(centerY / tile);

    const int maxRadius = 3;
    int climbX = 0;
    int climbY = 0;
    int bestManhattan = 0;
    bool found = false;

    for (int i = 0; i < worldObjects.GetCount(); ++i) {
        const MapObject& obj = worldObjects.GetByIndex(i);
        if (obj.layer != Tilemap::LAYER_GROUND || !worldObjects.IsClimbableType(obj.typeId)) continue;

        int deltaX = obj.tileX - playerX;
        int deltaY = obj.tileY - playerY;
        int chebyshev = (deltaX < 0 ? -deltaX : deltaX) > (deltaY < 0 ? -deltaY : deltaY)
            ? (deltaX < 0 ? -deltaX : deltaX)
            : (deltaY < 0 ? -deltaY : deltaY);
        if (chebyshev > maxRadius) continue;

        int manhattan = (deltaX < 0 ? -deltaX : deltaX) + (deltaY < 0 ? -deltaY : deltaY);
        int afterX = deltaX - stepX;
        int afterY = deltaY - stepY;
        int manhattanAfter = (afterX < 0 ? -afterX : afterX) + (afterY < 0 ? -afterY : afterY);
        bool onTop = (deltaX == 0 && deltaY == 0);
        if (!onTop && manhattanAfter >= manhattan) continue;

        if (!found || manhattan < bestManhattan) {
            found = true;
            bestManhattan = manhattan;
            climbX = obj.tileX;
            climbY = obj.tileY;
        }
    }
    if (!found) return false;

    bool hasLanding = false;
    int landX = climbX;
    int landY = climbY;
    float bestDist = 0.0f;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            if ((dx != 0) == (dy != 0)) continue;

            int tileX = climbX + dx;
            int tileY = climbY + dy;
            float x = tileX * tile + (tile - entity.transform.size.x) * 0.5f;
            float y = tileY * tile + (tile - entity.transform.size.y) * 0.5f;
            if (!CanStand(entity, x, y, Tilemap::LAYER_GROUND)) continue;

            float deltaX = (tileX + 0.5f) * tile - centerX;
            float deltaY = (tileY + 0.5f) * tile - centerY;
            float dist = deltaX * deltaX + deltaY * deltaY;
            if (!hasLanding || dist < bestDist) {
                hasLanding = true;
                bestDist = dist;
                landX = tileX;
                landY = tileY;
            }
        }
    }
    if (!hasLanding) return false;

    PlaceOnTile(entity, landX, landY);
    entity.currentLayer = Tilemap::LAYER_GROUND;
    return true;
}

void Game::TryClimb(Entity& entity, int direction) {
    int stepX = 0;
    int stepY = 0;
    if (direction == 0) stepY = -1;
    else if (direction == 1) stepY = 1;
    else if (direction == 2) stepX = -1;
    else if (direction == 3) stepX = 1;
    else return;

    // Лише якщо бокс уже впирається в тайл. З відстані натискання нічого не робить.
    const float nudge = 4.0f;
    Rectangle reach = {
        entity.transform.position.x + stepX * nudge,
        entity.transform.position.y + stepY * nudge,
        entity.transform.size.x,
        entity.transform.size.y
    };

    if (entity.currentLayer == Tilemap::LAYER_GROUND) {
        int tileX = 0;
        int tileY = 0;
        if (!worldObjects.FindClimbableOverlapping(reach, &tileX, &tileY)) return;

        float tile = (float)Tilemap::SCREEN_TILE_SIZE;
        int centerX = (int)floorf((entity.transform.position.x + entity.transform.size.x * 0.5f) / tile);
        int centerY = (int)floorf((entity.transform.position.y + entity.transform.size.y * 0.5f) / tile);
        if (centerX == tileX && centerY == tileY) {
            if (ceilingView) TryLeaveCeiling(entity, stepX, stepY);
            return;
        }

        PlaceOnTile(entity, tileX, tileY);
        ceilingView = true;
        return;
    }

    if (entity.currentLayer != Tilemap::LAYER_VENTS) return;
    TryDropFromVent(entity, stepX, stepY);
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

void Game::TryCarryOrPlaceDesk(Entity& entity, int tileX, int tileY) {
    float tile = (float)Tilemap::SCREEN_TILE_SIZE;
    float centerX = entity.transform.position.x + entity.transform.size.x * 0.5f;
    float centerY = entity.transform.position.y + entity.transform.size.y * 0.5f;
    int playerTileX = (int)floorf(centerX / tile);
    int playerTileY = (int)floorf(centerY / tile);

    MapObject* carried = worldObjects.FindCarriedObject();

    auto chebyshev = [](int ax, int ay, int bx, int by) {
        int dx = ax - bx;
        int dy = ay - by;
        if (dx < 0) dx = -dx;
        if (dy < 0) dy = -dy;
        return (dx > dy) ? dx : dy;
    };

    if (carried != nullptr) {
        if (chebyshev(playerTileX, playerTileY, tileX, tileY) > 2) return;
        if (tileX == playerTileX && tileY == playerTileY) return;
        if (prisonMap.IsSolidAt(tileX, tileY, Tilemap::LAYER_GROUND)) return;
        if (worldObjects.GetObjectAt(tileX, tileY, Tilemap::LAYER_GROUND) != nullptr) return;

        carried->tileX = tileX;
        carried->tileY = tileY;
        carried->layer = Tilemap::LAYER_GROUND;
        carried->isCarried = false;
        carried->isSolid = worldObjects.IsDefaultSolidType(carried->typeId);
        return;
    }

    if (chebyshev(playerTileX, playerTileY, tileX, tileY) > 1) return;
    MapObject* desk = worldObjects.GetObjectAt(tileX, tileY, Tilemap::LAYER_GROUND);
    if (desk == nullptr || desk->typeId != 9 || desk->isCarried) return;

    desk->isCarried = true;
    desk->isSolid = false;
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

            int tapDirection = ReadClimbTapDirection();
            if (tapDirection >= 0) {
                TryClimb(me, tapDirection);
            }
        }

        if (IsKeyPressed(KEY_F1)) {
            me.isNoclip = !me.isNoclip;
            showDebugObjects = me.isNoclip;
        }

        if (IsKeyPressed(KEY_F2)) {
            ceilingView = false;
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

        if (ceilingView && me.currentLayer == Tilemap::LAYER_GROUND) activeLayer = Tilemap::LAYER_VENTS;
        else activeLayer = me.currentLayer;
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
        if (i == localPlayerIdx) {
            buttons = localInputButtons;
        } else if (ent.controller == CONTROLLER_NETWORK_PLAYER && network.GetMode() == NET_MODE_HOST) {
            buttons = network.GetPlayerInput(i);
        }

        if (network.GetMode() != NET_MODE_CLIENT || i == localPlayerIdx) {
            bool standingOnDesk = ceilingView && i == localPlayerIdx && IsStandingOnClimbable(ent);
            if (!standingOnDesk) SimulateEntityMovement(ent, buttons, deltaTime);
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
                int useLayer = me.currentLayer;
                if (ceilingView && me.currentLayer == Tilemap::LAYER_GROUND) useLayer = Tilemap::LAYER_VENTS;
                network.TryUseToolAtTile(
                    entities, entityCount, localPlayerIdx,
                    targetTileX, targetTileY, useLayer, me.inventory.selectedSlot,
                    prisonMap, worldObjects, itemDatabase
                );
            }

            // ПКМ: підняти або поставити стіл 9. Інакше підбір предмета з підлоги.
            if (IsMouseButtonPressed(MOUSE_RIGHT_BUTTON)) {
                MapObject* carried = worldObjects.FindCarriedObject();
                MapObject* desk = worldObjects.GetObjectAt(targetTileX, targetTileY, Tilemap::LAYER_GROUND);
                bool deskClick = (desk != nullptr && desk->typeId == 9);
                if (carried != nullptr || deskClick) {
                    TryCarryOrPlaceDesk(me, targetTileX, targetTileY);
                } else {
                    int droppedIdx = network.FindDroppedItemAtTile(targetTileX, targetTileY, me.currentLayer);
                    if (droppedIdx != -1) {
                        network.TryPickupItem(entities, entityCount, localPlayerIdx, droppedIdx);
                    }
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

void Game::DrawWorld() {
    BeginTextureMode(worldScreen);
    ClearBackground(BLACK);

    Camera2D cam = gameCamera.GetRaw();
    cam.zoom *= (float)kWorldScale;
    cam.offset = (Vector2){
        (float)worldScreen.texture.width * 0.5f,
        (float)worldScreen.texture.height * 0.5f
    };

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

    int carrierIndex = network.GetLocalPlayerIndex();
    if (carrierIndex < 0 && network.GetMode() == NET_MODE_NONE) carrierIndex = 0;

    BeginMode2D(cam);

        if (activeLayer == Tilemap::LAYER_VENTS) {
            prisonMap.Draw(Tilemap::LAYER_GROUND, 1.0f);
            shadowMap.Draw(1.0f);
            worldObjects.Draw(Tilemap::LAYER_GROUND);
            drawDroppedLayer(Tilemap::LAYER_GROUND);

            for (int i = 0; i < entityCount; ++i) {
                if (entities[i].isActive && entities[i].currentLayer == Tilemap::LAYER_GROUND) {
                    DrawEntity(entities[i]);
                    if (i == carrierIndex) worldObjects.DrawCarriedOverhead(entities[i]);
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
                    if (i == carrierIndex) worldObjects.DrawCarriedOverhead(entities[i]);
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
                    if (i == carrierIndex) worldObjects.DrawCarriedOverhead(entities[i]);
                }
            }
        }

        if (showDebugObjects) {
            prisonMap.DrawSolidDebug(activeLayer);
            worldObjects.DrawDebug(activeLayer);
        }

    EndMode2D();
    EndTextureMode();
}

void Game::DrawPlaying() {
    ClearBackground(BLACK);

    Rectangle source = {
        0.0f,
        0.0f,
        (float)worldScreen.texture.width,
        -(float)worldScreen.texture.height
    };
    Rectangle destination = {
        0.0f,
        0.0f,
        (float)viewWidth,
        (float)viewHeight
    };

    if (worldDownscale.id != 0) {
        float srcSize[2] = {
            (float)worldScreen.texture.width,
            (float)worldScreen.texture.height
        };
        SetShaderValue(worldDownscale, worldDownscaleSizeLoc, srcSize, SHADER_UNIFORM_VEC2);
        BeginShaderMode(worldDownscale);
        DrawTexturePro(worldScreen.texture, source, destination, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
        EndShaderMode();
    } else {
        DrawTexturePro(worldScreen.texture, source, destination, (Vector2){ 0.0f, 0.0f }, 0.0f, WHITE);
    }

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
    const float grid = gameCamera.GetSnapGrid();
    const Vector2 origin = gameCamera.GetRaw().target;
    const float centerX = currentEntity.transform.position.x + currentEntity.transform.size.x * 0.5f;
    const float centerY = currentEntity.transform.position.y + currentEntity.transform.size.y * 0.5f;

    // Та сама сітка, що й у камери. Інакше світ і спрайт стрибають у різні кадри.
    const float leadX = roundf((centerX - origin.x) * grid);
    const float leadY = roundf((centerY - origin.y) * grid);
    const float snappedCenterX = origin.x + leadX / grid;
    const float snappedCenterY = origin.y + leadY / grid;

    Entity visual = currentEntity;
    visual.transform.position.x += snappedCenterX - centerX;
    visual.transform.position.y += snappedCenterY - centerY;
    characterRenderer.DrawEntity(visual, grid);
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

        if (currentState != STATE_MENU && currentState != STATE_ENTER_IP) {
            DrawWorld();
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