#include "CharacterRenderer.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>

CharacterRenderer::CharacterRenderer()
    : isLoaded(false), sectionCount(0) {
    charTexture = { 0 };
    memset(sections, 0, sizeof(sections));
}

CharacterRenderer::~CharacterRenderer() {
    Unload();
}

void CharacterRenderer::Unload() {
    if (isLoaded) {
        UnloadTexture(charTexture);
        isLoaded = false;
    }
    sectionCount = 0;
}

void CharacterRenderer::ParseFrames(const char* str, Rectangle outFrames[], int& outCount) {
    outCount = 0;
    const char* ptr = str;
    while (*ptr != '\0' && outCount < MAX_FRAMES_PER_DIR) {
        while (*ptr == ' ' || *ptr == '|' || *ptr == '\t') ptr++;
        if (*ptr == '\0') break;

        float x = 0, y = 0, w = 0, h = 0;
        if (sscanf(ptr, "%f,%f,%f,%f", &x, &y, &w, &h) == 4) {
            outFrames[outCount++] = (Rectangle){ x, y, w, h };
        }
        while (*ptr != '\0' && *ptr != '|') ptr++;
    }
}

bool CharacterRenderer::Load(const char* texturePath, const char* cfgPath) {
    Unload();

    charTexture = LoadTexture(texturePath);
    if (charTexture.id == 0) {
        TraceLog(LOG_WARNING, "CharacterRenderer: не вдалося завантажити %s", texturePath);
        return false;
    }
    SetTextureFilter(charTexture, TEXTURE_FILTER_POINT);
    isLoaded = true;

    FILE* file = fopen(cfgPath, "r");
    if (!file) {
        TraceLog(LOG_WARNING, "CharacterRenderer: не вдалося відкрити %s", cfgPath);
        return false;
    }

    char line[512];
    CharacterAnimSet* current = nullptr;

    while (fgets(line, sizeof(line), file)) {
        // Прибираємо \r та \n
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len == 0 || line[0] == '#') continue;

        if (line[0] == '[' && line[len - 1] == ']') {
            if (sectionCount < MAX_SECTIONS) {
                current = &sections[sectionCount++];
                memset(current, 0, sizeof(CharacterAnimSet));
                current->animSpeed = 0.22f;
                size_t nameLen = len - 2;
                if (nameLen >= sizeof(current->name)) nameLen = sizeof(current->name) - 1;
                memcpy(current->name, line + 1, nameLen);
                current->name[nameLen] = '\0';
            } else {
                current = nullptr;
            }
            continue;
        }

        if (!current) continue;

        char* eq = strchr(line, '=');
        if (!eq) continue;
        *eq = '\0';
        const char* key = line;
        const char* val = eq + 1;

        if (strcmp(key, "AnimSpeed") == 0) {
            current->animSpeed = (float)atof(val);
        } else if (strncmp(key, "walk_", 5) == 0) {
            int dir = atoi(key + 5);
            if (dir >= 0 && dir < DIR_COUNT) {
                ParseFrames(val, current->walkFrames[dir], current->walkFrameCount[dir]);
            }
        }
    }

    fclose(file);
    return true;
}

const CharacterRenderer::CharacterAnimSet* CharacterRenderer::FindSection(const char* name) const {
    if (!name || name[0] == '\0') return nullptr;
    for (int i = 0; i < sectionCount; ++i) {
        if (strcmp(sections[i].name, name) == 0) {
            return &sections[i];
        }
    }
    return nullptr;
}

void CharacterRenderer::UpdateEntityAnimation(Entity& entity, Vector2 moveDelta, float deltaTime) const {
    if (!entity.hasAppearance) return;

    CharacterAppearance& app = entity.appearance;
    const float distSq = moveDelta.x * moveDelta.x + moveDelta.y * moveDelta.y;

    if (distSq > 0.0001f) {
        app.isMoving = true;
        if (fabsf(moveDelta.x) >= fabsf(moveDelta.y) - 0.001f) {
            app.direction = (moveDelta.x > 0.0f) ? CHAR_DIR_RIGHT : CHAR_DIR_LEFT;
        } else {
            app.direction = (moveDelta.y > 0.0f) ? CHAR_DIR_DOWN : CHAR_DIR_UP;
        }
    } else {
        app.isMoving = false;
    }

    const CharacterAnimSet* body = FindSection(app.bodyId);
    float baseSpeed = body ? body->animSpeed : 0.22f;
    float speed = app.isMoving ? baseSpeed : (baseSpeed * 1.35f);

    int frameCount = (body && body->walkFrameCount[app.direction] > 0)
        ? body->walkFrameCount[app.direction] : 2;

    app.animTimer += deltaTime;
    if (app.animTimer >= speed) {
        app.animTimer -= speed;
        app.animFrame = (app.animFrame + 1) % frameCount;
    }
}

void CharacterRenderer::DrawEntity(const Entity& entity, float cameraZoom) const {
    if (!isLoaded || !entity.hasAppearance) {
        DrawRectangleV(entity.transform.position, entity.transform.size, entity.color);
        return;
    }

    const CharacterAppearance& app = entity.appearance;
    int dir = (app.direction >= 0 && app.direction < DIR_COUNT) ? app.direction : 0;

    const CharacterAnimSet* body = FindSection(app.bodyId);
    if (!body || body->walkFrameCount[dir] == 0) {
        DrawRectangleV(entity.transform.position, entity.transform.size, entity.color);
        return;
    }

    int frameIdx = app.animFrame % body->walkFrameCount[dir];
    Rectangle bodySrc = body->walkFrames[dir][frameIdx];

    float scale = 2.0f;
    float drawW = bodySrc.width * scale;
    float drawH = bodySrc.height * scale;

    float drawX = entity.transform.position.x + (entity.transform.size.x - drawW) * 0.5f;
    float drawY = entity.transform.position.y + entity.transform.size.y - drawH;

    if (cameraZoom > 0.0f) {
        float centerX = entity.transform.position.x + entity.transform.size.x * 0.5f;
        float centerY = entity.transform.position.y + entity.transform.size.y * 0.5f;
        auto snapToPixel = [&](float world, float center) {
            float pixel = roundf(center * cameraZoom) + roundf((world - center) * cameraZoom);
            return pixel / cameraZoom;
        };
        drawX = snapToPixel(drawX, centerX);
        drawY = snapToPixel(drawY, centerY);
    }

    Rectangle dest = { drawX, drawY, drawW, drawH };

    DrawTexturePro(charTexture, bodySrc, dest, (Vector2){ 0, 0 }, 0.0f, WHITE);

    const CharacterAnimSet* outfit = FindSection(app.outfitId);
    if (outfit && outfit->walkFrameCount[dir] > 0) {
        int outfitFrame = app.animFrame % outfit->walkFrameCount[dir];
        Rectangle outfitSrc = outfit->walkFrames[dir][outfitFrame];
        DrawTexturePro(charTexture, outfitSrc, dest, (Vector2){ 0, 0 }, 0.0f, WHITE);
    }
}