// Fenêtres natives qui accueillent l'interface d'un plug-in (ou une application autonome intégrée).
// Windows : fenêtre Win32 possédée par la fenêtre principale ; Linux : fenêtre GLFW sans contexte (X11).
// Fil principal uniquement.
#pragma once
#include <string>

namespace sq::plugwin {

struct Window;

Window* create(const std::string& title, int w, int h, bool resizable);
void destroy(Window* w);
void* native(Window* w);                       // HWND, ou identifiant de fenêtre X11 converti en pointeur
void setClientSize(Window* w, int cw, int ch);
void clientSize(Window* w, int* cw, int* ch);
void setResizable(Window* w, bool on);
void raise(Window* w);
bool takeClosed(Window* w);                    // bouton de fermeture
bool takeResized(Window* w, int* cw, int* ch); // redimensionnée par l'utilisateur

// Touches reçues par une fenêtre de plug-in (clavier d'ordinateur → notes). key : ImGuiKey.
using KeyFn = bool (*)(int key, bool down, bool mods);
void setKeyHandler(KeyFn fn);
KeyFn keyHandler();

#ifdef _WIN32
// Fil principal (boucle de messages) : touches adressées à une fenêtre de plug-in → notes. true : consommé.
bool filterMessage(void* msg);
#endif

}  // namespace sq::plugwin
