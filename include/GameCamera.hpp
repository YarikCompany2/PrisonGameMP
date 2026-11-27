#pragma once
#include "raylib.h"

class GameCamera {
public:
    GameCamera();

    void Init(int viewWidth, int viewHeight, float zoom);
    void SetTargetImmediate(Vector2 worldCenter, float sidebarHalfWidth, float mapPixelW, float mapPixelH);
    void Update(Vector2 targetCenter, float sidebarHalfWidth, float mapPixelW, float mapPixelH, float deltaTime);
    void TriggerShake(float intensity, float duration);

    Camera2D GetRaw() const { return camera; }
    Vector2 ScreenToWorld(Vector2 screenPos) const;

private:
    Vector2 ClampToMap(Vector2 pos, float sidebarHalfWidth, float mapPixelW, float mapPixelH) const;

    Camera2D camera;
    Vector2 smoothPos;
    int viewW;
    int viewH;
    bool isFollowing;

    float shakeTimer;
    float shakeDuration;
    float shakeIntensity;
};