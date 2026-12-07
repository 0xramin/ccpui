#ifndef C_PORT_WINDOW_SHELL_H
#define C_PORT_WINDOW_SHELL_H
#include <windows.h>
#include <stdbool.h>
#include <stdint.h>
HICON cp_taskbar_badge_icon(const wchar_t *,int size,uint32_t fill,uint32_t ink);
bool cp_taskbar_overlay(HWND,const wchar_t *,uint32_t fill,uint32_t ink);
#endif
