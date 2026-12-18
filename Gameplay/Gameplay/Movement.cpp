#include "Gameplay/Movement.h"

#include "App/App.h"
#include "Gameplay/GameplayStages.h"

#include <algorithm>

namespace heed
{

namespace
{
void IntegrateSystem(HSystemContext& Ctx)
{
    const float Dt = Ctx.Dt;
    const HWorldBounds* Bounds = Ctx.W.TryResource<HWorldBounds>();

    Ctx.W.Each<HVelocity, HTransform>([&](HEntity, HVelocity& V, HTransform& Tr)
    {
        Tr.Pos += V.Value * Dt;
        if (Bounds)
        {
            Tr.Pos.X = std::clamp(Tr.Pos.X, Bounds->Min.X, Bounds->Max.X);
            Tr.Pos.Y = std::clamp(Tr.Pos.Y, Bounds->Min.Y, Bounds->Max.Y);
            Tr.Pos.Z = std::clamp(Tr.Pos.Z, Bounds->Min.Z, Bounds->Max.Z);
        }
    });
}
} // namespace

bool MovementModule(HApp& A)
{
    if (!A.AddModule("GameplayStages", GameplayStagesModule))
    {
        return false;
    }

    A.FixedUpdate()
        .AddSystem(gameplay::Move, "Movement.Integrate", IntegrateSystem);

    return true;
}

} // namespace heed
