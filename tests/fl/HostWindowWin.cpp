#include "HostWindow.h"
#include <windows.h>
#include <psapi.h>

namespace window {

bool available() { return true; }

void start()
{
    WNDCLASSW c {};
    c.lpfnWndProc = DefWindowProcW;
    c.hInstance = GetModuleHandleW (nullptr);
    c.lpszClassName = L"StandInHost";
    RegisterClassW (&c);
}

void pump (double seconds)
{
    const auto end = GetTickCount64() + static_cast<ULONGLONG> (seconds * 1000);
    do
    {
        MSG m;
        while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage (&m); DispatchMessageW (&m); }
        Sleep (2);
    } while (GetTickCount64() < end);
}

// As FL does it: a window of its own, with a panel in it that the plugin gets as its parent.
void* openFrame (int width, int height)
{
    const auto instance = GetModuleHandleW (nullptr);
    const HWND outer = CreateWindowExW (0, L"StandInHost", L"FL", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 20, 20, width + 20, height + 40, nullptr, nullptr, instance, nullptr);
    return CreateWindowExW (0, L"StandInHost", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 10, 30, width, height, outer, nullptr, instance, nullptr);
}

void fitFrame (void* frame, Size s)
{
    const auto w = static_cast<HWND> (frame);
    SetWindowPos (GetParent (w), nullptr, 0, 0, s.width + 20, s.height + 40, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetWindowPos (w, nullptr, 0, 0, s.width, s.height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void closeFrame (void* frame) { DestroyWindow (GetParent (static_cast<HWND> (frame))); }

int childrenOf (void* frame)
{
    int n = 0;
    EnumChildWindows (static_cast<HWND> (frame), [] (HWND, LPARAM count) -> BOOL { ++*reinterpret_cast<int*> (count); return TRUE; }, reinterpret_cast<LPARAM> (&n));
    return n;
}

bool isInside (void* child, void* frame) { return IsWindow (static_cast<HWND> (child)) && GetParent (static_cast<HWND> (child)) == static_cast<HWND> (frame); }

Size sizeOf (void* child)
{
    RECT r {};
    GetClientRect (static_cast<HWND> (child), &r);
    return { r.right, r.bottom };
}

void positionOf (void* child, void* frame, int& x, int& y)
{
    POINT p {};
    MapWindowPoints (static_cast<HWND> (child), static_cast<HWND> (frame), &p, 1);
    x = p.x;
    y = p.y;
}

void mouse (void* child, Mouse kind, int x, int y)
{
    const auto w = static_cast<HWND> (child);
    const LPARAM at = MAKELPARAM (x, y);
    switch (kind)
    {
        case Mouse::Down:      SendMessageW (w, WM_LBUTTONDOWN, MK_LBUTTON, at); break;
        case Mouse::Drag:      SendMessageW (w, WM_MOUSEMOVE, MK_LBUTTON, at); break;
        case Mouse::Up:        SendMessageW (w, WM_LBUTTONUP, 0, at); break;
        case Mouse::RightDown: SendMessageW (w, WM_RBUTTONDOWN, MK_RBUTTON, at); break;
        case Mouse::RightUp:   SendMessageW (w, WM_RBUTTONUP, 0, at); break;
    }
}

std::vector<std::uint32_t> picture (void* child, int& width)
{
    // From the screen, not from the window: a Direct2D window has nothing in its device context.
    const auto size = sizeOf (child);
    POINT p {};
    ClientToScreen (static_cast<HWND> (child), &p);
    const HDC screen = GetDC (nullptr), memory = CreateCompatibleDC (screen);
    BITMAPINFO info {};
    info.bmiHeader = { sizeof info.bmiHeader, size.width, -size.height, 1, 32, BI_RGB, 0, 0, 0, 0, 0 };
    void* bits = nullptr;
    const HBITMAP bitmap = CreateDIBSection (memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    const auto old = SelectObject (memory, bitmap);
    BitBlt (memory, 0, 0, size.width, size.height, screen, p.x, p.y, SRCCOPY);
    GdiFlush();
    std::vector<std::uint32_t> out (static_cast<const std::uint32_t*> (bits), static_cast<const std::uint32_t*> (bits) + size.width * size.height);
    for (auto& v : out) v &= 0xffffff;
    SelectObject (memory, old);
    DeleteObject (bitmap);
    DeleteDC (memory);
    ReleaseDC (nullptr, screen);
    width = size.width;
    return out;
}

void turn (const std::function<void()>& f) { f(); }
void explainMemory() {}

void giveKeys (void* frame) { SetFocus (GetParent (static_cast<HWND> (frame))); }
bool hasKeys (void* frame) { return GetFocus() == GetParent (static_cast<HWND> (frame)); }

int handles()
{
    DWORD kernel = 0;
    GetProcessHandleCount (GetCurrentProcess(), &kernel);
    return static_cast<int> (GetGuiResources (GetCurrentProcess(), GR_GDIOBJECTS) + GetGuiResources (GetCurrentProcess(), GR_USEROBJECTS) + kernel);
}

// What is in use, block by block. The process's own total counts what the heap keeps for later too, and swings by
// tens of megabytes while large buffers come and go.
std::size_t memory()
{
    std::size_t all = 0;
    const HANDLE heap = GetProcessHeap();
    if (! HeapLock (heap)) return 0;
    PROCESS_HEAP_ENTRY e {};
    while (HeapWalk (heap, &e))
        if ((e.wFlags & PROCESS_HEAP_ENTRY_BUSY) != 0) all += e.cbData;
    HeapUnlock (heap);
    return all;
}

} // namespace window
