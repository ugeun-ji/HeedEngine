#include "BattleGame.h"

#include "App/App.h"
#include "Core/Log.h"
#include "Core/Random.h"
#include "Gameplay/Combat.h"
#include "Gameplay/GameplayStages.h"
#include "Gameplay/Health.h"
#include "Gameplay/Movement.h"

using namespace heed;

namespace
{

void SpawnMonster(HWorld& W)
{
    HRandom& Rng = W.Resource<HRandom>();
    const float A = W.Resource<HBattleConfig>().ArenaHalf;
    const HEntity E = W.Create();

    W.Add<HTransform>(E, { HVec3{ Rng.Range(-A, A), 0.5f, Rng.Range(-A, A) } });
    W.Add<HVelocity>(E);
    W.Add<HHealth>(E, { 100.0f, 100.0f });
    W.Add<HTeam>(E, { static_cast<uint8_t>(Rng.Next() & 1) });
    W.Add<HChase>(E, { Rng.Range(4.0f, 7.0f), 1.5f });

    HMeleeAttack Melee;
    Melee.Range = 1.5f;
    Melee.Damage = Rng.Range(8.0f, 16.0f);
    Melee.Interval = 1.0f;
    Melee.Cooldown = Rng.Range(0.0f, 1.0f);
    W.Add<HMeleeAttack>(E, Melee);
}

// EndPlay: 사라지는 몬스터 수만큼 새로 스폰 (개체 수 유지).
// 사망이든 다른 이유든 삭제되기만 하면 반응한다. 새 몬스터의 BeginPlay는 다음 스텝.
void RespawnSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    uint32_t MonsterCount = 0;
    W.EachIn<HTeam>(W.Despawning(), [&](HEntity, HTeam&) { ++MonsterCount; });

    for (uint32_t I = 0; I < MonsterCount; ++I)
    {
        SpawnMonster(W);
    }
}

void CountKillsSystem(HSystemContext& Ctx)
{
    Ctx.W.Resource<HBattleStats>().Kills += Ctx.W.Events<HDeathEvent>().Size();
}

} // namespace

bool BattleGameModule(HApp& A)
{
    if (!A.AddModule("Combat", CombatModule))
    {
        return false;
    }

    HWorld& W = A.GetWorld();
    const HBattleConfig& Config = W.Resource<HBattleConfig>();
    W.SetResource<HBattleStats>();
    W.SetResource<HWorldBounds>({ HVec3{ -Config.ArenaHalf, -1000.0f, -Config.ArenaHalf },
                                 HVec3{ Config.ArenaHalf, 1000.0f, Config.ArenaHalf } });

    for (uint32_t I = 0; I < Config.MonsterCount; ++I)
    {
        SpawnMonster(W);
    }

    A.FixedUpdate()
        .AddSystem(gameplay::Cleanup, "Battle.CountKills", CountKillsSystem)
        .AddSystem(stage::EndPlay, "Battle.Respawn", RespawnSystem);

    A.AddShutdown([](HApp& Self)
    {
        Log("kills %llu", static_cast<unsigned long long>(Self.GetWorld().Resource<HBattleStats>().Kills));
    });

    return true;
}
