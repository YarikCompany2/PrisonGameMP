#include "GameCamera.hpp"
#include <cmath>

GameCamera::GameCamera() {
    camera = (Camera2D){ 0 };
    camera.zoom = 1.5f;
    smoothPos = (Vector2){ 0.0f, 0.0f };
    previousSmooth = smoothPos;
    snapGrid = 1.5f;
    subpixelSnap = false;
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
    previousSmooth = smoothPos;
    subpixelSnap = false;
    isFollowing = false;

    camera.offset = (Vector2){ roundf(viewW * 0.5f), roundf(viewH * 0.5f) };
    SnapTarget((Vector2){ 0.0f, 0.0f });
}

void GameCamera::Update(Vector2 targetCenter, float sidebarHalfWidth, float mapPixelW, float mapPixelH, float deltaTime) {
    if (deltaTime > 0.05f) deltaTime = 0.05f;

    float worldSidebarOffset = sidebarHalfWidth / camera.zoom;
    Vector2 exactCenter = { targetCenter.x + worldSidebarOffset, targetCenter.y };
    exactCenter = ClampToMap(exactCenter, worldSidebarOffset, mapPixelW, mapPixelH);

    // Коротке плавання: на рівному бігу відставання стале, на зупинці камера доганяє.
    float diffX = exactCenter.x - smoothPos.x;
    float diffY = exactCenter.y - smoothPos.y;
    float distSq = diffX * diffX + diffY * diffY;
    if (distSq > 400.0f * 400.0f) {
        smoothPos = exactCenter;
    } else {
        const float smoothness = 6.0f;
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

    SnapTarget(shakeOffset);
}

void GameCamera::SnapTarget(Vector2 shakeOffset) {
    float deltaX = smoothPos.x - previousSmooth.x;
    float deltaY = smoothPos.y - previousSmooth.y;
    previousSmooth = smoothPos;

    // 210 px/s при зумі 1.5 дає рівно 5.25 віртуальних пікселі за кадр.
    // Округлення до цілого пікселя перетворює це на кроки 6,5,5,5.
    // Чверть пікселя ділить той самий крок націло, тож під час руху
    // камера не смикається. На місці лишається цілий піксель, картинка різка.
    float movedPixels = sqrtf(deltaX * deltaX + deltaY * deltaY) * camera.zoom;
    if (movedPixels > 0.08f) subpixelSnap = true;
    else if (movedPixels < 0.03f) subpixelSnap = false;

    snapGrid = camera.zoom * (subpixelSnap ? 4.0f : 1.0f);
    float px = smoothPos.x + shakeOffset.x;
    float py = smoothPos.y + shakeOffset.y;
    camera.target.x = roundf(px * snapGrid) / snapGrid;
    camera.target.y = roundf(py * snapGrid) / snapGrid;
}

void GameCamera::TriggerShake(float intensity, float duration) {
    shakeIntensity = intensity;
    shakeDuration = duration;
    shakeTimer = duration;
}

Vector2 GameCamera::ScreenToWorld(Vector2 screenPos) const {
    return GetScreenToWorld2D(screenPos, camera);
}