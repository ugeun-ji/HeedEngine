#pragma once

#include "Core/Math.h"

#include <cmath>

namespace heed
{

class HApp;

// 메인 월드 리소스: 메인 뷰 카메라. 게임 로직(또는 FlyCamera 모듈)이 움직이고, 렌더러는 Extract에서 복사한다.
struct HCamera
{
    HVec3 Pos = { 0.0f, 0.0f, -10.0f };
    float Yaw = 0.0f;   // 라디안, +Z 기준
    float Pitch = 0.0f; // 라디안, 위가 +
    float FovY = 1.0f;
    float Near = 0.5f;
    float Far = 2000.0f;

    // 마우스 시점 회전 규칙. bMouseLook이면 렌더러가 late latch로 같은 규칙을 한 번 더 적용한다.
    bool bMouseLook = false;
    float LookSensitivity = 0.003f; // 라디안 / 픽셀

    HVec3 Forward() const
    {
        return { std::cos(Pitch) * std::sin(Yaw), std::sin(Pitch), std::cos(Pitch) * std::cos(Yaw) };
    }
};

// 시점 회전 (메인의 카메라 조작과 렌더 스레드의 late latch가 같은 식을 쓴다)
void ApplyLook(HCamera& Cam, float MouseDX, float MouseDY);

HMat4 ViewProjection(const HCamera& Cam, float Aspect);

// 메인 월드 리소스 (선택): FlyCamera 속도
struct HFlyCameraSettings
{
    float Speed = 30.0f;     // 유닛 / 초
    float FastSpeed = 120.0f; // Shift
};

// 자유 비행 카메라: 우클릭 드래그 = 시점, WASD = 이동, Q/E = 하강/상승, Shift = 빠르게.
// [Update.Update] Engine.FlyCamera
bool FlyCameraModule(HApp& A);

} // namespace heed
