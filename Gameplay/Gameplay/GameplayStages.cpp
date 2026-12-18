#include "Gameplay/GameplayStages.h"

#include "App/App.h"

namespace heed
{

bool GameplayStagesModule(HApp& A)
{
    A.FixedUpdate()
        .AddStage(gameplay::Decide, stage::Update)
        .AddStage(gameplay::Move, gameplay::Decide)
        .AddStage(gameplay::Act, gameplay::Move)
        .AddStage(gameplay::Resolve, gameplay::Act)
        .AddStage(gameplay::Cleanup, gameplay::Resolve);

    return true;
}

} // namespace heed
