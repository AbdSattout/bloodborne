// shim/window.cpp, bbport_mouse.cpp and bloodborne_cam.cpp are gpu/window.blood, mouse.blood and mouse_camera.blood
// now. The two objects stay where the classes have them, for their headers' inline functions. Below: the functions the
// C++ calls, then the menu (bbport_overlay.cpp) for Blood.
#include <cstring>
#include <new>
#include <SDL3/SDL.h>
#include "bbport_overlay.h"
#include "bloodborne_cam.h"
#include "port_gpu.h"
#include "sdl_window.h"

namespace Frontend {
BLOOD(void, gpu_window_open, (WindowSDL *, s32 width, s32 height, const char *title))
BLOOD(void, gpu_window_close, (WindowSDL *))
BLOOD(u32, gpu_window_poll, (WindowSDL *))
BLOOD(void, gpu_window_text_begin, (WindowSDL *, const char *text, u64 bytes, const char *prompt, u64 prompt_bytes))
BLOOD(int, gpu_window_text_poll, (WindowSDL *, std::string *out))
BLOOD(void, gpu_window_text_cancel, (WindowSDL *))
BLOOD(void, gpu_window_mouse_take, (WindowSDL *, MouseInput *out))
BLOOD(void, gpu_window_input, (WindowSDL *, u32 available, s32 toggle, s32 reload))
BLOOD(int, gpu_window_reload, (WindowSDL *))
static_assert(sizeof(MouseInput) == 20 && sizeof(BbPadUse::Pads) == 80);

WindowSDL::WindowSDL(s32 w, s32 h, const char *title) : width{w}, height{h} { gpu_window_open(this, w, h, title); }
WindowSDL::~WindowSDL() { gpu_window_close(this); }
bool WindowSDL::PollEvents() { return gpu_window_poll(this); }
void WindowSDL::BeginTextInput(const std::string &initial, const std::string &prompt) {
    gpu_window_text_begin(this, initial.data(), initial.size(), prompt.data(), prompt.size());
}
int WindowSDL::PollTextInput(std::string &out) { return gpu_window_text_poll(this, &out); }
void WindowSDL::CancelTextInput() { gpu_window_text_cancel(this); }
void WindowSDL::TakeMouseInput(MouseInput &out) { gpu_window_mouse_take(this, &out); }
void WindowSDL::ConfigureInput(bool available, int32_t toggle, int32_t reload) { gpu_window_input(this, available, toggle, reload); }
int WindowSDL::TakeInputReloadRequested() { return gpu_window_reload(this); }
} // namespace Frontend

namespace Core {
BLOOD(void *, gpu_aim_at, ())
BLOOD(void, gpu_aim_configure, (u32 direct, float sensitivity, float x, float y, u32 sync))
BLOOD(u32, gpu_aim_locked_on, ())
// In Blood's memory, and never destroyed: at the program's end nothing runs the game's camera any more.
BloodborneCam &BloodborneCam::Instance() {
    static BloodborneCam &camera = *new (gpu_aim_at()) BloodborneCam;
    return camera;
}
void BloodborneCam::Configure(bool direct, float sensitivity, float x, float y, bool sync) { gpu_aim_configure(direct, sensitivity, x, y, sync); }
bool BloodborneCam::IsLockedOn() const noexcept { return gpu_aim_locked_on(); }
} // namespace Core

extern "C" {
void host_window_text_entry(int active, const char *prompt, u64 prompt_bytes, const char *text, u64 bytes) {
    BbOverlay::SetTextEntry(active, std::string(prompt, prompt_bytes), std::string(text, bytes));
}
int host_window_text_area(float *out) {
    BbOverlay::TextArea area{};
    static_assert(sizeof(area) == 28);
    const bool there = BbOverlay::TextEntryArea(area);
    std::memcpy(out, &area, sizeof(area));
    return there;
}
void host_window_menu_text(SDL_Window *window) { BbOverlay::UpdateTextInput(window); }
int host_window_menu_event(const SDL_Event *event) { return BbOverlay::HandleEvent(*event); }
int host_window_menu_captures() { return BbOverlay::CapturesInput(); }
void host_window_string_set(std::string *string, const char *text, u64 bytes) { string->assign(text, bytes); }
}
