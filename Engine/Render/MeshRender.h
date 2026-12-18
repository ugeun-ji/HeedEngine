#pragma once

#include "Core/Math.h"
#include "Render/Mesh.h"
#include "Render/Renderer.h"

#include <cstdint>

namespace heed
{

class HApp;

// 메인 월드 컴포넌트: 이 엔티티를 Mesh로 그린다 (언리얼 UStaticMeshComponent의 메시 고유 부분).
// HTransform(위치, 크기)과 HPrimitive(공통 계약: 보이기 등)가 함께 있어야 그려진다.
// Mesh가 무효(기본값)면 그리지 않는다.
struct HMeshRenderer
{
    HMeshHandle Mesh;
    float Color[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
};

// 메인 월드 리소스: 엔진 내장 메시 (MeshRenderModule이 만든다)
struct HBuiltinMeshes
{
    HMeshHandle Cube;
    HMeshHandle Sphere;
    HMeshHandle Plane;
};

// 메시를 GPU에 올리고 핸들을 돌려준다. 실패하면 무효 핸들. 컬링용 경계 구도 여기서 계산한다.
// 지금은 Run 전(모듈 빌드)에만 가능하다. 렌더 스레드가 디바이스를 쓰는 동안에는 만들 수 없다.
HMeshHandle CreateMesh(HApp& A, const HMeshData& Data, const char* Name);

// 인스턴싱 메시 렌더러. HTransform + HPrimitive + HMeshRenderer 엔티티를 메인 뷰로 그린다.
// 같은 메시를 쓰는 엔티티끼리 묶어 메시당 드로우 1회. 공통 부분(뷰, 그리기 목록)은 Engine.Renderer 모듈.
//   [Extract] MeshRender.Extract : 메인 월드 -> 메시별 인스턴스 (메인 스레드)
//   [Prepare] MeshRender.Cull    : 절두체 컬링, 인스턴스 버퍼 업로드, HDrawList에 메시당 1개 (렌더 스레드)
bool MeshRenderModule(HApp& A);

} // namespace heed
