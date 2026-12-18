#pragma once

#include "Core/Handle.h"

#include <cstdint>
#include <vector>

namespace heed
{

struct HMeshTag;
using HMeshHandle = HHandle<HMeshTag>; // CreateMesh(MeshRender.h)가 발급

struct HMeshVertex
{
    float Pos[3];
    float Normal[3];
};

// CPU 쪽 메시 데이터. 삼각형 앞면 = 화면에서 시계 방향 (왼손 좌표계).
struct HMeshData
{
    std::vector<HMeshVertex> Vertices;
    std::vector<uint32_t> Indices;
};

// 내장 도형. 모두 원점 중심, 크기 1 (HTransform.Scale로 키운다).
HMeshData MakeCubeMesh();                                     // 한 변 1
HMeshData MakeSphereMesh(uint32_t Segments, uint32_t Rings);  // 지름 1. Segments = 경도 분할, Rings = 위도 분할
HMeshData MakePlaneMesh();                                    // XZ 평면 1x1, 위(+Y)를 봄

} // namespace heed
