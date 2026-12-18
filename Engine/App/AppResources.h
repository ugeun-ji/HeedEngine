#pragma once

#include "RHI/RHI.h"

#include <cstdint>

namespace heed
{

// HApp이 매 프레임 리소스로 채워 주는 값들. 시스템은 HWindow를 직접 보지 않고 이것만 읽는다.
// 메인 월드: HInputState, HFrameTime, HFixedTime, HViewSize
// 렌더 월드: HFrameTime, HFixedTime, HViewSize(Extract에서 복사), HRenderFrame, HMainPassSettings, HLateInput

struct HInputState
{
    bool Keys[256] = {};
    float MouseDX = 0.0f;
    float MouseDY = 0.0f;
    bool bLookActive = false; // 우클릭 드래그 중
    int CursorX = 0; // 샘플 시점 OS 커서 (화면 좌표). 렌더 스레드 late latch 기준점
    int CursorY = 0;

    bool IsKeyDown(int VirtualKey) const { return VirtualKey >= 0 && VirtualKey < 256 && Keys[VirtualKey]; }
};

struct HFrameTime
{
    double Seconds = 0.0; // 앱 시작 후 경과
    float Dt = 0.0f;      // 이번 프레임 (가변)
    uint64_t Frame = 0;
};

// 고정 스텝 상태. Alpha는 FixedUpdate 루프가 끝난 뒤 갱신되어 Render 스케줄에서 읽는다.
// 렌더 보간: 화면 위치 = Lerp(직전 스텝 상태, 현재 스텝 상태, Alpha)
struct HFixedTime
{
    float Step = 1.0f / 60.0f;
    float Alpha = 0.0f;  // 마지막 고정 스텝 이후 흐른 시간 / Step (0~1)
    uint64_t Steps = 0;  // 누적 고정 스텝 수
};

struct HViewSize
{
    uint32_t Width = 0;
    uint32_t Height = 0;

    float Aspect() const { return Height ? static_cast<float>(Width) / static_cast<float>(Height) : 1.0f; }
};

// 렌더 월드. Render 스케줄이 도는 동안에만 유효. 그 밖에서는 Cmd == nullptr.
struct HRenderFrame
{
    rhi::HDevice* Device = nullptr;
    rhi::HCommandList* Cmd = nullptr;
    uint32_t FrameIndex = 0; // 프레임별 동적 버퍼 선택용
};

// 렌더 월드. 엔진 메인 패스 설정 (BeginPass에서 사용)
struct HMainPassSettings
{
    float ClearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
};

// 렌더 월드. 입력 late latch: 메인 스레드가 입력을 샘플한 뒤 커서가 더 움직인 양.
// Extract에서 기준점(Sample*)이 들어오고, 렌더 스레드가 BeginFrame 직후(GPU 대기 뒤) MouseDX/DY를 채운다.
// 시점 회전처럼 시뮬레이션과 무관한 것만 이걸로 보정한다. 메인 월드의 다음 입력 샘플에 같은 이동이 다시
// 들어가므로 누적되지 않는다.
struct HLateInput
{
    bool bLookActive = false;
    int SampleCursorX = 0;
    int SampleCursorY = 0;
    float MouseDX = 0.0f;
    float MouseDY = 0.0f;
};

} // namespace heed
