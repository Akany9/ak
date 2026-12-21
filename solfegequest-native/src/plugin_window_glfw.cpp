// Fenêtres de plug-ins sous Linux : fenêtres GLFW sans contexte graphique, dont la fenêtre X11 sert de parent à
// l'interface du plug-in (voir plugin_window.hpp).
#ifndef _WIN32
#include "plugin_window.hpp"

#include <GLFW/glfw3.h>
#define GLFW_EXPOSE_NATIVE_X11
#include <GLFW/glfw3native.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "../third_party/imgui/imgui.h"

namespace sq::plugwin {

struct Window {
    GLFWwindow* g = nullptr;
    bool closed = false, resized = false, settingSize = false;
    int cw = 0, ch = 0;
};

namespace {
std::vector<Window*> gWins;
KeyFn gKey = nullptr;

Window* find(GLFWwindow* g) {
    for (auto* w : gWins)
        if (w->g == g) return w;
    return nullptr;
}

ImGuiKey toImGui(int key, int scancode) {
    if (const char* n = glfwGetKeyName(key, scancode); n && n[0] && !n[1]) {   // disposition du clavier (AZERTY…)
        char c = n[0];
        if (c >= 'a' && c <= 'z') return ImGuiKey(ImGuiKey_A + (c - 'a'));
        if (c >= '0' && c <= '9') return ImGuiKey(ImGuiKey_0 + (c - '0'));
        if (c == ';') return ImGuiKey_Semicolon;
        if (c == ',') return ImGuiKey_Comma;
        if (c == '.') return ImGuiKey_Period;
    }
    switch (key) {
        case GLFW_KEY_LEFT: return ImGuiKey_LeftArrow;
        case GLFW_KEY_RIGHT: return ImGuiKey_RightArrow;
        case GLFW_KEY_UP: return ImGuiKey_UpArrow;
        case GLFW_KEY_DOWN: return ImGuiKey_DownArrow;
        case GLFW_KEY_SPACE: return ImGuiKey_Space;
        default: break;
    }
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) return ImGuiKey(ImGuiKey_A + (key - GLFW_KEY_A));
    return ImGuiKey_None;
}

void onClose(GLFWwindow* g) {
    glfwSetWindowShouldClose(g, GLFW_FALSE);   // fermeture différée : l'interface du plug-in est détachée d'abord
    if (Window* w = find(g)) w->closed = true;
}
void onSize(GLFWwindow* g, int cw, int ch) {
    Window* w = find(g);
    if (!w || w->settingSize || cw <= 0 || ch <= 0) return;
    w->cw = cw;
    w->ch = ch;
    w->resized = true;
}
void onKey(GLFWwindow*, int key, int scancode, int action, int mods) {
    if (!gKey || action == GLFW_REPEAT) return;
    ImGuiKey k = toImGui(key, scancode);
    if (k != ImGuiKey_None) gKey(k, action == GLFW_PRESS, (mods & (GLFW_MOD_CONTROL | GLFW_MOD_ALT)) != 0);
}
}  // namespace

Window* create(const std::string& title, int cw, int ch, bool resizable) {
    glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
    glfwWindowHint(GLFW_RESIZABLE, resizable ? GLFW_TRUE : GLFW_FALSE);
    glfwWindowHint(GLFW_VISIBLE, GLFW_TRUE);
    GLFWwindow* g = glfwCreateWindow(std::max(cw, 120), std::max(ch, 60), title.c_str(), nullptr, nullptr);
    glfwDefaultWindowHints();
    if (!g) return nullptr;
    auto* w = new Window;
    w->g = g;
    w->cw = cw;
    w->ch = ch;
    glfwSetWindowCloseCallback(g, onClose);
    glfwSetWindowSizeCallback(g, onSize);
    glfwSetKeyCallback(g, onKey);
    gWins.push_back(w);
    return w;
}

void destroy(Window* w) {
    if (!w) return;
    gWins.erase(std::remove(gWins.begin(), gWins.end(), w), gWins.end());
    if (w->g) glfwDestroyWindow(w->g);
    delete w;
}

void* native(Window* w) { return w ? reinterpret_cast<void*>(uintptr_t(glfwGetX11Window(w->g))) : nullptr; }

void setClientSize(Window* w, int cw, int ch) {
    if (!w) return;
    w->settingSize = true;
    glfwSetWindowSize(w->g, std::max(cw, 60), std::max(ch, 40));
    w->settingSize = false;
    w->cw = cw;
    w->ch = ch;
}

void clientSize(Window* w, int* cw, int* ch) {
    *cw = *ch = 0;
    if (w) glfwGetWindowSize(w->g, cw, ch);
}

void setResizable(Window* w, bool on) {
    if (w) glfwSetWindowAttrib(w->g, GLFW_RESIZABLE, on ? GLFW_TRUE : GLFW_FALSE);
}

void raise(Window* w) {
    if (!w) return;
    glfwRestoreWindow(w->g);
    glfwFocusWindow(w->g);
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

}  // namespace sq::plugwin
#endif
