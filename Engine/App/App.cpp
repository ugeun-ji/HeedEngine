#include "App/App.h"

#include "App/AppResources.h"
#include "Core/Log.h"
#include "Core/Random.h"
#include "Scene/Transform.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>

namespace heed
{

namespace
{
// 지수 이동 평균 (페이싱 추정용)
double Ema(double Avg, double Sample)
{
    return Avg <= 0.0 ? Sample : Avg + (Sample - Avg) * 0.1;
}
} // namespace

HApp::~HApp()
{
    StopRenderThread();

    if (RenderDoneEvent)
    {
        CloseHandle(static_cast<HANDLE>(RenderDoneEvent));
    }

    if (PacingTimer)
    {
        CloseHandle(static_cast<HANDLE>(PacingTimer));
    }

    LogShutdown();
}

bool HApp::Init(const HAppDesc& InDesc)
{
    Desc = InDesc;
    LogInit("Heed.log");

    const wchar_t* CommandLine = GetCommandLineW();

    // --frames N : N 프레임 후 자동 종료 (검증용)
    if (const wchar_t* Arg = wcsstr(CommandLine, L"--frames"))
    {
        MaxFrames = static_cast<uint64_t>(_wtoi64(Arg + 8));
    }

    // --seconds N : N초 후 자동 종료 (프레임 속도와 무관한 검증용)
    if (const wchar_t* Arg = wcsstr(CommandLine, L"--seconds"))
    {
        MaxSeconds = _wtof(Arg + 9);
    }

    // --steps N : 고정 스텝 N회 정확히 돌고 종료 (결정성 비교용)
    if (const wchar_t* Arg = wcsstr(CommandLine, L"--steps"))
    {
        MaxSteps = static_cast<uint64_t>(_wtoi64(Arg + 7));
    }

    if (wcsstr(CommandLine, L"--single-thread"))
    {
        Desc.bRenderThread = false;
    }

    if (wcsstr(CommandLine, L"--no-low-latency"))
    {
        Desc.bLowLatency = false;
    }

    Log("render thread %s, low latency %s, max frame latency %u", Desc.bRenderThread ? "on" : "off",
        Desc.bLowLatency ? "on" : "off", Desc.MaxFrameLatency);

    if (!Win.Create(Desc.Title, Desc.Width, Desc.Height))
    {
        Log("window creation failed");
        return false;
    }

    rhi::HDeviceDesc DevDesc;
    DevDesc.NativeWindow = Win.NativeHandle();
    DevDesc.Width = Win.Width();
    DevDesc.Height = Win.Height();
#ifdef _DEBUG
    DevDesc.bDebug = true;
#endif
    DevDesc.bVSync = Desc.bVSync;
    DevDesc.MaxFrameLatency = Desc.MaxFrameLatency;

    Device = rhi::CreateDevice(Desc.Api, DevDesc);
    if (!Device)
    {
        Log("device creation failed");
        return false;
    }

    RenderDoneEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    PacingTimer = CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!PacingTimer)
    {
        PacingTimer = CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS);
    }

    // 메인 월드
    W.SetResource<HInputState>();
    W.SetResource<HFrameTime>();
    W.SetResource<HViewSize>({ Win.Width(), Win.Height() });
    W.SetResource<HRandom>({ Desc.RandomSeed });
    W.SetResource<HFixedTime>({ Desc.FixedStep, 0.0f, 0 });

    // 렌더 월드
    RW.SetResource<HFrameTime>();
    RW.SetResource<HFixedTime>({ Desc.FixedStep, 0.0f, 0 });
    RW.SetResource<HViewSize>({ Win.Width(), Win.Height() });
    RW.SetResource<HRenderFrame>();
    RW.SetResource<HMainPassSettings>();
    RW.SetResource<HLateInput>();

    UpdateSchedule.AddStage(stage::First)
        .AddStage(stage::PreUpdate)
        .AddStage(stage::Update)
        .AddStage(stage::PostUpdate)
        .AddStage(stage::Last);

    // 엔티티 수명주기는 시뮬레이션(FixedUpdate) 한 곳에서만 처리한다.
    // Update에서 Create/Destroy해도 다음 고정 스텝의 BeginPlay/EndPlay로 넘어온다.
    FixedSchedule.AddStage(stage::First)
        .AddStage(stage::BeginPlay)
        .AddStage(stage::PreUpdate)
        .AddStage(stage::Update)
        .AddStage(stage::PostUpdate)
        .AddStage(stage::EndPlay)
        .AddStage(stage::Last);

    FixedSchedule.SetStageHooks(stage::BeginPlay,
                                { "Engine.CollectSpawned", [](HWorld& InW) { InW.BeginSpawnedPhase(); } });
    FixedSchedule.SetStageHooks(stage::EndPlay,
                                { "Engine.CollectDespawning", [](HWorld& InW) { InW.BeginDespawnPhase(); } },
                                { "Engine.RemoveDespawned", [](HWorld& InW) { InW.EndDespawnPhase(); } });

    // 렌더 보간용 직전 위치 (HTransform을 가진 모든 엔티티)
    FixedSchedule.AddSystem(stage::First, "Engine.SnapshotPrevious", [](HSystemContext& Ctx)
    {
        Ctx.W.Each<HPreviousTransform, HTransform>([](HEntity, HPreviousTransform& P, HTransform& Tr)
        {
            P.Pos = Tr.Pos;
        });
    });
    FixedSchedule.AddSystem(stage::BeginPlay, "Engine.InitPrevious", [](HSystemContext& Ctx)
    {
        HWorld& InW = Ctx.W;
        InW.EachIn<HTransform>(InW.Spawned(), [&](HEntity E, HTransform& Tr)
        {
            InW.Add<HPreviousTransform>(E, { Tr.Pos });
        });
    });

    ExtractSchedule.AddStage(stage::Extract);

    RenderSchedule.AddStage(stage::First)
        .AddStage(stage::Prepare)
        .AddStage(stage::BeginPass)
        .AddStage(stage::MainPass)
        .AddStage(stage::EndPass)
        .AddStage(stage::Last);

    // 엔진 자신의 일도 스테이지에 올린다 (로그에 순서가 보이게).
    UpdateSchedule.AddSystem(stage::First, "Engine.Input", [this](HSystemContext& Ctx) { InputSystem(Ctx); });

    ExtractSchedule.AddSystem(stage::Extract, "Engine.ExtractFrame", [](HSystemContext& Ctx)
    {
        const HWorld& Main = *Ctx.MainWorld;
        Ctx.W.Resource<HFrameTime>() = Main.Resource<HFrameTime>();
        Ctx.W.Resource<HFixedTime>() = Main.Resource<HFixedTime>();
        Ctx.W.Resource<HViewSize>() = Main.Resource<HViewSize>();

        const HInputState& Input = Main.Resource<HInputState>();
        HLateInput& Late = Ctx.W.Resource<HLateInput>();
        Late = {};
        Late.bLookActive = Input.bLookActive;
        Late.SampleCursorX = Input.CursorX;
        Late.SampleCursorY = Input.CursorY;
    });

    RenderSchedule.AddSystem(stage::BeginPass, "Engine.BeginMainPass", [](HSystemContext& Ctx)
    {
        const HRenderFrame& Frame = Ctx.W.Resource<HRenderFrame>();
        const HMainPassSettings& Settings = Ctx.W.Resource<HMainPassSettings>();

        rhi::HRenderPassDesc Pass;
        for (int I = 0; I < 4; ++I)
        {
            Pass.ClearColor[I] = Settings.ClearColor[I];
        }

        Frame.Cmd->BeginRenderPass(Pass);
    });

    RenderSchedule.AddSystem(stage::EndPass, "Engine.EndMainPass", [](HSystemContext& Ctx)
    {
        Ctx.W.Resource<HRenderFrame>().Cmd->EndRenderPass();
    });

    return true;
}

