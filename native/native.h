// Shared by the three C files. Everything else in Gravelocke is written in Blood.
#pragma once
#include <SDL3/SDL.h>
#include <stdint.h>
#include <string.h>

extern SDL_Window *win;
extern SDL_Renderer *ren;
extern SDL_GPUDevice *gpu;

// Text on its way to Blood. Blood asks how long it is, then copies it.
void give_text(const char *s, size_t n);
// Copies text from Blood, which has no 0 at the end, into a C string.
void take_text(char *out, size_t room, const uint8_t *s, size_t n);

int gfx_start(void);
SDL_Texture *gfx_picture(uint32_t id);
SDL_Texture *gfx_view(uint32_t target, float *w, float *h);
