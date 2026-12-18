#include "Gameplay/Health.h"

#include "App/App.h"
#include "Gameplay/GameplayStages.h"

namespace heed
{

namespace
{
void ApplyDamageSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    HEventQueue<HDeathEvent>& Deaths = W.Events<HDeathEvent>();
    for (const HDamageEvent& D : W.Events<HDamageEvent>().All())
    {
        HHealth* H = W.Get<HHealth>(D.Target);
        if (!H || H->Hp <= 0.0f)
        {
            continue;
        }

        H->Hp -= D.Amount;
        if (H->Hp <= 0.0f)
        {
            Deaths.Push({ D.Target, D.Source });
        }
    }
}

void DestroyDeadSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    if (!W.Resource<HHealthSettings>().bDestroyOnDeath)
    {
        return;
    }

    for (const HDeathEvent& D : W.Events<HDeathEvent>().All())
    {
        W.Destroy(D.Who); // 실제 삭제는 스케줄 끝
    }
}
} // namespace

bool HealthModule(HApp& A)
{
    if (!A.AddModule("GameplayStages", GameplayStagesModule))
    {
        return false;
    }

    A.GetWorld().Resource<HHealthSettings>();
    A.FixedUpdate()
        .AddSystem(gameplay::Resolve, "Health.ApplyDamage", ApplyDamageSystem)
        .AddSystem(gameplay::Cleanup, "Health.DestroyDead", DestroyDeadSystem);

    return true;
}

} // namespace heed
