// The window, the panels, the keys and mouse, and a few jobs for the operating system.
#include "native.h"

SDL_Window *win;
SDL_Renderer *ren;
static SDL_Texture *font;
static uint64_t last_tick;
static uint32_t presses[64];
static int press_count, press_next;
static bool playing;
static SDL_Process *job;

// 0 and 1 how far it moved, 2 and 3 where it is, 4 wheel, 5 left pressed, 6 left held, 7 left let go,
// 8 looking around, 9 clicks in a row, 10 seconds since the last frame, 11 and 12 the window's size.
static float mouse[13];

static char *text;
static size_t text_n;

void give_text(const char *s, size_t n) {
    text = SDL_realloc(text, n + 1);
    memcpy(text, s, n);
    text[text_n = n] = 0;
}
void take_text(char *out, size_t room, const uint8_t *s, size_t n) {
    if (n >= room) n = room - 1;
    memcpy(out, s, n);
    out[n] = 0;
}
uint64_t sys_text_len(void) { return text_n; }
void sys_text_copy(uint8_t *out, size_t n) { memcpy(out, text, n < text_n ? n : text_n); }

int32_t win_open(const uint8_t *font_file, size_t n, int32_t is_hidden) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 0;
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (is_hidden ? SDL_WINDOW_HIDDEN : 0);
    SDL_Rect room = {0, 0, 1440, 900};
    SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &room);
    int w = is_hidden ? 1440 : SDL_min(room.w - 40, 1600), h = is_hidden ? 860 : SDL_min(room.h - 60, 1000);
    win = SDL_CreateWindow("Gravelocke", w, h, flags);
    gpu = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL | SDL_GPU_SHADERFORMAT_METALLIB, false, NULL);
    if (!win || !gpu || !(ren = SDL_CreateGPURenderer(gpu, win))) return 0;
    SDL_SetWindowMinimumSize(win, 1100, 700);
    if (!is_hidden) SDL_SetRenderVSync(ren, 1);
    char file[1024];
    take_text(file, sizeof file, font_file, n);
    SDL_Surface *s = SDL_LoadSurface(file);
    if (!s || !(font = SDL_CreateTextureFromSurface(ren, s))) return 0;
    SDL_DestroySurface(s);
    SDL_StartTextInput(win);
    last_tick = SDL_GetTicksNS();
    int ww, hh;
    SDL_GetWindowSize(win, &ww, &hh);
    mouse[11] = ww, mouse[12] = hh;
    return gfx_start();
}

void win_title(const uint8_t *s, size_t n) {
    char t[256];
    take_text(t, sizeof t, s, n);
    SDL_SetWindowTitle(win, t);
}

// Playing hides the pointer, so the mouse can turn the view for ever.
void win_play(int32_t on) {
    playing = on;
    mouse[6] = mouse[8] = 0;
    SDL_SetWindowRelativeMouseMode(win, on);
}

static float place(uint32_t v) { return ((float)v - 32768.0f) / 2.0f; }
static void color(uint32_t c) { SDL_SetRenderDrawColor(ren, c >> 16 & 255, c >> 8 & 255, c & 255, 255); }

// Letters are kept at twice their size in one picture, 16 in a row.
static void letters(const uint32_t *s, uint32_t n, float x, float y, float size, uint32_t c) {
    SDL_SetTextureColorMod(font, c >> 16 & 255, c >> 8 & 255, c & 255);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t k = s[i] < 128 ? s[i] : '?';
        SDL_FRect from = {(float)(k % 16) * 16, (float)(k / 16) * 34, 16, 34}, to = {x + i * 8 * size, y, 8 * size, 17 * size};
        if (k != ' ') SDL_RenderTexture(ren, font, &from, &to);
    }
}

// Draws the list made by the Shapes functions in ui.blood.
static void draw_shapes(const uint32_t *s, size_t n) {
    size_t i = 0;
    while (i + 5 <= n) {
        uint32_t what = s[i];
        if (what == 3) {
            uint32_t len = s[i + 4];
            if (i + 6 + len > n) return;
            letters(s + i + 6, len, place(s[i + 1]), place(s[i + 2]), (float)s[i + 5] / 8.0f, s[i + 3]);
            i += 6 + len;
            continue;
        }
        SDL_FRect r = {place(s[i + 1]), place(s[i + 2]), place(s[i + 3]), place(s[i + 4])};
        i += 5;
        if (what == 5) {
            SDL_Rect clip = {(int)r.x, (int)r.y, (int)r.w, (int)r.h};
            SDL_SetRenderClipRect(ren, r.w > 0 ? &clip : NULL);
            continue;
        }
        if (i >= n) return;
        uint32_t last = s[i++];
        if (what == 1) {
            color(last);
            SDL_RenderFillRect(ren, &r);
        } else if (what == 2) {
            color(last);
            for (int k = -1; k <= 1; k++) {
                SDL_RenderLine(ren, r.x + k * 0.5f, r.y, r.w + k * 0.5f, r.h);
                SDL_RenderLine(ren, r.x, r.y + k * 0.5f, r.w, r.h + k * 0.5f);
            }
        } else if (what == 4) {
            SDL_Texture *t = gfx_picture(last);
            if (t) SDL_RenderTexture(ren, t, NULL, &r);
        } else if (what == 6) {
            float w, h;
            SDL_Texture *t = gfx_view(last, &w, &h);
            if (t) SDL_RenderTexture(ren, t, NULL, &r);
        } else return;
    }
}