bool HApp::HasModule(const std::string& Name) const
{
    return std::find(Modules.begin(), Modules.end(), Name) != Modules.end();
}

bool HApp::AddModule(const std::string& Name, const HModuleFn& Build)
{
    if (HasModule(Name))
    {
        return true;
    }

    Modules.push_back(Name);
    if (!Build(*this))
    {
        Log("module '%s' failed to build", Name.c_str());
        return false;
    }

    Log("module '%s'", Name.c_str());

    return true;
}

void HApp::InputSystem(HSystemContext& Ctx)
{
    HInputState& Input = Ctx.W.Resource<HInputState>();
    for (int Key = 0; Key < 256; ++Key)
    {
        Input.Keys[Key] = Win.IsKeyDown(Key);
    }

    Input.bLookActive = Win.IsLookActive();
    Win.SampleLook(Input.MouseDX, Input.MouseDY, Input.CursorX, Input.CursorY);

    HFrameTime& Time = Ctx.W.Resource<HFrameTime>();
    Time.Seconds = FrameNow;
    Time.Dt = Ctx.Dt;
    Time.Frame = FrameCount;

    Ctx.W.Resource<HViewSize>() = { Win.Width(), Win.Height() };
}

// ---------------------------------------------------------------------------------------------------------------------
// 렌더 스레드

