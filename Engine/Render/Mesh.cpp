#include "Render/Mesh.h"

#include "Core/Math.h"

#include <cmath>

namespace heed
{

namespace
{
constexpr float kPi = 3.14159265358979f;

// 면 하나 (법선 N, 접선 Tu, Tv). Cross(Tu, Tv) = -N 이 되게 고르면
// (-Tu-Tv, -Tu+Tv, +Tu+Tv, +Tu-Tv) 순서가 화면에서 시계 방향(앞면)이 된다.
void AddQuad(HMeshData& Out, HVec3 Center, HVec3 N, HVec3 Tu, HVec3 Tv)
{
    const uint32_t Base = static_cast<uint32_t>(Out.Vertices.size());
    const HVec3 Corners[4] = { Center - Tu - Tv, Center - Tu + Tv, Center + Tu + Tv, Center + Tu - Tv };
    for (const HVec3& P : Corners)
    {
        Out.Vertices.push_back({ { P.X, P.Y, P.Z }, { N.X, N.Y, N.Z } });
    }

    const uint32_t Quad[6] = { 0, 1, 2, 0, 2, 3 };
    for (const uint32_t Q : Quad)
    {
        Out.Indices.push_back(Base + Q);
    }
}
} // namespace

HMeshData MakeCubeMesh()
{
    struct HFace
    {
        HVec3 N;
        HVec3 Tu;
        HVec3 Tv;
    };

    const HFace Faces[6] = {
        { { 0, 0, -1 }, { 1, 0, 0 }, { 0, 1, 0 } },
        { { 0, 0, 1 }, { -1, 0, 0 }, { 0, 1, 0 } },
        { { 1, 0, 0 }, { 0, 0, 1 }, { 0, 1, 0 } },
        { { -1, 0, 0 }, { 0, 0, -1 }, { 0, 1, 0 } },
        { { 0, 1, 0 }, { 1, 0, 0 }, { 0, 0, 1 } },
        { { 0, -1, 0 }, { 1, 0, 0 }, { 0, 0, -1 } },
    };

    HMeshData Out;
    for (const HFace& F : Faces)
    {
        AddQuad(Out, F.N * 0.5f, F.N, F.Tu * 0.5f, F.Tv * 0.5f);
    }

    return Out;
}

HMeshData MakePlaneMesh()
{
    HMeshData Out;
    AddQuad(Out, { 0, 0, 0 }, { 0, 1, 0 }, { 0.5f, 0, 0 }, { 0, 0, 0.5f });

    return Out;
}

// 위도 Phi(-90 ~ +90도), 경도 Theta(0 ~ 360도). 경도 방향은 HCamera::Forward와 같은 규칙 (Theta=0 -> +Z).
// 위도 방향(위) = Tu, 경도 방향 = Tv로 두면 Cross(Tu, Tv) = -N 이라 큐브와 같은 꼭짓점 순서가 앞면이 된다.
HMeshData MakeSphereMesh(uint32_t Segments, uint32_t Rings)
{
    HMeshData Out;
    const uint32_t Columns = Segments + 1; // 이음매에서 꼭짓점을 겹쳐 둔다

    for (uint32_t I = 0; I <= Rings; ++I)
    {
        const float Phi = -0.5f * kPi + kPi * static_cast<float>(I) / static_cast<float>(Rings);
        for (uint32_t J = 0; J <= Segments; ++J)
        {
            const float Theta = 2.0f * kPi * static_cast<float>(J) / static_cast<float>(Segments);
            const HVec3 N = { std::cos(Phi) * std::sin(Theta), std::sin(Phi), std::cos(Phi) * std::cos(Theta) };
            const HVec3 P = N * 0.5f;
            Out.Vertices.push_back({ { P.X, P.Y, P.Z }, { N.X, N.Y, N.Z } });
        }
    }

    for (uint32_t I = 0; I < Rings; ++I)
    {
        for (uint32_t J = 0; J < Segments; ++J)
        {
            // (I,J) -> (I,J+1) -> (I+1,J+1) -> (I+1,J)
            const uint32_t V0 = I * Columns + J;
            const uint32_t V1 = I * Columns + J + 1;
            const uint32_t V2 = (I + 1) * Columns + J + 1;
            const uint32_t V3 = (I + 1) * Columns + J;
            const uint32_t Tris[6] = { V0, V1, V2, V0, V2, V3 };
            Out.Indices.insert(Out.Indices.end(), Tris, Tris + 6);
        }
    }

    return Out;
}

} // namespace heed
