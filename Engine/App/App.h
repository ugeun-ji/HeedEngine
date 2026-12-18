#pragma once

#include "Core/Schedule.h"
#include "Core/World.h"
#include "Platform/Window.h"
#include "Platform/Time.h"
#include "RHI/RHI.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace heed
{

struct HAppDesc
{
    const wchar_t* Title = L"HEED";
    uint32_t Width = 1600;
    uint32_t Height = 900;
    rhi::HBackend Api = rhi::HBackend::D3D12;
    bool bVSync = false;
    float FixedStep = 1.0f / 60.0f;
    uint32_t MaxFixedStepsPerFrame = 4; // 넘치면 밀린 시간은 버린다
    bool bQuitOnEscape = true;
    uint32_t RandomSeed = 0x9E3779B9u; // HWorld의 HRandom 리소스 시드

    // 렌더 스케줄(Prepare~Present)을 별도 스레드에서. false면 같은 코드를 메인 스레드에서 바로 돈다.
    // 명령줄 --single-thread 로도 끈다.
    bool bRenderThread = true;

    // 저지연 페이싱: 렌더 스레드가 끝날 즈음 시뮬레이션이 끝나도록 입력 샘플 시점을 늦춘다.
    // false면 메인이 먼저 달리고 Extract 앞에서 기다린다 (처리량 우선, 입력 -> 화면 지연이 대기만큼 늘어남).
    // 명령줄 --no-low-latency 로도 끈다.
    bool bLowLatency = true;

    uint32_t MaxFrameLatency = 1; // GPU 큐에 쌓아 둘 Present 수 (rhi::HDeviceDesc 참고)
};

// 엔진 범용 스테이지 (언리얼 TickGroup에 해당). Update / FixedUpdate 두 스케줄이 같은 이름을 쓴다.
// 엔진은 게임 개념을 모른다. 게임플레이 라이브러리는 자기 스테이지를 이 사이에 끼워 넣는다.
namespace stage
{
inline constexpr const char* First = "First";           // 엔진: 입력·시간 리소스 갱신
inline constexpr const char* BeginPlay = "BeginPlay";   // FixedUpdate 전용. W.Spawned(): 새로 생긴 엔티티 초기화
inline constexpr const char* PreUpdate = "PreUpdate";   // 프레임 준비 (상태 리셋, 외부 입력 반영)
inline constexpr const char* Update = "Update";         // 일반 로직 (기본 위치)
inline constexpr const char* PostUpdate = "PostUpdate"; // 로직 결과 정리 (카메라 추적, 트랜스폼 전파)
inline constexpr const char* EndPlay = "EndPlay";       // FixedUpdate 전용. W.Despawning(): 삭제 직전 (컴포넌트 접근 가능)
inline constexpr const char* Last = "Last";             // 진단, 통계

// Extract 스케줄 전용. 메인 스레드. Ctx.MainWorld(읽기 전용 게임 월드) -> Ctx.W(렌더 월드)로 복사.
inline constexpr const char* Extract = "Extract";

// Render 스케줄 전용 (First, Last도 공통으로 있음). 렌더 스레드. 렌더 월드만 본다.
inline constexpr const char* Prepare = "Prepare";     // 렌더 데이터 -> GPU 버퍼 업로드, late latch 보정
inline constexpr const char* BeginPass = "BeginPass"; // 엔진: 메인 렌더 패스 시작 (클리어)
inline constexpr const char* MainPass = "MainPass";   // 드로우 콜 기록
inline constexpr const char* EndPass = "EndPass";     // 엔진: 메인 렌더 패스 종료
} // namespace stage

// 월드 두 개:
//   메인 월드   : 게임 상태. 메인 스레드만 만진다 (Update, FixedUpdate, Extract에서 읽기).
//   렌더 월드   : 렌더 데이터와 GPU 리소스 핸들. Extract가 쓰고, 렌더 스레드가 읽는다.
// 두 월드가 만나는 곳은 Extract 하나뿐이고, 그동안 렌더 스레드는 쉬고 있다 (동기화 지점 1개).
//
// 한 프레임 (메인 스레드):
//   1. 창 메시지 처리
//   2. [저지연] 렌더 스레드가 끝날 즈음까지 기다림 (입력을 최대한 늦게 샘플)
//   3. Update 스케줄 (가변 Dt). First에서 엔진이 HInputState/HFrameTime/HViewSize 갱신
//   4. FixedUpdate 스케줄 (고정 Dt로 0~N회: 게임 시뮬레이션, 엔티티 BeginPlay/EndPlay)
//   5. 렌더 스레드가 이전 프레임을 끝낼 때까지 대기 (메시지는 계속 처리)
//   6. Extract 스케줄: 메인 월드(읽기) -> 렌더 월드
//   7. 렌더 스레드 시작 신호 -> 1로
// 렌더 스레드:
//   Resize -> BeginFrame(GPU 큐 대기) -> 입력 late latch -> Render 스케줄 -> EndFrame(Present)

class HApp
{
public:
    HApp() = default;
    ~HApp();
    HApp(const HApp&) = delete;
    HApp& operator=(const HApp&) = delete;

    bool Init(const HAppDesc& Desc);

    // 창이 닫히거나 --frames N / --seconds N / --steps N에 도달할 때까지 돈다. 프로세스 종료 코드를 돌려준다.
    int Run();

    // Run 안(렌더 스레드가 디바이스를 쓸 수 있는 동안)이면 true. 디바이스 리소스 생성 가능 여부 판단용.
    bool IsRunning() const { return bRunning; }

    HWorld& GetWorld() { return W; }
    HWorld& GetRenderWorld() { return RW; }
    rhi::HDevice& GetDevice() { return *Device; }
    HSchedule& Update() { return UpdateSchedule; }
    HSchedule& FixedUpdate() { return FixedSchedule; }
    HSchedule& Extract() { return ExtractSchedule; }
    HSchedule& Render() { return RenderSchedule; }

    // 모듈 = 컴포넌트/리소스/시스템을 한 묶음으로 등록하는 함수.
    // 같은 이름은 한 번만 빌드된다. Build가 false면 실패.
    // 모듈 빌드는 Run 전(렌더 스레드 시작 전)이라 디바이스 리소스를 만들어도 된다.
    using HModuleFn = std::function<bool(HApp&)>;
    bool AddModule(const std::string& Name, const HModuleFn& Build);
    bool HasModule(const std::string& Name) const;

    // 렌더 스레드 종료와 GPU 유휴 후, 디바이스 파괴 전에 등록 역순으로 호출된다.
    void AddShutdown(std::function<void(HApp&)> Fn) { ShutdownFns.push_back(std::move(Fn)); }

private:
    void InputSystem(HSystemContext& Ctx);
    void UpdateTitle(double Now);

    // 렌더 스레드
    void StartRenderThread();
    void StopRenderThread();
    void RenderThreadMain();
    void RenderFrame();
    void KickRender(float Dt);

    // 렌더 스레드가 쉴 때까지(또는 Deadline 초까지, 음수면 무한) 창 메시지를 처리하며 기다린다.
    // 렌더 스레드의 Present/ResizeBuffers가 창 스레드에 메시지를 보낼 수 있어서, 막힌 채로 기다리면 교착된다.
    void WaitRenderIdle(double Deadline = -1.0);

    double FrameNow = 0.0;
    bool bRunning = false;

    HAppDesc Desc;
    HWindow Win;
    HTimer Clock;
    std::unique_ptr<rhi::HDevice> Device;
    HWorld W;  // 메인 (게임)
    HWorld RW; // 렌더
    HSchedule UpdateSchedule{ "Update" };
    HSchedule FixedSchedule{ "FixedUpdate" };
    HSchedule ExtractSchedule{ "Extract" };
    HSchedule RenderSchedule{ "Render" };
    std::vector<std::function<void(HApp&)>> ShutdownFns;
    std::vector<std::string> Modules;

    // 메인 -> 렌더 전달 (렌더 스레드가 쉬는 동안에만 메인이 쓴다)
    std::thread RenderThread;
    std::mutex RenderMutex;
    std::condition_variable RenderCv;
    bool bRenderKick = false;
    bool bRenderQuit = false;
    std::atomic<bool> bRenderBusy{ false };
    void* RenderDoneEvent = nullptr; // HANDLE
    void* PacingTimer = nullptr;     // HANDLE (고해상도 waitable timer)
    float RenderDt = 0.0f;
    bool bResizePending = false;
    uint32_t ResizeWidth = 0;
    uint32_t ResizeHeight = 0;

    // 페이싱 추정치 (지수 이동 평균)
    std::atomic<double> RenderStartSec{ 0.0 }; // 렌더 스레드가 쓰고 메인이 읽는다
    std::atomic<double> RenderAvgMs{ 0.0 };
    double MainAvgMs = 0.0; // 입력 샘플 ~ Extract 끝 (대기 제외)

    uint64_t MaxFrames = 0;
    double MaxSeconds = 0.0;
    uint64_t MaxSteps = 0;
    uint64_t FrameCount = 0;
    std::atomic<uint64_t> RenderedFrames{ 0 };
    double RenderTotalMs = 0.0; // 렌더 스레드만 쓴다 (종료 후 읽음)

    double StatStart = 0.0;
    uint32_t StatFrames = 0;
    double StatFixedMs = 0.0;
    uint32_t StatFixedSteps = 0;
    double StatWaitMs = 0.0;
};


} // namespace heed
