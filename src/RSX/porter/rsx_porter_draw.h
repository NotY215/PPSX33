#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Post-FORCE / sustained FIFO: non-inject draw classification + host-seed tex EA */
void     rsx_porter_set_draw_mode(int on);
int      rsx_porter_draw_mode(void);
uint32_t rsx_porter_tex_ea(void);
void     rsx_porter_bind_color_surface(uint32_t color_off, uint32_t pitch, uint32_t w, uint32_t h);
uint32_t rsx_porter_last_color_offset(void);
uint32_t rsx_porter_last_color_pitch(void);
#ifdef __cplusplus
}
#endif
