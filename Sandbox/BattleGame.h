#pragma once

#include <cstdint>

namespace heed
{
class HApp;
} // namespace heed

// 리소스: 이 데모의 설정 (모듈 빌드 전에 넣으면 그 값을 쓴다)
struct HBattleConfig
{
    uint32_t MonsterCount = 10000;
    float ArenaHalf = 100.0f;
};

// 리소스: 집계
struct HBattleStats
{
    uint64_t Kills = 0;
};

// 이 데모에만 있는 규칙: 두 팀 몬스터 스폰, 죽으면 같은 수만큼 리스폰, 킬 집계.
// 의존 모듈: Combat (-> Movement, Health 자동)
// [Gameplay.Cleanup] Battle.CountKills : HDeathEvent 수만큼 킬 +1
// [EndPlay]          Battle.Respawn    : 사라지는 몬스터 수만큼 새로 스폰
bool BattleGameModule(heed::HApp& A);
