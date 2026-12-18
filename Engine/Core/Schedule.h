#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace heed
{

class HWorld;

struct HSystemContext
{
    HWorld& W;
    float Dt;
    uint64_t Tick; // 이 스케줄이 몇 번째 스텝을 도는 중인지 (0부터)

    // Extract 스케줄에서만 설정된다: 읽기 전용 메인(게임) 월드. W는 렌더 월드.
    // 다른 스케줄에서는 nullptr. 렌더 스레드 쪽 시스템은 메인 월드를 볼 수 없다.
    const HWorld* MainWorld = nullptr;
};

using HSystemFn = std::function<void(HSystemContext&)>;

// 시스템 실행 순서표. 자동 의존성 분석은 하지 않는다.
//   - 스테이지 순서: AddStage로 정한 순서 (보통 엔진이 정의)
//   - 스테이지 안: Add한 순서
//   - 스테이지 훅: 엔진이 스테이지 진입/종료 시 할 일 (예: EndPlay 종료 = 실제 삭제)
// 모듈은 자기 시스템을 알맞은 스테이지에 꽂기만 하고, 전체 순서는 LogStats로 확인한다.
// Run이 끝나면 이벤트 큐를 비운다 (이벤트 수명 = 한 스텝).
class HSchedule
{
public:
    struct HEntry
    {
        std::string Name;
        HSystemFn Fn;
        bool bEnabled = true;
        double LastMs = 0.0;
        double TotalMs = 0.0;
        uint64_t RunCount = 0;
    };

    using HHookFn = std::function<void(HWorld&)>;

    struct HHook
    {
        std::string Name;
        HHookFn Fn;
    };

    struct HStage
    {
        std::string Name;
        HHook OnEnter; // 스테이지의 첫 시스템 전에
        std::vector<HEntry> Systems;
        HHook OnExit;  // 스테이지의 마지막 시스템 후에
    };

    explicit HSchedule(std::string InName) : Name(std::move(InName)) {}

    // 스테이지 정의. After를 비우면 맨 뒤에, 주면 그 스테이지 바로 뒤에 넣는다.
    //   AddStage("Gameplay.Decide", "Update");
    HSchedule& AddStage(std::string StageName, const std::string& After = {});

    // 스테이지에 시스템 추가. 같은 스테이지 안에서는 추가한 순서대로 돈다.
    //   AddSystem("Gameplay.Decide", "Combat.Chase", ChaseSystem);
    // 없는 스테이지 이름이면 치명적 오류 (조용히 무시하지 않는다).
    HSchedule& AddSystem(const std::string& StageName, std::string SystemName, HSystemFn Fn);

    // 엔진 전용: 스테이지 진입/종료 훅. 로그에 이름이 보인다.
    HSchedule& SetStageHooks(const std::string& StageName, HHook OnEnter, HHook OnExit = {});

    void SetEnabled(const std::string& SystemName, bool bEnabled);

    // MainWorld: Extract 스케줄용 (나머지는 생략)
    void Run(HWorld& W, float Dt, const HWorld* MainWorld = nullptr);

    const std::string& GetName() const { return Name; }
    const std::vector<HStage>& Stages() const { return StageList; }
    uint64_t Tick() const { return TickCount; }
    double LastMs() const { return LastTotalMs; }

    // 실행 순서와 시스템별 평균 시간을 로그로 남긴다.
    void LogStats() const;

private:
    HStage* FindStage(const std::string& StageName);

    std::string Name;
    std::vector<HStage> StageList;
    uint64_t TickCount = 0;
    double LastTotalMs = 0.0;
};

} // namespace heed
