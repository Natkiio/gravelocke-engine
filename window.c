// The window. Blood can't talk to the Mac's windows itself, so SDL does it, and this file sits in between.
#include <SDL3/SDL.h>

static SDL_Window *window;
static SDL_Renderer *brush;

// Opens the window. Gives 1 if it worked, or 0 if it didn't.
int32_t window_open(int32_t width, int32_t height) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 0;
    if (!SDL_CreateWindowAndRenderer("Gravelocke", width, height, SDL_WINDOW_RESIZABLE, &window, &brush)) return 0;
    // Wait for the screen before showing each picture, so the loop doesn't race.
    SDL_SetRenderVSync(brush, 1);
    return 1;
}

// Reads what happened since last time. Gives 0 once the window has been closed.
int32_t window_read(void) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) if (event.type == SDL_EVENT_QUIT) return 0;
    return 1;
}

// Paints the whole window in one colour. Each part goes from 0 to 255.
void window_fill(uint8_t red, uint8_t green, uint8_t blue) {
    SDL_SetRenderDrawColor(brush, red, green, blue, 255);
    SDL_RenderClear(brush);
}

// Shows what was drawn.
void window_show(void) { SDL_RenderPresent(brush); }

void window_close(void) { SDL_Quit(); }
