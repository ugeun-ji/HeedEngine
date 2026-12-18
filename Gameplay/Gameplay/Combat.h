#pragma once

#include "Core/Entity.h"

#include <cstdint>

namespace heed
{

class HApp;

struct HTeam
{
    uint8_t Id = 0;
};

struct HTarget
{
    HEntity Who; // 포인터가 아니라 핸들. 죽으면 자동으로 무효.
};

// 타겟을 향해 이동. StopDistance 안이면 멈춘다. (HVelocity를 쓴다)
struct HChase
{
    float Speed = 5.0f;
    float StopDistance = 1.5f;
};

// 사거리 안의 타겟에게 Interval마다 HDamageEvent를 낸다.
struct HMeleeAttack
{
    float Range = 1.5f;
    float Damage = 10.0f;
    float Interval = 1.0f;
    float Cooldown = 0.0f;
};

// 리소스 (선택)
struct HTargetingSettings
{
    uint32_t Samples = 8; // 타겟 후보로 뽑을 무작위 적 수. 가장 가까운 후보를 고른다.
};

// 의존 모듈: Movement, Health (자동 추가)
// [Gameplay.Decide] Combat.AcquireTarget : HTeam + HMeleeAttack 보유자, 타겟이 없거나 죽었으면 새로 고름
// [Gameplay.Decide] Combat.Chase         : HChase + HTarget -> HVelocity
// [Gameplay.Act]    Combat.Melee         : HMeleeAttack + HTarget -> HDamageEvent
bool CombatModule(HApp& A);

} // namespace heed
