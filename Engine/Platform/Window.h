#pragma once

#include <cstdint>

namespace heed
{

class HWindow
{
public:
    HWindow() = default;
    ~HWindow();
    HWindow(const HWindow&) = delete;
    HWindow& operator=(const HWindow&) = delete;

    bool Create(const wchar_t* Title, uint32_t ClientWidth, uint32_t ClientHeight);

    // 메시지를 처리한다. 창이 닫히면 false.
    bool PumpMessages();

    void* NativeHandle() const { return Hwnd; }
    uint32_t Width() const { return ClientWidth; }
    uint32_t Height() const { return ClientHeight; }
    void SetTitle(const wchar_t* Title);

    // 크기가 바뀌었으면 true를 한 번 돌려주고 내린다.
    bool ConsumeResized();

    bool IsKeyDown(int VirtualKey) const { return VirtualKey >= 0 && VirtualKey < 256 && Keys[VirtualKey]; }
    bool IsLookActive() const { return bRightDown; }

    // 시점 회전 입력 샘플: 지난 샘플 이후 커서 이동량(우클릭 중일 때만)과 지금 커서 위치(화면 좌표).
    // 메시지가 아니라 OS 커서 위치를 직접 읽으므로, 렌더 스레드도 같은 기준으로 늦게 읽을 수 있다.
    void SampleLook(float& OutDX, float& OutDY, int& OutCursorX, int& OutCursorY);

    // 아무 스레드에서나 호출 가능
    static void CursorPos(int& OutX, int& OutY);

    // Win32 메시지 처리. 처리했으면 true.
    bool HandleMessage(uint32_t Msg, uint64_t WParam, int64_t LParam);

private:
    void* Hwnd = nullptr;
    uint32_t ClientWidth = 0;
    uint32_t ClientHeight = 0;
    bool bQuit = false;
    bool bResized = false;

    bool Keys[256] = {};
    bool bRightDown = false;
    int LookAnchorX = 0; // 마지막 샘플 시점 커서 (화면 좌표)
    int LookAnchorY = 0;
};

} // namespace heed
