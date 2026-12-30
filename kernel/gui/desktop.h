#ifndef LARATIVA_GUI_DESKTOP_H
#define LARATIVA_GUI_DESKTOP_H

#include <stdbool.h>
#include "video.h"
#include "../include/larativa_kernel.h"

bool larativa_desktop_init(const larativa_video_mode_t *mode);
void larativa_desktop_draw(void);
void larativa_desktop_poll_once(void);
void larativa_desktop_set_task_id(uint32_t task_id);
uint32_t larativa_desktop_task_id(void);
void LARATIVA_MS_ABI larativa_desktop_task(void *argument);

#endif
