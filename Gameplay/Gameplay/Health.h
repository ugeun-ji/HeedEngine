#pragma once

#include "Core/Entity.h"

namespace heed
{

class HApp;

struct HHealth
{
    float Hp = 100.0f;
    float MaxHp = 100.0f;
};

// 피해는 누구든 이 이벤트로 신청한다. 체력을 직접 깎지 않는다.
struct HDamageEvent
{
    HEntity Target;
    HEntity Source;
    float Amount = 0.0f;
};

// 체력이 0 이하로 떨어진 그 스텝에 한 번 발행된다.
struct HDeathEvent
{
    HEntity Who;
    HEntity Killer;
};

// 리소스 (선택): 기본값은 사망 시 엔티티 삭제.
struct HHealthSettings
{
    bool bDestroyOnDeath = true;
};

// [Gameplay.Resolve] Health.ApplyDamage : HDamageEvent -> Hp 감소 -> HDeathEvent
// [Gameplay.Cleanup] Health.DestroyDead : HDeathEvent -> 삭제 예약 (HHealthSettings.bDestroyOnDeath)
bool HealthModule(HApp& A);

} // namespace heed