static void press(uint32_t code) { if (press_count < 64) presses[press_count++] = code; }

static void read_event(SDL_Event *e) {
    if (e->type == SDL_EVENT_KEY_DOWN) {
        SDL_Keycode k = e->key.key;
        if (e->key.repeat && k != SDLK_BACKSPACE && k != SDLK_LEFT && k != SDLK_RIGHT) return;
        // While you fly with the right button down, letters move the camera.
        if (!playing && mouse[8] && k < 128) return;
        bool cmd = e->key.mod & (SDL_KMOD_GUI | SDL_KMOD_CTRL), shift = e->key.mod & SDL_KMOD_SHIFT;
        press(k | (cmd ? 0x10000000u : 0) | (shift ? 0x08000000u : 0));
    }
    // Typed letters are marked, as the same key press also arrives above.
    if (e->type == SDL_EVENT_TEXT_INPUT && !mouse[8])
        for (const char *c = e->text.text; *c; c++) if (*c > 31) press(0x80000000u | (uint32_t)*c);
    if (playing) {
        if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN && e->button.button == SDL_BUTTON_LEFT) mouse[5] = mouse[6] = 1;
        if (e->type == SDL_EVENT_MOUSE_BUTTON_UP && e->button.button == SDL_BUTTON_LEFT) mouse[6] = 0, mouse[7] = 1;
        return;
    }
    if (e->type == SDL_EVENT_MOUSE_MOTION) {
        mouse[0] += e->motion.xrel, mouse[1] += e->motion.yrel;
        if (!mouse[8]) mouse[2] = e->motion.x, mouse[3] = e->motion.y;
    }
    if (e->type == SDL_EVENT_MOUSE_WHEEL) mouse[4] += e->wheel.y;
    if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        // Option and the left button do the same as the right button, for trackpads.
        bool left = e->button.button == SDL_BUTTON_LEFT;
        bool look = e->button.button == SDL_BUTTON_RIGHT || (left && SDL_GetModState() & SDL_KMOD_ALT);
        if (look && !mouse[6]) {
            mouse[8] = 1;
            SDL_SetWindowRelativeMouseMode(win, true);
        } else if (left && !mouse[8]) {
            mouse[2] = e->button.x, mouse[3] = e->button.y;
            mouse[5] = mouse[6] = 1;
            mouse[9] = e->button.clicks;
        }
    }
    if (e->type == SDL_EVENT_MOUSE_BUTTON_UP) {
        if (mouse[8]) {
            mouse[8] = 0;
            SDL_SetWindowRelativeMouseMode(win, false);
        } else if (e->button.button == SDL_BUTTON_LEFT && mouse[6]) {
            mouse[2] = e->button.x, mouse[3] = e->button.y;
            mouse[6] = 0, mouse[7] = 1;
        }
    }
}

// Shows a frame and reads what happened since. Gives 0 when the window is closed.
int32_t win_frame(const uint32_t *shapes, size_t n) {
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_SetRenderClipRect(ren, NULL);
    SDL_SetRenderLogicalPresentation(ren, 0, 0, SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_RenderClear(ren);
    float dense = SDL_GetWindowPixelDensity(win);
    SDL_SetRenderScale(ren, dense, dense);
    draw_shapes(shapes, n);
    SDL_RenderPresent(ren);

    uint64_t now = SDL_GetTicksNS();
    // Never faster than about 120 a second, even when the window is covered.
    if (now - last_tick < 8000000) SDL_DelayNS(8000000 - (now - last_tick)), now = SDL_GetTicksNS();
    mouse[10] = SDL_min((float)(now - last_tick) / 1e9f, 0.05f);
    last_tick = now;

    press_count = press_next = 0;
    mouse[0] = mouse[1] = mouse[4] = mouse[5] = mouse[7] = 0;
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) return 0;
        read_event(&e);
    }
    if (playing) SDL_GetRelativeMouseState(&mouse[0], &mouse[1]);
    int w, h;
    SDL_GetWindowSize(win, &w, &h);
    mouse[11] = w, mouse[12] = h;
    return 1;
}

