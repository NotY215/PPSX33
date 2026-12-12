#include "rsx_porter_draw.h"

static int g_porter_draw_mode = 0;
static uint32_t g_porter_tex_ea = 0x8A00000u;
static uint32_t g_porter_color_off = 0;
static uint32_t g_porter_color_pitch = 2880;
static uint32_t g_porter_color_w = 720;
static uint32_t g_porter_color_h = 576;

void rsx_porter_set_draw_mode(int on) { g_porter_draw_mode = on ? 1 : 0; }
int  rsx_porter_draw_mode(void) { return g_porter_draw_mode; }
uint32_t rsx_porter_tex_ea(void) { return g_porter_tex_ea; }

void rsx_porter_bind_color_surface(uint32_t color_off, uint32_t pitch, uint32_t w, uint32_t h) {
    if (color_off) g_porter_color_off = color_off;
    if (pitch) g_porter_color_pitch = pitch;
    if (w) g_porter_color_w = w;
    if (h) g_porter_color_h = h;
}

uint32_t rsx_porter_last_color_offset(void) { return g_porter_color_off; }
uint32_t rsx_porter_last_color_pitch(void) { return g_porter_color_pitch; }
