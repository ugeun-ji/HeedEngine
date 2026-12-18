#include "BattleGame.h"
#include "BattleRender.h"

#include "App/App.h"

#include <windows.h>

using namespace heed;

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    HApp A;
    if (!A.Init({}))
    {
        return 1;
    }

    A.GetWorld().SetResource<HBattleConfig>({ 10000, 100.0f });

    // 이 게임 규칙 -> 표현. 범용 모듈(Combat, Movement, Health)은 Battle이 의존성으로 끌어온다.
    const bool bBuilt = A.AddModule("Battle", BattleGameModule) &&
                        A.AddModule("BattleRender", BattleRenderModule);
    if (!bBuilt)
    {
        return 2;
    }

    return A.Run();
}
