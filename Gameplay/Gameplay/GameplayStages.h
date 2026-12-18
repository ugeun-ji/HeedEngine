#pragma once

namespace heed
{

class HApp;

// 게임플레이 라이브러리의 스테이지. FixedUpdate의 엔진 Update 스테이지 바로 뒤에 끼워 넣는다:
//   First → BeginPlay → PreUpdate → Update → [Decide → Move → Act → Resolve → Cleanup]
//         → PostUpdate → EndPlay → Last
// 엔티티 생성/삭제에 대한 반응은 여기가 아니라 엔진의 BeginPlay/EndPlay에서 한다.
namespace gameplay
{
inline constexpr const char* Decide = "Gameplay.Decide";   // AI, 타겟 선택, 의도 결정
inline constexpr const char* Move = "Gameplay.Move";       // 위치 갱신
inline constexpr const char* Act = "Gameplay.Act";         // 행동 실행 (공격 등) -> 이벤트 발행
inline constexpr const char* Resolve = "Gameplay.Resolve"; // 이벤트 결과 적용 (피해, 상태 변화)
inline constexpr const char* Cleanup = "Gameplay.Cleanup"; // 결과에 따른 후처리 (사망 시 Destroy 예약 등)
} // namespace gameplay

// 게임플레이 모듈들이 각자 AddModule("GameplayStages", ...)로 부른다. 중복 빌드는 HApp이 막는다.
bool GameplayStagesModule(HApp& A);

} // namespace heed
