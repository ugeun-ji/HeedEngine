#include "BattleRender.h"

#include "BattleGame.h"

#include "App/App.h"
#include "App/AppResources.h"
#include "Core/Log.h"
#include "Gameplay/Combat.h"
#include "Gameplay/Health.h"
#include "Render/Camera.h"
#include "Render/MeshRender.h"
#include "Scene/Transform.h"

#include <algorithm>

using namespace heed;

namespace
{

// 메인 월드 리소스: 디버그 토글 키 상태
struct HBattleRenderKeys
{
    bool bInterpolateWasDown = false;
    bool bLateLatchWasDown = false;
    bool bCullWasDown = false;
};

// 키를 누른 순간에만 뒤집는다
void ToggleOnPress(bool bDown, bool& bWasDown, bool& bValue, const char* What)
{
    if (bDown && !bWasDown)
    {
        bValue = !bValue;
        Log("%s %s", What, bValue ? "on" : "off");
    }

    bWasDown = bDown;
}

// [Update] I = 고정 스텝 보간, L = 카메라 late latch, C = 절두체 컬링 (비교용)
void ToggleSystem(HSystemContext& Ctx)
{
    const HInputState& Input = Ctx.W.Resource<HInputState>();
    HBattleRenderKeys& Keys = Ctx.W.Resource<HBattleRenderKeys>();
    HRenderSettings& Settings = Ctx.W.Resource<HRenderSettings>();

    ToggleOnPress(Input.IsKeyDown('I'), Keys.bInterpolateWasDown, Settings.bInterpolate, "render interpolation");
    ToggleOnPress(Input.IsKeyDown('L'), Keys.bLateLatchWasDown, Settings.bLateLatchCamera, "camera late latch");
    ToggleOnPress(Input.IsKeyDown('C'), Keys.bCullWasDown, Settings.bFrustumCull, "frustum culling");
}

// [BeginPlay] 새 몬스터에 메시를 붙인다. 팀 0 = 큐브, 팀 1 = 구
void AttachVisualsSystem(HSystemContext& Ctx)
{
    HWorld& W = Ctx.W;
    const HBuiltinMeshes& Meshes = W.Resource<HBuiltinMeshes>();
    W.EachIn<HTeam, HTransform>(W.Spawned(), [&](HEntity E, HTeam& Tm, HTransform& Tr)
    {
        const bool bCube = (Tm.Id & 1) == 0;
        Tr.Scale = bCube ? HVec3{ 0.8f, 1.0f, 0.8f } : HVec3{ 1.0f, 1.0f, 1.0f };

        HMeshRenderer Renderer;
        Renderer.Mesh = bCube ? Meshes.Cube : Meshes.Sphere;
        W.Add<HMeshRenderer>(E, Renderer);
        W.Add<HPrimitive>(E);
    });
}

// [PostUpdate] 팀 색 x 남은 체력 밝기
void ColorizeSystem(HSystemContext& Ctx)
{
    static constexpr float kTeamColors[2][3] = { { 0.95f, 0.35f, 0.25f }, { 0.25f, 0.55f, 0.95f } };

    Ctx.W.Each<HMeshRenderer, HTeam, HHealth>([](HEntity, HMeshRenderer& M, HTeam& Tm, HHealth& H)
    {
        const float Life = 0.35f + 0.65f * std::max(H.Hp, 0.0f) / H.MaxHp;
        const float* C = kTeamColors[Tm.Id & 1];
        M.Color[0] = C[0] * Life;
        M.Color[1] = C[1] * Life;
        M.Color[2] = C[2] * Life;
        M.Color[3] = 1.0f;
    });
}

} // namespace

bool BattleRenderModule(HApp& A)
{
    if (!A.AddModule("Engine.MeshRender", MeshRenderModule) || !A.AddModule("Engine.FlyCamera", FlyCameraModule))
    {
        return false;
    }

    HWorld& W = A.GetWorld();
    W.SetResource<HBattleRenderKeys>();

    HCamera& Cam = W.Resource<HCamera>();
    Cam.Pos = { 0.0f, 60.0f, -140.0f };
    Cam.Pitch = -0.4f;

    // 바닥: 그리기만 하는 엔티티 (팀이 없어서 전투·리스폰과 무관)
    const float GroundSize = W.Resource<HBattleConfig>().ArenaHalf * 2.0f + 20.0f;
    const HEntity Ground = W.Create();
    W.Add<HTransform>(Ground, { HVec3{ 0.0f, 0.0f, 0.0f }, HVec3{ GroundSize, 1.0f, GroundSize } });
    W.Add<HMeshRenderer>(Ground, { W.Resource<HBuiltinMeshes>().Plane, { 0.22f, 0.24f, 0.22f, 1.0f } });
    W.Add<HPrimitive>(Ground);

    A.Update().AddSystem(stage::Update, "BattleRender.Toggles", ToggleSystem);
    A.FixedUpdate()
        .AddSystem(stage::BeginPlay, "BattleRender.AttachVisuals", AttachVisualsSystem)
        .AddSystem(stage::PostUpdate, "BattleRender.Colorize", ColorizeSystem);

    return true;
}
