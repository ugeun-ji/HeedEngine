#pragma once

#include "Core/Math.h"

namespace heed
{

// 엔티티의 월드 공간 배치. 시뮬레이션(FixedUpdate)이 바꾸고 렌더는 Extract에서 읽는다.
struct HTransform
{
    HVec3 Pos;
    HVec3 Scale = { 1.0f, 1.0f, 1.0f };
};

// 직전 고정 스텝의 위치. 렌더 보간용. 엔진이 관리한다:
//   [FixedUpdate.BeginPlay] Engine.InitPrevious     : HTransform이 있는 새 엔티티에 부착 (시작점 = 스폰 위치)
//   [FixedUpdate.First]     Engine.SnapshotPrevious : 스텝 시작 시점 위치 저장
struct HPreviousTransform
{
    HVec3 Pos;
};

// 렌더용 위치. Previous가 없으면(아직 BeginPlay 전) 현재 위치.
inline HVec3 InterpolatedPosition(const HTransform& Current, const HPreviousTransform* Previous, float Alpha)
{
    return Previous ? Lerp(Previous->Pos, Current.Pos, Alpha) : Current.Pos;
}

} // namespace heed
