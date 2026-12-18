#include "Render/MeshRender.h"

#include "App/App.h"
#include "App/AppResources.h"
#include "Core/HandlePool.h"
#include "Core/Log.h"
#include "Platform/File.h"
#include "Scene/Transform.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace heed
{

namespace
{

constexpr uint32_t kMaxInstances = 16384;

// 정점 버퍼 슬롯 1, 인스턴스 1개
struct HInstanceData
{
    float Pos[3];
    float Scale[3];
    float Color[4];
};

// 푸시 상수 (Mesh.hlsl의 cbuffer와 같은 배치)
struct HFrameConstants
{
    HMat4 ViewProj;
    float LightDir[3];
    float Pad;
};

struct HGpuMesh
{
    rhi::HBufferHandle VB;
    rhi::HBufferHandle IB;
    uint32_t IndexCount = 0;
    HVec3 BoundCenter; // 로컬 경계 구 (컬링용)
    float BoundRadius = 0.0f;
    std::string Name;
};

// 렌더 월드 리소스: 등록된 메시와 공용 GPU 리소스
struct HMeshLibrary
{
    HHandlePool<HMeshHandle, HGpuMesh> Meshes;
    rhi::HPipelineHandle Pipeline;
    rhi::HBufferHandle InstanceVB[rhi::kMaxFramesInFlight];
};

// 메시 하나에 모인 인스턴스 (메시 슬롯 번호로 찾는다)
struct HBucket
{
    HMeshHandle Mesh;
    std::vector<HInstanceData> Instances;
};

// 렌더 월드 리소스: Extract가 채우고 Prepare가 읽는다
struct HMeshRenderData
{
    std::vector<HBucket> Buckets;       // 메시 슬롯 번호별 (재사용해서 매 프레임 할당 안 함)
    std::vector<HInstanceData> Visible; // 컬링 통과분을 메시 순서로 이어 붙인 것 = 인스턴스 버퍼 내용
    HFrameConstants Constants;          // HDrawItem이 가리킨다
    bool bMissingLogged = false;
    bool bOverflowLogged = false;

    // 통계 (종료 시 로그)
    uint64_t Frames = 0;
    uint64_t Submitted = 0;
    uint64_t Drawn = 0;
};

// [Extract] 메인 월드(읽기 전용) -> 렌더 월드. 메인 스레드.
void ExtractSystem(HSystemContext& Ctx)
{
    const HWorld& Main = *Ctx.MainWorld;
    HMeshLibrary& Library = Ctx.W.Resource<HMeshLibrary>();
    HMeshRenderData& Data = Ctx.W.Resource<HMeshRenderData>();

    for (HBucket& Bucket : Data.Buckets)
    {
        Bucket.Instances.clear();
    }

    // 고정 스텝 보간: 직전 스텝 위치와 현재 위치 사이를 Alpha만큼
    const float Alpha = Main.Resource<HRenderSettings>().bInterpolate ? Main.Resource<HFixedTime>().Alpha : 1.0f;
    const HStore<HPreviousTransform>* Previous = Main.FindStore<HPreviousTransform>();
    const HStore<HPrimitive>* Primitives = Main.FindStore<HPrimitive>();

    uint32_t Total = 0;
    uint32_t Missing = 0;
    bool bOverflow = false;
    Main.Each<HMeshRenderer, HTransform>([&](HEntity E, const HMeshRenderer& M, const HTransform& Tr)
    {
        const HPrimitive* Prim = Primitives ? Primitives->Get(E) : nullptr;
        if (!Prim)
        {
            ++Missing;
            return;
        }

        if (!Prim->bVisible || !Library.Meshes.IsAlive(M.Mesh))
        {
            return;
        }

        if (Total >= kMaxInstances)
        {
            bOverflow = true;
            return;
        }

        if (M.Mesh.Index >= Data.Buckets.size())
        {
            Data.Buckets.resize(M.Mesh.Index + 1);
        }

        const HVec3 Pos = InterpolatedPosition(Tr, Previous ? Previous->Get(E) : nullptr, Alpha);
        HBucket& Bucket = Data.Buckets[M.Mesh.Index];
        Bucket.Mesh = M.Mesh;
        Bucket.Instances.push_back({ { Pos.X, Pos.Y, Pos.Z },
                                     { Tr.Scale.X, Tr.Scale.Y, Tr.Scale.Z },
                                     { M.Color[0], M.Color[1], M.Color[2], M.Color[3] } });
        ++Total;
    });

    if (Missing && !Data.bMissingLogged)
    {
        Log("[MeshRender] %u entities have HMeshRenderer but no HPrimitive, not drawn", Missing);
        Data.bMissingLogged = true;
    }

    if (bOverflow && !Data.bOverflowLogged)
    {
        Log("[MeshRender] more than %u instances, extra entities are not drawn", kMaxInstances);
        Data.bOverflowLogged = true;
    }
}

// [Prepare] 메인 뷰 절두체로 컬링 -> 인스턴스 버퍼 업로드 -> 메시마다 HDrawItem. 렌더 스레드.
// Renderer.ComputeView 뒤에 돈다 (late latch가 반영된 시점으로 컬링).
void CullSystem(HSystemContext& Ctx)
{
    HWorld& RW = Ctx.W;
    const HMainView& View = RW.Resource<HMainView>();
    const HRenderFrame& Frame = RW.Resource<HRenderFrame>();
    HMeshLibrary& Library = RW.Resource<HMeshLibrary>();
    HMeshRenderData& Data = RW.Resource<HMeshRenderData>();
    HDrawList& Draws = RW.Resource<HDrawList>();

    Data.Constants.ViewProj = View.ViewProj;
    Data.Constants.LightDir[0] = View.LightDir.X;
    Data.Constants.LightDir[1] = View.LightDir.Y;
    Data.Constants.LightDir[2] = View.LightDir.Z;
    Data.Constants.Pad = 0.0f;

    const bool bCull = View.Settings.bFrustumCull;
    Data.Visible.clear();
    for (const HBucket& Bucket : Data.Buckets)
    {
        const HGpuMesh* Mesh = Bucket.Instances.empty() ? nullptr : Library.Meshes.Get(Bucket.Mesh);
        if (!Mesh)
        {
            continue;
        }

        const uint32_t First = static_cast<uint32_t>(Data.Visible.size());
        for (const HInstanceData& Inst : Bucket.Instances)
        {
            // 회전이 없어서 경계 구 = 중심 * 크기 + 위치, 반지름 * 가장 큰 크기
            const HVec3 Center = { Mesh->BoundCenter.X * Inst.Scale[0] + Inst.Pos[0],
                                   Mesh->BoundCenter.Y * Inst.Scale[1] + Inst.Pos[1],
                                   Mesh->BoundCenter.Z * Inst.Scale[2] + Inst.Pos[2] };
            const float MaxScale =
                std::max({ std::fabs(Inst.Scale[0]), std::fabs(Inst.Scale[1]), std::fabs(Inst.Scale[2]) });
            if (!bCull || View.Frustum.IntersectsSphere(Center, Mesh->BoundRadius * MaxScale))
            {
                Data.Visible.push_back(Inst);
            }
        }

        Data.Submitted += Bucket.Instances.size();
        const uint32_t Count = static_cast<uint32_t>(Data.Visible.size()) - First;
        if (Count == 0)
        {
            continue;
        }

        HDrawItem Item;
        Item.Pipeline = Library.Pipeline;
        Item.Constants = &Data.Constants;
        Item.ConstantsBytes = sizeof(Data.Constants);
        Item.VertexBuffer = Mesh->VB;
        Item.IndexBuffer = Mesh->IB;
        Item.InstanceBuffer = Library.InstanceVB[Frame.FrameIndex];
        Item.IndexCount = Mesh->IndexCount;
        Item.InstanceCount = Count;
        Item.FirstInstance = First;
        Draws.Items.push_back(Item);
    }

    ++Data.Frames;
    Data.Drawn += Data.Visible.size();
    if (Data.Visible.empty())
    {
        return;
    }

    void* Mapped = Frame.Device->MapBuffer(Library.InstanceVB[Frame.FrameIndex]);
    std::memcpy(Mapped, Data.Visible.data(), Data.Visible.size() * sizeof(HInstanceData));
}

void ShutdownMeshRender(HApp& A)
{
    const HMeshRenderData& Data = A.GetRenderWorld().Resource<HMeshRenderData>();
    if (Data.Frames)
    {
        Log("[MeshRender] avg instances per frame: %.0f submitted, %.0f drawn after culling",
            static_cast<double>(Data.Submitted) / Data.Frames, static_cast<double>(Data.Drawn) / Data.Frames);
    }

    rhi::HDevice& Device = A.GetDevice();
    HMeshLibrary& Library = A.GetRenderWorld().Resource<HMeshLibrary>();
    Library.Meshes.ForEach([&](HGpuMesh& Mesh)
    {
        Device.DestroyBuffer(Mesh.VB);
        Device.DestroyBuffer(Mesh.IB);
    });

    for (const rhi::HBufferHandle Hnd : Library.InstanceVB)
    {
        Device.DestroyBuffer(Hnd);
    }

    Device.DestroyPipeline(Library.Pipeline);
}

} // namespace

HMeshHandle CreateMesh(HApp& A, const HMeshData& Data, const char* Name)
{
    if (A.IsRunning())
    {
        Log("[MeshRender] CreateMesh('%s') during Run is not supported yet", Name);
        return {};
    }

    HMeshLibrary* Library = A.GetRenderWorld().TryResource<HMeshLibrary>();
    if (!Library || Data.Vertices.empty() || Data.Indices.empty())
    {
        Log("[MeshRender] CreateMesh('%s') failed (module not built or empty data)", Name);
        return {};
    }

    // 경계 구: AABB 중심에서 가장 먼 정점까지
    HVec3 Min = { Data.Vertices[0].Pos[0], Data.Vertices[0].Pos[1], Data.Vertices[0].Pos[2] };
    HVec3 Max = Min;
    for (const HMeshVertex& V : Data.Vertices)
    {
        Min = { std::min(Min.X, V.Pos[0]), std::min(Min.Y, V.Pos[1]), std::min(Min.Z, V.Pos[2]) };
        Max = { std::max(Max.X, V.Pos[0]), std::max(Max.Y, V.Pos[1]), std::max(Max.Z, V.Pos[2]) };
    }

    HGpuMesh Mesh;
    Mesh.BoundCenter = (Min + Max) * 0.5f;
    for (const HMeshVertex& V : Data.Vertices)
    {
        const HVec3 D = HVec3{ V.Pos[0], V.Pos[1], V.Pos[2] } - Mesh.BoundCenter;
        Mesh.BoundRadius = std::max(Mesh.BoundRadius, Length(D));
    }

    rhi::HDevice& Device = A.GetDevice();
    Mesh.Name = Name;
    Mesh.IndexCount = static_cast<uint32_t>(Data.Indices.size());
    Mesh.VB = Device.CreateBuffer({ Data.Vertices.size() * sizeof(HMeshVertex), sizeof(HMeshVertex),
                                    rhi::HBufferUsage::Vertex, Data.Vertices.data() });
    Mesh.IB = Device.CreateBuffer({ Data.Indices.size() * sizeof(uint32_t), sizeof(uint32_t),
                                    rhi::HBufferUsage::Index, Data.Indices.data() });

    Log("[MeshRender] mesh '%s': %zu vertices, %u triangles, bound radius %.3f", Name, Data.Vertices.size(),
        Mesh.IndexCount / 3, Mesh.BoundRadius);

    return Library->Meshes.Add(std::move(Mesh));
}

bool MeshRenderModule(HApp& A)
{
    // 공통 부분(뷰, 그리기 목록, 메인 패스 그리기). 이미 있으면 다시 만들지 않는다.
    if (!A.AddModule("Engine.Renderer", RendererModule))
    {
        return false;
    }

    rhi::HDevice& Device = A.GetDevice();

    std::string ShaderSource;
    if (!ReadTextFile(HEED_SHADER_DIR "Mesh.hlsl", ShaderSource))
    {
        Log("shader not found: %s", HEED_SHADER_DIR "Mesh.hlsl");
        return false;
    }

    rhi::HPipelineDesc PipeDesc;
    PipeDesc.ShaderSource = ShaderSource.data();
    PipeDesc.ShaderSourceSize = ShaderSource.size();
    PipeDesc.ShaderName = "Mesh.hlsl";
    PipeDesc.PushConstantBytes = sizeof(HFrameConstants);
    PipeDesc.Attributes = {
        { "POSITION", 0, rhi::HFormat::RGB32Float, 0, 0, false },
        { "NORMAL", 0, rhi::HFormat::RGB32Float, 0, 12, false },
        { "INST_POS", 0, rhi::HFormat::RGB32Float, 1, 0, true },
        { "INST_SCALE", 0, rhi::HFormat::RGB32Float, 1, 12, true },
        { "INST_COLOR", 0, rhi::HFormat::RGBA32Float, 1, 24, true },
    };

    HMeshLibrary Library;
    Library.Pipeline = Device.CreatePipeline(PipeDesc);
    if (!Library.Pipeline.IsValid())
    {
        return false;
    }

    // 인스턴스 버퍼는 프레임 슬롯마다 하나 (GPU가 읽는 중인 버퍼를 덮어쓰지 않게)
    for (rhi::HBufferHandle& Hnd : Library.InstanceVB)
    {
        Hnd = Device.CreateBuffer({ kMaxInstances * sizeof(HInstanceData), sizeof(HInstanceData),
                                    rhi::HBufferUsage::Vertex, nullptr });
    }

    HWorld& RW = A.GetRenderWorld();
    RW.SetResource<HMeshLibrary>(std::move(Library));
    RW.SetResource<HMeshRenderData>();

    HBuiltinMeshes Builtin;
    Builtin.Cube = CreateMesh(A, MakeCubeMesh(), "Cube");
    Builtin.Sphere = CreateMesh(A, MakeSphereMesh(16, 12), "Sphere");
    Builtin.Plane = CreateMesh(A, MakePlaneMesh(), "Plane");
    A.GetWorld().SetResource<HBuiltinMeshes>(Builtin);

    A.Extract().AddSystem(stage::Extract, "MeshRender.Extract", ExtractSystem);
    A.Render().AddSystem(stage::Prepare, "MeshRender.Cull", CullSystem);
    A.AddShutdown(ShutdownMeshRender);

    return true;
}

} // namespace heed