uint32_t win_press(void) { return press_next < press_count ? presses[press_next++] : 0; }
float win_mouse(int32_t what) { return what >= 0 && what < 13 ? mouse[what] : 0; }

// Is a key held right now? Uses names like "w", "space" and "left shift".
int32_t win_is_held(const uint8_t *s, size_t n) {
    char name[64];
    take_text(name, sizeof name, s, n);
    if (!strcmp(name, "shift")) return (SDL_GetModState() & SDL_KMOD_SHIFT) != 0;
    if (!strcmp(name, "mouse")) return mouse[6] > 0;
    SDL_Scancode k = SDL_GetScancodeFromName(name);
    return k && SDL_GetKeyboardState(NULL)[k];
}

// The name of a pressed key, in small letters.
void win_key_name(uint32_t key) {
    char *s = SDL_strdup(SDL_GetKeyName(key & 0x47FFFFFF));
    for (char *c = s; *c; c++) *c = SDL_tolower(*c);
    give_text(s, strlen(s));
    SDL_free(s);
}

void win_close(void) { SDL_Quit(); }

void sys_alert(const uint8_t *s, size_t n) {
    char words[1024];
    take_text(words, sizeof words, s, n);
    if (!win || !(SDL_GetWindowFlags(win) & SDL_WINDOW_HIDDEN)) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Gravelocke", words, NULL);
}

// The folder that Gravelocke itself is in, or an exported app's Resources folder.
void sys_home(void) {
    const char *s = SDL_GetBasePath();
    give_text(s ? s : "./", s ? strlen(s) : 2);
}

// Lists every file in a folder and the folders in it, one on each line, after the time it last changed.
void sys_list(const uint8_t *dir, size_t n) {
    char root[1024], path[2048], line[2200];
    take_text(root, sizeof root, dir, n);
    int count = 0;
    char **all = SDL_GlobDirectory(root, NULL, 0, &count);
    char *out = NULL;
    size_t size = 0;
    for (int i = 0; i < count; i++) {
        SDL_PathInfo info;
        SDL_snprintf(path, sizeof path, "%s/%s", root, all[i]);
        if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE) continue;
        size_t len = SDL_snprintf(line, sizeof line, "%lld %s\n", (long long)(info.modify_time / 1000000), all[i]);
        out = SDL_realloc(out, size + len + 1);
        memcpy(out + size, line, len + 1);
        size += len;
    }
    give_text(out ? out : "", size);
    SDL_free(out);
    SDL_free(all);
}

int32_t sys_make_folder(const uint8_t *dir, size_t n) {
    char path[1024];
    take_text(path, sizeof path, dir, n);
    return SDL_CreateDirectory(path);
}

// Starts another program. `words` has the program and what to pass it, one on each line.
static SDL_Process *start(const uint8_t *words, size_t n) {
    char *s = SDL_malloc(n + 1);
    take_text(s, n + 1, words, n);
    const char *args[32] = {0};
    int count = 0;
    char *rest = NULL;
    for (char *w = SDL_strtok_r(s, "\n", &rest); w && count < 31; w = SDL_strtok_r(NULL, "\n", &rest)) args[count++] = w;
    SDL_PropertiesID how = SDL_CreateProperties();
    SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
    SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_Process *p = SDL_CreateProcessWithProperties(how);
    SDL_DestroyProperties(how);
    SDL_free(s);
    return p;
}

// Starts a job that sys_job can ask about. There's only ever one of these.
int32_t sys_start(const uint8_t *words, size_t n) {
    if (job) SDL_DestroyProcess(job);
    job = start(words, n);
    return job != NULL;
}

// Opens a text file in the program that the computer uses for them.
void sys_edit(const uint8_t *file, size_t n) {
    char words[1200] = "/usr/bin/open\n-t\n";
    size_t at = strlen(words);
    take_text(words + at, sizeof words - at, file, n);
    SDL_Process *p = start((const uint8_t *)words, strlen(words));
    if (p) SDL_DestroyProcess(p);
}

// How the job is doing: 0 still running, 1 finished well, 2 finished with a problem, 3 there isn't one.
int32_t sys_job(void) {
    if (!job) return 3;
    int code = 0;
    if (!SDL_WaitProcess(job, false, &code)) return 0;
    SDL_DestroyProcess(job);
    job = NULL;
    return code == 0 ? 1 : 2;
}
