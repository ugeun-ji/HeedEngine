#include "Gameplay/Combat.h"

#include "App/App.h"
#include "Core/Random.h"
#include "Gameplay/GameplayStages.h"
#include "Gameplay/Health.h"
#include "Gameplay/Movement.h"

#include <cfloat>

namespace heed
{

namespace
{
void AcquireTargetSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    HRandom& Rng = W.Resource<HRandom>();
    const uint32_t Samples = W.Resource<HTargetingSettings>().Samples;
    HStore<HTeam>& Teams = W.GetStore<HTeam>();
    const uint32_t TeamCount = static_cast<uint32_t>(Teams.Size());
    if (TeamCount == 0)
    {
        return;
    }

    W.Each<HMeleeAttack, HTeam, HTransform>([&](HEntity E, HMeleeAttack&, HTeam& MyTeam, HTransform& MyTr)
    {
        HTarget* Current = W.Get<HTarget>(E);
        if (Current && W.IsAlive(Current->Who))
        {
            return;
        }

        HEntity Best;
        float BestDistSq = FLT_MAX;
        for (uint32_t Try = 0; Try < Samples; ++Try)
        {
            const uint32_t Pick = Rng.Next() % TeamCount;
            if (Teams.ValueAt(Pick).Id == MyTeam.Id)
            {
                continue;
            }

            const HEntity Candidate = Teams.EntityAt(Pick);
            const HTransform* Tr = W.Get<HTransform>(Candidate);
            if (!Tr)
            {
                continue;
            }

            const float DistSq = LengthSq(Tr->Pos - MyTr.Pos);
            if (DistSq < BestDistSq)
            {
                BestDistSq = DistSq;
                Best = Candidate;
            }
        }

        if (!Best.IsValid())
        {
            return;
        }

        if (Current)
        {
            Current->Who = Best;
        }
        else
        {
            W.Add<HTarget>(E, { Best });
        }
    });
}

void ChaseSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    W.Each<HChase, HTarget, HTransform, HVelocity>([&](HEntity, HChase& C, HTarget& T, HTransform& Tr, HVelocity& V)
    {
        const HTransform* TargetTr = W.Get<HTransform>(T.Who); // 죽은 핸들이면 nullptr
        if (!TargetTr)
        {
            V.Value = {};
            return;
        }

        HVec3 ToTarget = TargetTr->Pos - Tr.Pos;
        ToTarget.Y = 0.0f;
        const float Dist = Length(ToTarget);
        V.Value = Dist > C.StopDistance ? ToTarget * (C.Speed / Dist) : HVec3{};
    });
}

void MeleeSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    const float Dt = Ctx.Dt;
    HEventQueue<HDamageEvent>& Damages = W.Events<HDamageEvent>();
    W.Each<HMeleeAttack, HTransform, HTarget>([&](HEntity E, HMeleeAttack& M, HTransform& Tr, HTarget& T)
    {
        M.Cooldown -= Dt;
        if (M.Cooldown > 0.0f)
        {
            return;
        }

        const HTransform* TargetTr = W.Get<HTransform>(T.Who);
        if (!TargetTr)
        {
            return;
        }

        const float Reach = M.Range * 1.05f;
        if (LengthSq(TargetTr->Pos - Tr.Pos) <= Reach * Reach)
        {
            Damages.Push({ T.Who, E, M.Damage });
            M.Cooldown = M.Interval;
        }
    });
}
} // namespace

bool CombatModule(HApp& A)
{
    // 의존 모듈은 직접 추가한다 (이미 있으면 HApp이 무시).
    if (!A.AddModule("Movement", MovementModule) || !A.AddModule("Health", HealthModule))
    {
        return false;
    }

    A.GetWorld().Resource<HTargetingSettings>();
    A.FixedUpdate()
        .AddSystem(gameplay::Decide, "Combat.AcquireTarget", AcquireTargetSystem)
        .AddSystem(gameplay::Decide, "Combat.Chase", ChaseSystem)
        .AddSystem(gameplay::Act, "Combat.Melee", MeleeSystem);

    return true;
}

} // namespace heed
