#include "Render/Renderer.h"

#include "App/App.h"
#include "App/AppResources.h"

#include <cmath>
#include <cstring>

namespace heed
{

// 행 벡터 규약(clip = v * M)이라 M의 열 j가 clip 성분 j를 만든다. D3D 깊이 범위 0 ~ w.
// 평면: w+x, w-x, w+y, w-y, z, w-z >= 0
HFrustum HFrustum::FromViewProjection(const HMat4& ViewProj)
{
    static constexpr float kW[6] = { 1, 1, 1, 1, 0, 1 };      // w 열 계수
    static constexpr int kAxis[6] = { 0, 0, 1, 1, 2, 2 };      // x, y, z 열
    static constexpr float kSign[6] = { 1, -1, 1, -1, 1, -1 }; // 축 열 계수

    HFrustum F;
    for (int P = 0; P < 6; ++P)
    {
        for (int I = 0; I < 4; ++I)
        {
            F.Planes[P][I] = kW[P] * ViewProj.M[I][3] + kSign[P] * ViewProj.M[I][kAxis[P]];
        }

        const float* N = F.Planes[P];
        const float Len = std::sqrt(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
        const float Inv = Len > 0.0f ? 1.0f / Len : 0.0f;
        for (float& V : F.Planes[P])
        {
            V *= Inv;
        }
    }

    return F;
}

bool HFrustum::IntersectsSphere(HVec3 Center, float Radius) const
{
    for (const auto& P : Planes)
    {
        if (P[0] * Center.X + P[1] * Center.Y + P[2] * Center.Z + P[3] < -Radius)
        {
            return false;
        }
    }

    return true;
}

namespace
{

// [Extract] 메인 스레드
void ExtractViewSystem(HSystemContext& Ctx)
{
    const HWorld& Main = *Ctx.MainWorld;
    HMainView& View = Ctx.W.Resource<HMainView>();
    View.Camera = Main.Resource<HCamera>();
    View.Settings = Main.Resource<HRenderSettings>();

    HMainPassSettings& Pass = Ctx.W.Resource<HMainPassSettings>();
    std::memcpy(Pass.ClearColor, View.Settings.ClearColor, sizeof(Pass.ClearColor));
}

// [First] 렌더 스레드
void ClearDrawsSystem(HSystemContext& Ctx)
{
    Ctx.W.Resource<HDrawList>().Items.clear();
}

// [Prepare] late latch: 입력 샘플 뒤 커서가 더 움직인 만큼 시점 회전을 한 번 더 적용. 렌더 스레드.
// 컬링도 이 뒤라서 실제로 보이는 시점 기준이다.
void ComputeViewSystem(HSystemContext& Ctx)
{
    HMainView& View = Ctx.W.Resource<HMainView>();
    const HLateInput& Late = Ctx.W.Resource<HLateInput>();

    if (View.Settings.bLateLatchCamera && View.Camera.bMouseLook && Late.bLookActive)
    {
        ApplyLook(View.Camera, Late.MouseDX, Late.MouseDY);
    }

    View.ViewProj = ViewProjection(View.Camera, Ctx.W.Resource<HViewSize>().Aspect());
    View.Frustum = HFrustum::FromViewProjection(View.ViewProj);
    View.LightDir = Normalize(View.Settings.LightDir);
}

// [MainPass] 패스 시작/종료는 엔진(App)이 한다. 렌더 스레드.
void DrawMainPassSystem(HSystemContext& Ctx)
{
    const HDrawList& List = Ctx.W.Resource<HDrawList>();
    rhi::HCommandList& Cmd = *Ctx.W.Resource<HRenderFrame>().Cmd;

    rhi::HPipelineHandle BoundPipeline;
    const void* BoundConstants = nullptr;
    rhi::HBufferHandle BoundInstances;
    for (const HDrawItem& Item : List.Items)
    {
        if (Item.InstanceCount == 0)
        {
            continue;
        }

        const bool bNewPipeline = !(Item.Pipeline == BoundPipeline);
        if (bNewPipeline)
        {
            Cmd.SetPipeline(Item.Pipeline);
            BoundPipeline = Item.Pipeline;
        }

        if (Item.Constants && (bNewPipeline || Item.Constants != BoundConstants))
        {
            Cmd.PushConstants(Item.Constants, Item.ConstantsBytes);
            BoundConstants = Item.Constants;
        }

        if (bNewPipeline || !(Item.InstanceBuffer == BoundInstances))
        {
            Cmd.SetVertexBuffer(1, Item.InstanceBuffer);
            BoundInstances = Item.InstanceBuffer;
        }

        Cmd.SetVertexBuffer(0, Item.VertexBuffer);
        Cmd.SetIndexBuffer(Item.IndexBuffer);
        Cmd.DrawIndexed(Item.IndexCount, Item.InstanceCount, 0, 0, Item.FirstInstance);
    }
}

} // namespace

bool RendererModule(HApp& A)
{
    HWorld& W = A.GetWorld();
    W.Resource<HCamera>();
    W.Resource<HRenderSettings>();

    HWorld& RW = A.GetRenderWorld();
    RW.SetResource<HMainView>();
    RW.SetResource<HDrawList>();

    A.Extract().AddSystem(stage::Extract, "Renderer.ExtractView", ExtractViewSystem);
    A.Render()
        .AddSystem(stage::First, "Renderer.ClearDraws", ClearDrawsSystem)
        .AddSystem(stage::Prepare, "Renderer.ComputeView", ComputeViewSystem)
        .AddSystem(stage::MainPass, "Renderer.DrawMainPass", DrawMainPassSystem);

    return true;
}

} // namespace heed
