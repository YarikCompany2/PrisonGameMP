#pragma once
#include "raylib.h"
#include "Entity.hpp"

class CharacterRenderer {
public:
    static const int MAX_SECTIONS = 32;
    static const int MAX_FRAMES_PER_DIR = 8;
    static const int DIR_COUNT = 4;

    struct CharacterAnimSet {
        char name[32];
        float animSpeed;
        Rectangle walkFrames[DIR_COUNT][MAX_FRAMES_PER_DIR];
        int walkFrameCount[DIR_COUNT];
    };

    CharacterRenderer();
    ~CharacterRenderer();

    bool Load(const char* texturePath, const char* cfgPath);
    void Unload();

    void UpdateEntityAnimation(Entity& entity, Vector2 moveDelta, float deltaTime) const;
    void DrawEntity(const Entity& entity, float cameraZoom) const;

private:
    Texture2D charTexture;
    bool isLoaded;
    CharacterAnimSet sections[MAX_SECTIONS];
    int sectionCount;

    const CharacterAnimSet* FindSection(const char* name) const;
    void ParseFrames(const char* str, Rectangle outFrames[], int& outCount);
};