void HApp::StartRenderThread()
{
    if (!Desc.bRenderThread || RenderThread.joinable())
    {
        return;
    }

    RenderThread = std::thread([this] { RenderThreadMain(); });
}

void HApp::StopRenderThread()
{
    if (!RenderThread.joinable())
    {
        return;
    }

    WaitRenderIdle();
    {
        std::lock_guard<std::mutex> Lock(RenderMutex);
        bRenderQuit = true;
    }

    RenderCv.notify_one();
    RenderThread.join();
}

void HApp::RenderThreadMain()
{
    SetThreadDescription(GetCurrentThread(), L"HEED Render");

    for (;;)
    {
        {
            std::unique_lock<std::mutex> Lock(RenderMutex);
            RenderCv.wait(Lock, [this] { return bRenderKick || bRenderQuit; });
            if (!bRenderKick)
            {
                return;
            }

            bRenderKick = false;
        }

        RenderFrame();

        bRenderBusy.store(false, std::memory_order_release);
        SetEvent(static_cast<HANDLE>(RenderDoneEvent));
    }
}

// 렌더 월드만 만진다 (메인 월드 접근 금지).
void HApp::RenderFrame()
{
    const double Start = RenderStartSec.load(); // 킥 시점 (메인이 기록). 렌더 시간 = 킥 ~ Present 끝

    if (bResizePending)
    {
        Device->Resize(ResizeWidth, ResizeHeight);
        bResizePending = false;
    }

    rhi::HCommandList* Cmd = Device->BeginFrame();
    if (!Cmd)
    {
        Sleep(16); // 최소화 등
        return;
    }

    // late latch: GPU 큐 대기가 끝난 지금 시점의 커서까지 반영
    HLateInput& Late = RW.Resource<HLateInput>();
    if (Late.bLookActive)
    {
        int CursorX = 0;
        int CursorY = 0;
        HWindow::CursorPos(CursorX, CursorY);
        Late.MouseDX = static_cast<float>(CursorX - Late.SampleCursorX);
        Late.MouseDY = static_cast<float>(CursorY - Late.SampleCursorY);
    }

    HRenderFrame& Frame = RW.Resource<HRenderFrame>();
    Frame = { Device.get(), Cmd, Device->FrameIndex() };
    RenderSchedule.Run(RW, RenderDt);
    Frame.Cmd = nullptr;

    Device->EndFrame();

    RenderedFrames.fetch_add(1);
    const double Ms = (Clock.Seconds() - Start) * 1000.0;
    RenderTotalMs += Ms;
    RenderAvgMs.store(Ema(RenderAvgMs.load(), Ms));
}

void HApp::KickRender(float Dt)
{
    RenderDt = Dt;

    // 메인이 기록해야 페이싱이 이번 프레임 값을 본다 (렌더 스레드가 깨어나기 전에 다음 루프가 읽으므로)
    RenderStartSec.store(Clock.Seconds());

    if (!RenderThread.joinable())
    {
        RenderFrame();
        return;
    }

    bRenderBusy.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> Lock(RenderMutex);
        bRenderKick = true;
    }

    RenderCv.notify_one();
}

