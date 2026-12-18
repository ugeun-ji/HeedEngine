#pragma once

#include "Core/Math.h"
#include "RHI/RHI.h"
#include "Render/Camera.h"

#include <cstdint>
#include <vector>

namespace heed
{

class HApp;

// ===================================================================================================================
// 메인 월드
// ===================================================================================================================

// 컴포넌트: 그려지는 엔티티의 공통 계약 (언리얼 UPrimitiveComponent의 공용 부분에 해당).
// 렌더러 컴포넌트(HMeshRenderer 등)는 HTransform + HPrimitive가 함께 있어야 그려진다.
// 종류와 무관한 것만 여기 둔다. 메시·색처럼 종류별 데이터는 각 렌더러 컴포넌트에.
struct HPrimitive
{
    bool bVisible = true;
};

// 리소스: 렌더 설정. Extract에서 렌더 월드(HMainView)로 복사된다.
struct HRenderSettings
{
    float ClearColor[4] = { 0.08f, 0.09f, 0.11f, 1.0f };
    HVec3 LightDir = { 0.4f, -1.0f, 0.3f }; // 빛이 나아가는 방향 (정규화는 렌더러가)
    bool bInterpolate = true;               // 고정 스텝 보간
    bool bLateLatchCamera = true;           // HCamera.bMouseLook일 때 렌더 스레드에서 시점 회전 재적용
    bool bFrustumCull = true;
};

// ===================================================================================================================
// 렌더 월드
// ===================================================================================================================

// 절두체. 평면 6개 (안쪽이 +). 렌더러들이 같은 것으로 컬링한다.
struct HFrustum
{
    float Planes[6][4] = {};

    static HFrustum FromViewProjection(const HMat4& ViewProj);
    bool IntersectsSphere(HVec3 Center, float Radius) const;
};

// 리소스: 이번 프레임 메인 뷰. Extract가 카메라·설정을 넣고, Prepare 첫 시스템이 late latch 뒤 행렬·절두체를 채운다.
struct HMainView
{
    HCamera Camera;
    HRenderSettings Settings;
    HMat4 ViewProj;
    HFrustum Frustum;
    HVec3 LightDir; // 정규화됨
};

// 그리기 한 번 (언리얼 FMeshBatch에 해당). 렌더러가 Prepare에서 HDrawList에 넣고, 엔진이 메인 패스에서 그린다.
// 정점 슬롯 규약: 0 = 메시 정점, 1 = 인스턴스 데이터.
struct HDrawItem
{
    rhi::HPipelineHandle Pipeline;
    const void* Constants = nullptr; // 푸시 상수. 렌더 월드 데이터를 가리킨다 (이번 프레임 끝까지 유효해야 함)
    uint32_t ConstantsBytes = 0;
    rhi::HBufferHandle VertexBuffer;
    rhi::HBufferHandle IndexBuffer;
    rhi::HBufferHandle InstanceBuffer;
    uint32_t IndexCount = 0;
    uint32_t InstanceCount = 0;
    uint32_t FirstInstance = 0;
};

// 리소스: 이번 프레임 그릴 것 전부. 렌더 First에서 비운다. 렌더러 종류와 무관하게 메인 패스는 이것만 본다.
struct HDrawList
{
    std::vector<HDrawItem> Items;
};

// 렌더러 공통 모듈. 렌더러 모듈(MeshRender 등)이 먼저 추가한다.
//   [Extract]  Renderer.ExtractView  : HCamera·HRenderSettings -> HMainView, 클리어 색
//   [First]    Renderer.ClearDraws   : HDrawList 비움
//   [Prepare]  Renderer.ComputeView  : late latch, 뷰·투영 행렬, 절두체 (Prepare 첫 시스템)
//   [MainPass] Renderer.DrawMainPass : HDrawList 순서대로 그린다
bool RendererModule(HApp& A);

} // namespace heed
