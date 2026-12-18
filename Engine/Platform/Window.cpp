#include "Platform/Window.h"

#include <windows.h>
#include <windowsx.h>

namespace heed
{

namespace
{
const wchar_t* kWindowClassName = L"HeedWindow";

LRESULT CALLBACK WindowProcThunk(HWND Hwnd, UINT Msg, WPARAM WParam, LPARAM LParam)
{
    if (Msg == WM_NCCREATE)
    {
        const CREATESTRUCTW* Cs = reinterpret_cast<const CREATESTRUCTW*>(LParam);
        SetWindowLongPtrW(Hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(Cs->lpCreateParams));

        return DefWindowProcW(Hwnd, Msg, WParam, LParam);
    }

    HWindow* Self = reinterpret_cast<HWindow*>(GetWindowLongPtrW(Hwnd, GWLP_USERDATA));
    if (Self && Self->HandleMessage(Msg, WParam, LParam))
    {
        return 0;
    }

    return DefWindowProcW(Hwnd, Msg, WParam, LParam);
}
} // namespace

HWindow::~HWindow()
{
    if (Hwnd)
    {
        DestroyWindow(static_cast<HWND>(Hwnd));
    }
}

bool HWindow::Create(const wchar_t* Title, uint32_t InClientWidth, uint32_t InClientHeight)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    const HINSTANCE Instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW Wc = {};
    Wc.cbSize = sizeof(Wc);
    Wc.style = CS_HREDRAW | CS_VREDRAW;
    Wc.lpfnWndProc = WindowProcThunk;
    Wc.hInstance = Instance;
    Wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    Wc.lpszClassName = kWindowClassName;
    RegisterClassExW(&Wc);

    const DWORD Style = WS_OVERLAPPEDWINDOW;
    RECT Rect = { 0, 0, static_cast<LONG>(InClientWidth), static_cast<LONG>(InClientHeight) };
    AdjustWindowRect(&Rect, Style, FALSE);

    ClientWidth = InClientWidth;
    ClientHeight = InClientHeight;

    const HWND Created = CreateWindowExW(0, kWindowClassName, Title, Style, CW_USEDEFAULT, CW_USEDEFAULT,
                                         Rect.right - Rect.left, Rect.bottom - Rect.top, nullptr, nullptr,
                                         Instance, this);
    if (!Created)
    {
        return false;
    }

    Hwnd = Created;
    ShowWindow(Created, SW_SHOW);

    return true;
}

bool HWindow::PumpMessages()
{
    MSG Msg;
    while (PeekMessageW(&Msg, nullptr, 0, 0, PM_REMOVE))
    {
        if (Msg.message == WM_QUIT)
        {
            bQuit = true;
        }

        TranslateMessage(&Msg);
        DispatchMessageW(&Msg);
    }

    return !bQuit;
}

void HWindow::SetTitle(const wchar_t* Title)
{
    SetWindowTextW(static_cast<HWND>(Hwnd), Title);
}

bool HWindow::ConsumeResized()
{
    const bool bWas = bResized;
    bResized = false;

    return bWas;
}

void HWindow::CursorPos(int& OutX, int& OutY)
{
    POINT P = {};
    GetCursorPos(&P);
    OutX = P.x;
    OutY = P.y;
}

void HWindow::SampleLook(float& OutDX, float& OutDY, int& OutCursorX, int& OutCursorY)
{
    CursorPos(OutCursorX, OutCursorY);
    OutDX = 0.0f;
    OutDY = 0.0f;
    if (bRightDown)
    {
        OutDX = static_cast<float>(OutCursorX - LookAnchorX);
        OutDY = static_cast<float>(OutCursorY - LookAnchorY);
    }

    LookAnchorX = OutCursorX;
    LookAnchorY = OutCursorY;
}

bool HWindow::HandleMessage(uint32_t Msg, uint64_t WParam, int64_t LParam)
{
    switch (Msg)
    {
    case WM_CLOSE:
        bQuit = true;
        return true;

    case WM_SIZE:
        ClientWidth = LOWORD(LParam);
        ClientHeight = HIWORD(LParam);
        bResized = true;
        return true;

    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if (WParam < 256)
        {
            Keys[WParam] = true;
        }
        return false;

    case WM_KEYUP:
    case WM_SYSKEYUP:
        if (WParam < 256)
        {
            Keys[WParam] = false;
        }
        return false;

    case WM_KILLFOCUS:
        for (bool& Key : Keys)
        {
            Key = false;
        }
        bRightDown = false;
        return false;

    case WM_RBUTTONDOWN:
    {
        bRightDown = true;
        POINT P = { GET_X_LPARAM(LParam), GET_Y_LPARAM(LParam) };
        ClientToScreen(static_cast<HWND>(Hwnd), &P);
        LookAnchorX = P.x;
        LookAnchorY = P.y;
        SetCapture(static_cast<HWND>(Hwnd));
        return true;
    }

    case WM_RBUTTONUP:
        bRightDown = false;
        ReleaseCapture();
        return true;

    default:
        return false;
    }
}

} // namespace heed
