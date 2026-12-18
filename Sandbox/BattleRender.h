#pragma once

namespace heed
{
class HApp;
} // namespace heed

// 이 데모의 보이는 모습. 렌더링 자체는 엔진(Engine.MeshRender, Engine.FlyCamera)이 한다.
//   [BeginPlay]  BattleRender.AttachVisuals : 새 몬스터에 메시(팀 0 큐브, 팀 1 구)와 크기
//   [PostUpdate] BattleRender.Colorize      : 팀 색 x 체력 밝기
//   [Update]     BattleRender.Toggles       : I = 보간, L = 카메라 late latch
// 바닥 엔티티 하나와 카메라 시작 위치도 여기서 정한다.
bool BattleRenderModule(heed::HApp& A);
