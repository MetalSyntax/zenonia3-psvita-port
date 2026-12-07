/**
 * @file  vitamenu.h
 * @brief Adapter connecting Zenonia 3 port to shared menu-extras-vita (vita_menu).
 */

#ifndef VITAMENU_H
#define VITAMENU_H

#include <stdint.h>
#include <psp2/ctrl.h>
#include <psp2/touch.h>
#include <vitaGL.h>

void vitamenu_init(void);
void vitamenu_save(void);
uint32_t vitamenu_read_pad(const SceCtrlData *pad);
SceGxmMultisampleMode vitamenu_msaa_mode(void);

int vitamenu_active(void);
int vitamenu_previewing(void);
void vitamenu_open(void);
void vitamenu_close(void);
int vitamenu_update(uint32_t held, uint32_t pressed, const SceTouchData *touch);
void vitamenu_render(void);
void vitamenu_mark_stable(void);
void vitamenu_draw(int screen_w, int screen_h);
void vitamenu_draw_fps(int fps);

#endif
