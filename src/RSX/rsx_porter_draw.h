#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void     rsx_porter_set_draw_mode(int on);
int      rsx_porter_draw_mode(void);
uint32_t rsx_porter_tex_ea(void);
#ifdef __cplusplus
}
#endif
