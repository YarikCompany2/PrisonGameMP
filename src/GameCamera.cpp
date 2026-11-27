#include "GameCamera.hpp"
#include <cmath>

GameCamera::GameCamera() {
    camera = (Camera2D){ 0 };
    camera.zoom = 1.5f;
    smoothPos = (Vector2){ 0.0f, 0.0f };
    viewW = 960;
    viewH = 720;
    isFollowing = false;
    shakeTimer = 0.0f;
    shakeDuration = 0.0f;
    shakeIntensity = 0.0f;
}

void GameCamera::Init(int viewWidth, int viewHeight, float zoom) {
    viewW = viewWidth;
    viewH = viewHeight;
    camera.zoom = zoom;
    camera.rotation = 0.0f;
    camera.offset = (Vector2){ roundf(viewW * 0.5f), roundf(viewH * 0.5f) };
}

Vector2 GameCamera::ClampToMap(Vector2 pos, float sidebarHalfWidth, float mapPixelW, float mapPixelH) const {
    float halfViewW = (viewW * 0.5f) / camera.zoom;
    float halfViewH = (viewH * 0.5f) / camera.zoom;

    if (mapPixelW > halfViewW * 2.0f) {
        if (pos.x < halfViewW) pos.x = halfViewW;
        if (pos.x > mapPixelW - halfViewW + sidebarHalfWidth * 2.0f)
            pos.x = mapPixelW - halfViewW + sidebarHalfWidth * 2.0f;
    }
    if (mapPixelH > halfViewH * 2.0f) {
        if (pos.y < halfViewH) pos.y = halfViewH;
        if (pos.y > mapPixelH - halfViewH) pos.y = mapPixelH - halfViewH;
    }
    return pos;
}

void GameCamera::SetTargetImmediate(Vector2 worldCenter, float sidebarHalfWidth, float mapPixelW, float mapPixelH) {
    float worldSidebarOffset = sidebarHalfWidth / camera.zoom;
    Vector2 desired = { worldCenter.x + worldSidebarOffset, worldCenter.y };
    smoothPos = ClampToMap(desired, worldSidebarOffset, mapPixelW, mapPixelH);
    isFollowing = false;

    camera.offset = (Vector2){ roundf(viewW * 0.5f), roundf(viewH * 0.5f) };
    camera.target = (Vector2){
        roundf(smoothPos.x * camera.zoom) / camera.zoom,
        roundf(smoothPos.y * camera.zoom) / camera.zoom
    };
}

void GameCamera::Update(Vector2 targetCenter, float sidebarHalfWidth, float mapPixelW, float mapPixelH, float deltaTime) {
    if (deltaTime > 0.05f) deltaTime = 0.05f;

    float worldSidebarOffset = sidebarHalfWidth / camera.zoom;
    Vector2 exactCenter = { targetCenter.x + worldSidebarOffset, targetCenter.y };
    exactCenter = ClampToMap(exactCenter, worldSidebarOffset, mapPixelW, mapPixelH);

    // Плавне слідування БЕЗ дедзони — камера стартує одразу без ривка і м'яко доїжджає при зупинці
    float diffX = exactCenter.x - smoothPos.x;
    float diffY = exactCenter.y - smoothPos.y;
    float distSq = diffX * diffX + diffY * diffY;

    if (distSq > 400.0f * 400.0f || distSq < 0.0025f) {
        smoothPos = exactCenter;
    } else {
        const float smoothness = 9.0f;
        float t = 1.0f - expf(-smoothness * deltaTime);
        smoothPos.x += diffX * t;
        smoothPos.y += diffY * t;
    }

    Vector2 shakeOffset = { 0.0f, 0.0f };
    if (shakeTimer > 0.0f) {
        shakeTimer -= deltaTime;
        float progress = (shakeDuration > 0.0f) ? (shakeTimer / shakeDuration) : 0.0f;
        float currentMag = shakeIntensity * progress;
        shakeOffset.x = (float)GetRandomValue(-100, 100) / 100.0f * currentMag;
        shakeOffset.y = (float)GetRandomValue(-100, 100) / 100.0f * currentMag;
    }

    float rawX = smoothPos.x + shakeOffset.x;
    float rawY = smoothPos.y + shakeOffset.y;

    // Вирівнювання до цілого пікселя екрана (1 / 1.5 = 0.6667 світових px)
    camera.target = (Vector2){
        roundf(rawX * camera.zoom) / camera.zoom,
        roundf(rawY * camera.zoom) / camera.zoom
    };
}

void GameCamera::TriggerShake(float intensity, float duration) {
    shakeIntensity = intensity;
    shakeDuration = duration;
    shakeTimer = duration;
}

Vector2 GameCamera::ScreenToWorld(Vector2 screenPos) const {
    return GetScreenToWorld2D(screenPos, camera);
}