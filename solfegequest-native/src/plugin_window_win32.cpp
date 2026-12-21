// Fenêtres de plug-ins sous Windows (voir plugin_window.hpp).
#ifdef _WIN32
#include "plugin_window.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <vector>

#include "../third_party/imgui/imgui.h"

namespace sq::plugwin {

struct Window {
    HWND h = nullptr;
    bool closed = false, resized = false, resizable = false;
    int cw = 0, ch = 0;
    bool settingSize = false;
};

namespace {
std::vector<Window*> gWins;
KeyFn gKey = nullptr;
const wchar_t* kClass = L"SolfegeQuestPluginHost";

std::wstring widen(const std::string& s) {
    if (s.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
    return w;
}

Window* find(HWND h) {
    for (auto* w : gWins)
        if (w->h == h) return w;
    return nullptr;
}

DWORD styleFor(bool resizable) {
    DWORD st = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    if (resizable) st |= WS_THICKFRAME | WS_MAXIMIZEBOX;
    return st;
}

LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Window* w = find(h);
    switch (msg) {
        case WM_CLOSE:
            if (w) w->closed = true;
            return 0;   // fermeture différée : l'interface du plug-in est détachée avant la fenêtre
        case WM_SIZE:
            if (w && !w->settingSize && wp != SIZE_MINIMIZED) {
                w->cw = LOWORD(lp);
                w->ch = HIWORD(lp);
                w->resized = true;
            }
            return 0;
        case WM_ERASEBKGND: {
            RECT r;
            GetClientRect(h, &r);
            HBRUSH b = CreateSolidBrush(RGB(22, 22, 26));
            FillRect(reinterpret_cast<HDC>(wp), &r, b);
            DeleteObject(b);
            return 1;
        }
        default: break;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

void registerClass() {
    static bool done = false;
    if (done) return;
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = proc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, reinterpret_cast<LPCWSTR>(IDC_ARROW));
    wc.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    done = true;
}

HWND mainWindow() {
    ImGuiViewport* vp = ImGui::GetMainViewport();
    return vp ? static_cast<HWND>(vp->PlatformHandleRaw ? vp->PlatformHandleRaw : vp->PlatformHandle) : nullptr;
}

ImGuiKey vkToImGui(WPARAM vk) {
    if (vk >= 'A' && vk <= 'Z') return ImGuiKey(ImGuiKey_A + int(vk - 'A'));
    if (vk >= '0' && vk <= '9') return ImGuiKey(ImGuiKey_0 + int(vk - '0'));
    switch (vk) {
        case VK_OEM_1: return ImGuiKey_Semicolon;
        case VK_OEM_COMMA: return ImGuiKey_Comma;
        case VK_OEM_PERIOD: return ImGuiKey_Period;
        case VK_LEFT: return ImGuiKey_LeftArrow;
        case VK_RIGHT: return ImGuiKey_RightArrow;
        case VK_UP: return ImGuiKey_UpArrow;
        case VK_DOWN: return ImGuiKey_DownArrow;
        case VK_SPACE: return ImGuiKey_Space;
        default: return ImGuiKey_None;
    }
}
}  // namespace

Window* create(const std::string& title, int cw, int ch, bool resizable) {
    registerClass();
    auto* w = new Window;
    w->resizable = resizable;
    DWORD st = styleFor(resizable);
    RECT r{0, 0, std::max(cw, 120), std::max(ch, 60)};
    AdjustWindowRectEx(&r, st, FALSE, 0);
    HWND owner = mainWindow();
    // position : décalée en cascade depuis la fenêtre principale
    int x = CW_USEDEFAULT, y = CW_USEDEFAULT;
    if (owner) {
        RECT o;
        GetWindowRect(owner, &o);
        x = o.left + 80 + int(gWins.size()) * 28;
        y = o.top + 90 + int(gWins.size()) * 28;
    }
    w->h = CreateWindowExW(0, kClass, widen(title).c_str(), st, x, y, r.right - r.left, r.bottom - r.top, owner, nullptr,
                           GetModuleHandleW(nullptr), nullptr);
    if (!w->h) {
        delete w;
        return nullptr;
    }
    gWins.push_back(w);
    w->cw = cw;
    w->ch = ch;
    ShowWindow(w->h, SW_SHOWNORMAL);
    UpdateWindow(w->h);
    return w;
}

void destroy(Window* w) {
    if (!w) return;
    gWins.erase(std::remove(gWins.begin(), gWins.end(), w), gWins.end());
    if (w->h) DestroyWindow(w->h);
    if (HWND m = mainWindow()) SetForegroundWindow(m);
    delete w;
}

void* native(Window* w) { return w ? w->h : nullptr; }

void setClientSize(Window* w, int cw, int ch) {
    if (!w || !w->h) return;
    DWORD st = DWORD(GetWindowLongPtrW(w->h, GWL_STYLE));
    RECT r{0, 0, std::max(cw, 60), std::max(ch, 40)};
    AdjustWindowRectEx(&r, st, FALSE, 0);
    w->settingSize = true;
    SetWindowPos(w->h, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    w->settingSize = false;
    w->cw = cw;
    w->ch = ch;
}

void clientSize(Window* w, int* cw, int* ch) {
    RECT r{};
    if (w && w->h) GetClientRect(w->h, &r);
    *cw = r.right - r.left;
    *ch = r.bottom - r.top;
}

void setResizable(Window* w, bool on) {
    if (!w || !w->h || w->resizable == on) return;
    w->resizable = on;
    int cw, ch;
    clientSize(w, &cw, &ch);
    SetWindowLongPtrW(w->h, GWL_STYLE, LONG_PTR(styleFor(on) | WS_VISIBLE));
    setClientSize(w, cw, ch);
    SetWindowPos(w->h, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED | SWP_NOACTIVATE);
}

void raise(Window* w) {
    if (!w || !w->h) return;
    if (IsIconic(w->h)) ShowWindow(w->h, SW_RESTORE);
    SetForegroundWindow(w->h);
}

bool takeClosed(Window* w) {
    if (!w || !w->closed) return false;
    w->closed = false;
    return true;
}

bool takeResized(Window* w, int* cw, int* ch) {
    if (!w || !w->resized) return false;
    w->resized = false;
    *cw = w->cw;
    *ch = w->ch;
    return true;
}

void setKeyHandler(KeyFn fn) { gKey = fn; }
KeyFn keyHandler() { return gKey; }

bool filterMessage(void* m) {
    MSG* msg = static_cast<MSG*>(m);
    if (!gKey || gWins.empty()) return false;
    if (msg->message != WM_KEYDOWN && msg->message != WM_KEYUP && msg->message != WM_SYSKEYDOWN && msg->message != WM_SYSKEYUP) return false;
    // la touche vise-t-elle une fenêtre de plug-in (ou l'un de ses descendants) ?
    HWND top = GetAncestor(msg->hwnd, GA_ROOT);
    if (!find(top)) return false;
    bool down = msg->message == WM_KEYDOWN || msg->message == WM_SYSKEYDOWN;
    bool mods = (GetKeyState(VK_CONTROL) & 0x8000) || (GetKeyState(VK_MENU) & 0x8000);
    ImGuiKey k = vkToImGui(msg->wParam);
    if (k == ImGuiKey_None) return false;
    return gKey(k, down, mods);   // répétition automatique : la note déjà tenue est ignorée par le clavier
}

}  // namespace sq::plugwin
#endif
