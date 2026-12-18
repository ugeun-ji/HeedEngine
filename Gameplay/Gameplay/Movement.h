#pragma once

#include "Core/Math.h"
#include "Scene/Transform.h" // HTransform, HPreviousTransform (엔진)

namespace heed
{

class HApp;

struct HVelocity
{
    HVec3 Value;
};

// 리소스 (선택): 있으면 이동 후 위치를 이 범위로 자른다.
struct HWorldBounds
{
    HVec3 Min;
    HVec3 Max;
};

// [Gameplay.Move] Movement.Integrate : HTransform += HVelocity * Dt
bool MovementModule(HApp& A);

} // namespace heed
