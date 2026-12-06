/* The menu over the game: display, sound and control settings, quit.
 * Keyboard, gamepad and mouse all work in it; the game is paused while it
 * is open. Also draws short messages and the mouse's menu button. */
#pragma once
#include <SDL3/SDL.h>

void menu_init(void);
int  menu_is_open(void);
void menu_open(void);
void menu_event(const SDL_Event *e);            /* while open; coordinates in render pixels */
void menu_draw(SDL_Renderer *r, int w, int h, int show_button);
void menu_toast(const char *msg);
int  menu_button_hit(float x, float y);
