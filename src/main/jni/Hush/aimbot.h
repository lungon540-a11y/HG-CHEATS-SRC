#pragma once
#include "ESP.h"
#include "pointers.h"
#include <thread>
#include <chrono>

int Aimtype = 0;
int ChestShotsBeforeHead = 3;

// Hàm kiểm tra con trỏ đọc bộ nhớ an toàn cấp OS
inline bool IsBadReadPtr(void* p) {
    if (!p) return true;
    uintptr_t addr = (uintptr_t)p;
    if (addr < 0x1000000000ULL || addr > 0x7FFFFFFFFFFFULL) return true; // Dải địa chỉ ARM64 hợp lệ
    return false;
}

bool IsVisible(void* closestEnemy) {
    if (IsBadReadPtr(closestEnemy)) return false;

    void* cam = Camera_main();
    if (IsBadReadPtr(cam)) return false;
    
    void* camTransform = Component_GetTransform(cam);
    if (IsBadReadPtr(camTransform)) return false;

    void* headCollider = Player_GetHeadCollider(closestEnemy);
    if (IsBadReadPtr(headCollider)) return false;
    
    void* headTransform = Component_GetTransform(headCollider);
    if (IsBadReadPtr(headTransform)) return false;

    void* Object = nullptr;
    Vector3 CameraPos = Transform_INTERNAL_GetPosition(camTransform);
    Vector3 ColliderPos = Transform_INTERNAL_GetPosition(headTransform);
    
    if (!Physics_Raycast(CameraPos, ColliderPos, 12, &Object)) {
        return true;
    }
    return false;
}

Vector3 GetAdjustedPosition(void* closestEnemy) {
    if (IsBadReadPtr(closestEnemy)) return Vector3(0, 0, 0);
    
    void* headTf = GetHeadPositions(closestEnemy);
    if (IsBadReadPtr(headTf)) return Vector3(0, 0, 0);
    Vector3 headPos = get_position(headTf);

    if (aimPosition == 1) {
        headPos.y += NECK_OFFSET;
    } else if (aimPosition == 2) {
        void* hipTf = GetHipPositions(closestEnemy);
        if (!IsBadReadPtr(hipTf)) {
            Vector3 hipPos = get_position(hipTf);
            headPos = Vector3::Lerp(headPos, hipPos, 0.5f);
        }
    } else if (aimPosition == 3) {
        void* hipTf = GetHipPositions(closestEnemy);
        if (!IsBadReadPtr(hipTf)) {
            headPos = get_position(hipTf);
        }
    }
    return headPos;
}

void* GetClosestEnemy(void* match, void* localPlayer) {
    if (!Startgs || IsBadReadPtr(match) || IsBadReadPtr(localPlayer)) return nullptr;

    uintptr_t listAddr = (uintptr_t)match + ListPlayer;
    if (IsBadReadPtr((void*)listAddr)) return nullptr;

    auto players = *(MyDictionary**)listAddr;
    if (IsBadReadPtr(players) || IsBadReadPtr(players->entries)) return nullptr;

    int safeCount = players->count;
    if (safeCount <= 0 || safeCount > 60) return nullptr; // Khống chế số lượng tối đa an toàn

    void* cam = Camera_main();
    if (IsBadReadPtr(cam)) return nullptr;
    void* camTransform = Component_GetTransform(cam);
    if (IsBadReadPtr(camTransform)) return nullptr;
    
    Vector3 camForward = GetForward(camTransform);
    Vector3 localPlayerPos = CameraMain(localPlayer);

    float shortestDistance = 99999.0f;
    float maxAngle = Fov;
    void* closestEnemy = nullptr;

    auto entries = players->entries;

    for (int u = 0; u < safeCount; u++) {
        // Kiểm tra an toàn bộ nhớ của từng phần tử mảng trước khi truy cập
        uintptr_t entryAddr = (uintptr_t)&entries->vector[u];
        if (IsBadReadPtr((void*)entryAddr)) break;

        DictionaryEntry& entry = entries->vector[u];
        if (entry.hashCode < 0) continue;

        void* player = entry.value;
        if (IsBadReadPtr(player) || player == localPlayer) continue;

        if (!get_isLocalTeam(player)
            && !get_IsDieing(player)
            && get_isVisible(player)
            && get_MaxHP(player) > 0
            && GetHp(player) > 0) {

            void* headTf = GetHeadPositions(player);
            if (IsBadReadPtr(headTf)) continue;
            Vector3 enemyPos = get_position(headTf);

            Vector3 targetDir = Vector3::Normalized(enemyPos - localPlayerPos);
            float angle = Vector3::Angle(targetDir, camForward) * 100.0f;

            if (!get_God(player)) {
                if (AimVisible) {
                    if (IsVisible(player) && angle <= maxAngle && angle < shortestDistance) {
                        shortestDistance = angle;
                        closestEnemy = player;
                    }
                } else {
                    if (angle <= maxAngle && angle < shortestDistance) {
                        shortestDistance = angle;
                        closestEnemy = player;
                    }
                }
            }
        }
    }
    return closestEnemy;
}

// Hàm Aimbott tối ưu hóa luồng gọi
void Aimbott() {
    if (!AimbotEsp || !Aimbot) return;

    void* currentMatch = Curent_Match();
    if (IsBadReadPtr(currentMatch)) return;

    void* local_player = GetLocalPlayer(currentMatch);
    if (IsBadReadPtr(local_player)) return;

    bool firing = get_IsFiring(local_player);
    bool sighting = get_IsSighting(local_player);
    if (!firing && !sighting) return;

    void* enemy = GetClosestEnemy(currentMatch, local_player);
    if (IsBadReadPtr(enemy)) return;

    Vector3 targetPos = GetAdjustedPosition(enemy);
    if (targetPos.x == 0 && targetPos.y == 0 && targetPos.z == 0) return;

    Vector3 localPlayerPos = CameraMain(local_player);
    void* cam = Camera_main();
    if (IsBadReadPtr(cam)) return;
    void* camTransform = Component_GetTransform(cam);
    if (IsBadReadPtr(camTransform)) return;

    Quaternion currentRotation = GetRotation(camTransform);
    Quaternion targetRotation = GetRotationToLocation(targetPos, 0.1f, localPlayerPos);

    Quaternion smoothRotation;
    if (aimSmoothing <= 0) {
        smoothRotation = targetRotation;
    } else {
        float smoothFactor = aimSmoothing / 10.0f;
        smoothFactor = std::clamp(smoothFactor, 0.0f, 1.0f);
        smoothRotation = Quaternion::Slerp(currentRotation, targetRotation, smoothFactor);
    }

    set_aim(local_player, smoothRotation);
}

bool AimbotCollider = false;
float ColliderFov = 15.0f;

void AimCollider() {
    if (!AimbotEsp || !AimbotCollider) return;
}

inline bool (*orig_NeedSendMessage)(void* _this, int Value) = nullptr;
inline bool hook_NeedSendMessage(void* _this, int Value) {
    if (_this != nullptr) {
        if (AimbotEsp && GhostHack) {
            return false; 
        }
    }
    return orig_NeedSendMessage(_this, Value);
}
