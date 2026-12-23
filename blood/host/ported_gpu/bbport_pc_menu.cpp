// shim/bbport_pc_menu.cpp is gpu/pc_menu.blood now.
#include "port_gpu.h"
#include "common/types.h"
BLOOD(void, gpu_menu_open, (unsigned char *image, void (*restart)()))
BLOOD(void, gpu_menu_prepare, (unsigned char *image))
BLOOD(int, gpu_menu_ask, (u32 what, void *at))
extern "C" {
void runtime_restart(void);
void bbgpu_pc_menu_set_image(unsigned char *image) { gpu_menu_open(image, runtime_restart); }
void bbgpu_pc_menu_prepare(unsigned char *image) { gpu_menu_prepare(image); }
int bbgpu_pc_menu_add_line(void *list) { return gpu_menu_ask(0, list); }
int bbgpu_pc_menu_hide(void *movie) { return gpu_menu_ask(1, movie); }
int bbgpu_pc_menu_button_text(void *page) { return gpu_menu_ask(2, page); }
int bbgpu_pc_menu_question(void *page) { return gpu_menu_ask(3, page); }
int bbgpu_pc_menu_yes(void *page) { return gpu_menu_ask(4, page); }
}