void HApp::WaitRenderIdle(double Deadline)
{
    while (bRenderBusy.load(std::memory_order_acquire))
    {
        HANDLE Handles[2] = { static_cast<HANDLE>(RenderDoneEvent), static_cast<HANDLE>(PacingTimer) };
        DWORD Count = 1;
        if (Deadline >= 0.0)
        {
            const double Remaining = Deadline - Clock.Seconds();
            if (Remaining <= 0.0)
            {
                return;
            }

            LARGE_INTEGER Due;
            Due.QuadPart = -static_cast<LONGLONG>(Remaining * 1.0e7); // 100ns 단위, 음수 = 상대 시간
            SetWaitableTimerEx(Handles[1], &Due, 0, nullptr, nullptr, nullptr, 0);
            Count = 2;
        }

        MsgWaitForMultipleObjects(Count, Handles, FALSE, INFINITE, QS_ALLINPUT);
        Win.PumpMessages();
    }
}

// ---------------------------------------------------------------------------------------------------------------------

int HApp::Run()
{
    Clock = HTimer(); // 시간은 Run 시작부터 (초기화 시간 제외)
    double PrevTime = Clock.Seconds();
    double Accumulator = 0.0;
    double TotalFixedMs = 0.0;
    uint64_t TotalFixedSteps = 0;
    double TotalPacingMs = 0.0; // 입력 샘플 전 대기 (지연에 안 들어감)
    double TotalSyncMs = 0.0;   // 입력 샘플 후 대기 (그대로 입력 -> 화면 지연)
    StatStart = PrevTime;
    bool bResizeRequested = false;

    bRunning = true;
    StartRenderThread();

    while (Win.PumpMessages())
    {
        if (Desc.bQuitOnEscape && Win.IsKeyDown(VK_ESCAPE))
        {
            break;
        }

        // 저지연 페이싱: (렌더 스레드 예상 종료 - 메인 작업 시간)까지 기다렸다가 입력을 샘플한다.
        // 그러면 시뮬레이션이 끝날 때 렌더 스레드도 막 비어서, 입력 샘플 뒤의 대기가 거의 없다.
        if (Desc.bLowLatency && RenderThread.joinable())
        {
            const double PacingStart = Clock.Seconds();
            const double Deadline = RenderStartSec.load() + (RenderAvgMs.load() - MainAvgMs) / 1000.0;
            WaitRenderIdle(std::max(Deadline, 0.0)); // 음수는 "무한 대기"라서 0으로

            const double Waited = (Clock.Seconds() - PacingStart) * 1000.0;
            StatWaitMs += Waited;
            TotalPacingMs += Waited;
        }

        const double Now = Clock.Seconds();
        const double FrameDt = std::min(Now - PrevTime, 0.25);
        PrevTime = Now;

        if (Win.ConsumeResized())
        {
            bResizeRequested = true; // 렌더 스레드에 넘기는 건 렌더 스레드가 쉴 때 (아래 동기화 지점 뒤)
        }

        FrameNow = Now;
        UpdateSchedule.Run(W, static_cast<float>(FrameDt));

        Accumulator += FrameDt;
        uint32_t Steps = 0;
        while (Accumulator >= Desc.FixedStep && Steps < Desc.MaxFixedStepsPerFrame &&
               (!MaxSteps || TotalFixedSteps + Steps < MaxSteps))
        {
            FixedSchedule.Run(W, Desc.FixedStep);
            Accumulator -= Desc.FixedStep;
            StatFixedMs += FixedSchedule.LastMs();
            TotalFixedMs += FixedSchedule.LastMs();
            ++Steps;
        }

        if (Steps == Desc.MaxFixedStepsPerFrame)
        {
            Accumulator = 0.0;
        }

        StatFixedSteps += Steps;
        TotalFixedSteps += Steps;

        HFixedTime& Fixed = W.Resource<HFixedTime>();
        Fixed.Alpha = static_cast<float>(std::clamp(Accumulator / Desc.FixedStep, 0.0, 1.0));
        Fixed.Steps = TotalFixedSteps;

        // 동기화 지점: 렌더 스레드가 렌더 월드를 다 쓸 때까지
        const double SyncStart = Clock.Seconds();
        WaitRenderIdle();
        const double SyncEnd = Clock.Seconds();
        StatWaitMs += (SyncEnd - SyncStart) * 1000.0;
        TotalSyncMs += (SyncEnd - SyncStart) * 1000.0;

        if (bResizeRequested)
        {
            bResizePending = true;
            ResizeWidth = Win.Width();
            ResizeHeight = Win.Height();
            bResizeRequested = false;
        }

        ExtractSchedule.Run(RW, static_cast<float>(FrameDt), &W);

        const double ExtractEnd = Clock.Seconds();
        MainAvgMs = Ema(MainAvgMs, ((SyncStart - Now) + (ExtractEnd - SyncEnd)) * 1000.0);

        KickRender(static_cast<float>(FrameDt));

        ++FrameCount;
        ++StatFrames;
        UpdateTitle(Now);

        if ((MaxFrames && FrameCount >= MaxFrames) || (MaxSeconds > 0.0 && Now >= MaxSeconds) ||
            (MaxSteps && TotalFixedSteps >= MaxSteps))
        {
            break;
        }
    }

    StopRenderThread();
    bRunning = false;

    const double TotalSeconds = Clock.Seconds();
    Log("frames %llu (rendered %llu) in %.2f s (%.1f fps), fixed steps %llu (%.3f ms/step), entities %u",
        static_cast<unsigned long long>(FrameCount), static_cast<unsigned long long>(RenderedFrames.load()),
        TotalSeconds, FrameCount / std::max(TotalSeconds, 0.001), static_cast<unsigned long long>(TotalFixedSteps),
        TotalFixedSteps ? TotalFixedMs / TotalFixedSteps : 0.0, W.AliveCount());
    const uint64_t Rendered = RenderedFrames.load();
    const double Frames = static_cast<double>(std::max<uint64_t>(FrameCount, 1));
    Log("main %.3f ms/frame (input..extract, recent), render %.3f ms/frame (avg), "
        "main wait before input %.3f ms/frame, after input %.3f ms/frame",
        MainAvgMs, Rendered ? RenderTotalMs / static_cast<double>(Rendered) : 0.0, TotalPacingMs / Frames,
        TotalSyncMs / Frames);
    UpdateSchedule.LogStats();
    FixedSchedule.LogStats();
    ExtractSchedule.LogStats();
    RenderSchedule.LogStats();

    Device->WaitIdle();
    for (auto It = ShutdownFns.rbegin(); It != ShutdownFns.rend(); ++It)
    {
        (*It)(*this);
    }

    Device.reset();
    Log("shutdown ok");

    return 0;
}

void HApp::UpdateTitle(double Now)
{
    if (Now - StatStart < 0.5)
    {
        return;
    }

    const double Elapsed = Now - StatStart;
    const char* Mode = RenderThread.joinable() ? (Desc.bLowLatency ? "low-latency" : "pipelined") : "off";
    wchar_t Title[320];
    swprintf_s(Title,
               L"%s | %hs | %hs | %.0f fps (%.2f ms) | main %.2f, render %.2f, wait %.2f ms | fixed %.2f ms/step | "
               L"entities %u | RT %hs",
               Desc.Title, Device->BackendName(), Device->AdapterName(), StatFrames / Elapsed,
               Elapsed * 1000.0 / StatFrames, MainAvgMs, RenderAvgMs.load(), StatWaitMs / StatFrames,
               StatFixedSteps ? StatFixedMs / StatFixedSteps : 0.0, W.AliveCount(), Mode);
    Win.SetTitle(Title);

    StatStart = Now;
    StatFrames = 0;
    StatFixedMs = 0.0;
    StatFixedSteps = 0;
    StatWaitMs = 0.0;
}

} // namespace heed
