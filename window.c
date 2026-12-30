// The window, the graphics card, the keys and the mouse. Blood can't talk to them itself, so SDL does
// it, and this file sits in between.
#include <SDL3/SDL.h>
#include <objc/message.h>
#include <objc/runtime.h>
#include <string.h>
#include "shaders.h"

#define CORNER 32 // The size of one corner in bytes: 8 numbers with 4 bytes each.
#define ROOM (8 * 1024 * 1024) // The most bytes of corners we can draw at once.

static SDL_Window *window;
static SDL_GPUDevice *card;
// Two lists of triangles: 0 is the 3D world, and 1 is the editor's panels.
static struct {
    SDL_GPUGraphicsPipeline *recipe;
    SDL_GPUBuffer *corners;         // Corners, in the graphics card's own memory.
    SDL_GPUTransferBuffer *carrier; // Carries them there from ours.
    uint32_t count;
    SDL_GPUSampler *reader;  // How to read it: sharp squares for the world, smooth for the font.
    bool is_new;             // Whether there are corners that still have to be sent.
} lists[2];
// The textures. The world's parts say which of these they use, and the last one is the font.
#define SLOTS 256
#define FONT SLOTS
static SDL_GPUTexture *pictures[SLOTS + 1];
static struct { uint32_t slot, count; } *parts;
static uint32_t part_count, part_room;
static SDL_GPUTexture *canvas;  // We draw here first, then stretch it over the window.
static SDL_GPUTexture *depth;   // How far away each pixel of the canvas is, so near things hide far ones.
static uint32_t canvas_width, canvas_height;

static uint64_t last_time;
static float seconds, mouse_x, mouse_y, wheel;
static int clicks; // 1 when the button goes down, or 2 for a double click.
static bool can_look, looking, playing;
static uint32_t presses[64]; // What was typed, in order. code.blood says how to read them.
static int press_count;
static char dropped[16384]; // Files that were dropped on the window, one on each line.
static bool pressed[SDL_SCANCODE_COUNT];

static SDL_GPUShader *shader(const char *name, SDL_GPUShaderStage stage, uint32_t views, uint32_t pictures) {
    SDL_GPUShaderCreateInfo info = {
        .code = (const uint8_t *)SHADERS, .code_size = SDL_strlen(SHADERS) + 1, .entrypoint = name, .format = SDL_GPU_SHADERFORMAT_MSL,
        .stage = stage, .num_uniform_buffers = views, .num_samplers = pictures,
    };
    return SDL_CreateGPUShader(card, &info);
}

// A recipe tells the graphics card how to turn a list of corners into a picture.
static SDL_GPUGraphicsPipeline *make_recipe(bool is_panel) {
    SDL_GPUShader *corner = shader(is_panel ? "panel_corner_shader" : "corner_shader", SDL_GPU_SHADERSTAGE_VERTEX, 1, 0);
    SDL_GPUShader *pixel = shader(is_panel ? "panel_pixel_shader" : "pixel_shader", SDL_GPU_SHADERSTAGE_FRAGMENT, is_panel ? 0 : 1, 1);
    if (!corner || !pixel) return NULL;
    SDL_GPUVertexBufferDescription list = {.slot = 0, .pitch = CORNER, .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX};
    SDL_GPUVertexAttribute parts[] = {
        {.location = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0},  // Its place.
        {.location = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = 12}, // Its spot on the texture.
        {.location = 2, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 20}, // Its colour.
    };
    SDL_GPUColorTargetDescription paper = {.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM};
    SDL_GPUGraphicsPipelineCreateInfo info = {
        .vertex_shader = corner,
        .fragment_shader = pixel,
        .vertex_input_state = {.vertex_buffer_descriptions = &list, .num_vertex_buffers = 1, .vertex_attributes = parts, .num_vertex_attributes = 3},
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .target_info = {.color_target_descriptions = &paper, .num_color_targets = 1},
    };
    if (is_panel) {
        // Mixes the edges of letters with what's behind them.
        paper.format = SDL_GetGPUSwapchainTextureFormat(card, window);
        paper.blend_state = (SDL_GPUColorTargetBlendState){
            .enable_blend = true, .color_blend_op = SDL_GPU_BLENDOP_ADD, .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA, .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
            .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE, .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
        };
    } else {
        // Skip triangles that face away from us, as they're on the far side of something solid.
        info.rasterizer_state = (SDL_GPURasterizerState){.cull_mode = SDL_GPU_CULLMODE_BACK, .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE};
        info.depth_stencil_state = (SDL_GPUDepthStencilState){.enable_depth_test = true, .enable_depth_write = true, .compare_op = SDL_GPU_COMPAREOP_LESS};
        info.target_info.has_depth_stencil_target = true;
        info.target_info.depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;
    }
    SDL_GPUGraphicsPipeline *recipe = SDL_CreateGPUGraphicsPipeline(card, &info);
    SDL_ReleaseGPUShader(card, corner);
    SDL_ReleaseGPUShader(card, pixel);
    return recipe;
}

static SDL_GPUTexture *new_texture(uint32_t width, uint32_t height, SDL_GPUTextureFormat format, SDL_GPUTextureUsageFlags use) {
    return SDL_CreateGPUTexture(card, &(SDL_GPUTextureCreateInfo){
        .format = format, .usage = use, .width = width, .height = height, .layer_count_or_depth = 1, .num_levels = 1,
    });
}

// Opens the window. Gives 1 if it worked, or 0 if it didn't.
int32_t window_open(int32_t width, int32_t height) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 0;
    window = SDL_CreateWindow("Gravelocke", width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    card = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, NULL);
    if (!window || !card || !SDL_ClaimWindowForGPUDevice(card, window)) return 0;
    SDL_SetWindowMinimumSize(window, 1000, 680);
    for (int i = 0; i < 2; i++) {
        lists[i].recipe = make_recipe(i == 1);
        lists[i].corners = SDL_CreateGPUBuffer(card, &(SDL_GPUBufferCreateInfo){.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = ROOM});
        lists[i].carrier = SDL_CreateGPUTransferBuffer(card, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = ROOM});
        lists[i].reader = SDL_CreateGPUSampler(card, &(SDL_GPUSamplerCreateInfo){.min_filter = i ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST, .mag_filter = i ? SDL_GPU_FILTER_LINEAR : SDL_GPU_FILTER_NEAREST});
        if (!lists[i].recipe || !lists[i].corners || !lists[i].carrier || !lists[i].reader) return 0;
    }
    SDL_StartTextInput(window);
    last_time = SDL_GetTicksNS();
    return 1;
}

// Reads what happened since last time. Gives 0 once the window has been closed.
int32_t window_read(void) {
    uint64_t now = SDL_GetTicksNS();
    // After a long pause, carry on as if it was short, so that nothing leaps.
    seconds = SDL_min((now - last_time) / 1e9f, 0.1f);
    last_time = now;
    mouse_x = mouse_y = wheel = 0;
    clicks = 0;
    press_count = 0;
    SDL_zeroa(pressed);
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return 0;
        if (event.type == SDL_EVENT_KEY_DOWN) {
            SDL_Scancode k = event.key.scancode;
            SDL_Keymod with = event.key.mod;
            if (!event.key.repeat) pressed[k] = true;
            // Letters come separately, below. These are the other keys that matter when you're typing.
            bool is_edit = (k >= SDL_SCANCODE_RETURN && k <= SDL_SCANCODE_TAB) || (k >= SDL_SCANCODE_HOME && k <= SDL_SCANCODE_UP) || k == SDL_SCANCODE_KP_ENTER;
            if ((is_edit || (with & SDL_KMOD_GUI)) && press_count < 64)
                presses[press_count++] = 0x10000 | k | (with & SDL_KMOD_SHIFT ? 0x20000 : 0) | (with & SDL_KMOD_ALT ? 0x40000 : 0) | (with & SDL_KMOD_GUI ? 0x80000 : 0);
        }
        if (event.type == SDL_EVENT_TEXT_INPUT && !looking) {
            // Only take whole letters, as some are more than one byte.
            size_t n = SDL_strlen(event.text.text);
            if (press_count + n <= 64) for (size_t i = 0; i < n; i++) presses[press_count++] = (uint8_t)event.text.text[i];
        }
        if (event.type == SDL_EVENT_DROP_FILE && SDL_strlen(dropped) + SDL_strlen(event.drop.data) + 2 < sizeof dropped) {
            SDL_strlcat(dropped, event.drop.data, sizeof dropped);
            SDL_strlcat(dropped, "\n", sizeof dropped);
        }
        if (event.type == SDL_EVENT_MOUSE_WHEEL) wheel += event.wheel.y;
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            // The right button looks around, and so does the left with Option, for trackpads. The pointer
            // hides, so it can't run into an edge.
            if (can_look && (event.button.button == SDL_BUTTON_RIGHT || (SDL_GetModState() & SDL_KMOD_ALT))) SDL_SetWindowRelativeMouseMode(window, looking = true);
            else if (event.button.button == SDL_BUTTON_LEFT) clicks = event.button.clicks % 2 ? 1 : 2;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP && looking && !playing) SDL_SetWindowRelativeMouseMode(window, looking = false);
        if (event.type == SDL_EVENT_MOUSE_MOTION && looking) mouse_x += event.motion.xrel, mouse_y += event.motion.yrel;
    }
    return 1;
}

// While you play, the mouse always looks around, without holding a button.
void window_play(int32_t on) { SDL_SetWindowRelativeMouseMode(window, looking = playing = on != 0); }

// Opens a file in another app.
void window_edit(const uint8_t *app, size_t app_length, const uint8_t *path, size_t length) {
    char *with = NULL, *file = NULL;
    SDL_asprintf(&with, "%.*s", (int)app_length, (const char *)app);
    SDL_asprintf(&file, "%.*s", (int)length, (const char *)path);
    SDL_DestroyProcess(SDL_CreateProcess((const char *[]){"/usr/bin/open", "-a", with, file, NULL}, false));
    SDL_free(with);
    SDL_free(file);
}

// Asks the player for any app, with the Mac's own window for picking files.
static char chosen_app[1024];
static void got_app(void *unused, const char *const *files, int filter) {
    (void)unused, (void)filter;
    if (files && files[0]) SDL_strlcpy(chosen_app, files[0], sizeof chosen_app);
}
void window_ask_app(void) {
    static const SDL_DialogFileFilter apps = {"Apps", "app"};
    SDL_ShowOpenFileDialog(got_app, NULL, window, &apps, 1, "/Applications", false);
}

// The app that was picked, once.
size_t window_picked_app(uint8_t *out, size_t room) {
    size_t n = SDL_min(SDL_strlen(chosen_app), room);
    SDL_memcpy(out, chosen_app, n);
    chosen_app[0] = 0;
    return n;
}

// Where this Mac's user keeps settings for Gravelocke.
size_t window_settings(uint8_t *out, size_t room) {
    char *path = SDL_GetPrefPath(NULL, "Gravelocke");
    size_t n = path ? SDL_min(SDL_strlen(path), room) : 0;
    SDL_memcpy(out, path, n);
    SDL_free(path);
    return n;
}

float window_seconds(void) { return seconds; }
float window_mouse_x(void) { return mouse_x; }
float window_mouse_y(void) { return mouse_y; }

float window_wheel(void) { return wheel; }
int32_t window_looking(void) { return looking; }
int32_t window_clicked(void) { return clicks; }
void window_can_look(int32_t on) { can_look = on != 0; }
int32_t window_holding(void) { return !looking && (SDL_GetMouseState(NULL, NULL) & SDL_BUTTON_LMASK) != 0; }
float window_pointer_x(void) { float x; SDL_GetMouseState(&x, NULL); return x; }
float window_pointer_y(void) { float y; SDL_GetMouseState(NULL, &y); return y; }
uint32_t window_press(int32_t i) { return i < press_count ? presses[i] : 0; }

// Sizes are in points. A sharp screen has 2 pixels for each point.
int32_t window_width(void) { int w = 0; SDL_GetWindowSize(window, &w, NULL); return w; }
int32_t window_height(void) { int h = 0; SDL_GetWindowSize(window, NULL, &h); return h; }
float window_density(void) { return SDL_GetWindowPixelDensity(window); }

// Keys go by their names, such as "W" and "Left Shift".
static SDL_Scancode key(const uint8_t *name, size_t length) {
    char word[32] = {0};
    SDL_memcpy(word, name, SDL_min(length, sizeof word - 1));
    return SDL_GetScancodeFromName(word);
}
int32_t window_held(const uint8_t *name, size_t length) { return SDL_GetKeyboardState(NULL)[key(name, length)]; }
int32_t window_pressed(const uint8_t *name, size_t length) { return pressed[key(name, length)]; }

// Sends a texture to the graphics card.
static bool set_picture(uint32_t slot, const void *pixels, uint32_t width, uint32_t height) {
    uint32_t size = width * height * 4;
    SDL_GPUTexture *new = new_texture(width, height, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (!new) return false;
    SDL_ReleaseGPUTexture(card, pictures[slot]);
    pictures[slot] = new;
    SDL_GPUTransferBuffer *box = SDL_CreateGPUTransferBuffer(card, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size});
    SDL_memcpy(SDL_MapGPUTransferBuffer(card, box, false), pixels, size);
    SDL_UnmapGPUTransferBuffer(card, box);
    SDL_GPUCommandBuffer *jobs = SDL_AcquireGPUCommandBuffer(card);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(jobs);
    SDL_UploadToGPUTexture(copy, &(SDL_GPUTextureTransferInfo){.transfer_buffer = box}, &(SDL_GPUTextureRegion){.texture = new, .w = width, .h = height, .d = 1}, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(jobs);
    SDL_ReleaseGPUTransferBuffer(card, box);
    return true;
}

// Fills a slot with a texture we made ourselves. Each pixel is red, green, blue and 255.
void window_picture(uint32_t slot, const uint8_t *pixels, size_t count, uint32_t size) {
    if (slot < SLOTS && count == (size_t)size * size * 4) set_picture(slot, pixels, size, size);
}

// Reads a PNG into a slot, or into a free one if that's 0. Gives the slot, or 0 if it couldn't.
uint32_t window_load_picture(const uint8_t *path, size_t length, uint32_t slot) {
    if (slot >= SLOTS) return 0;
    for (uint32_t i = 3; i < SLOTS && !slot; i++) if (!pictures[i]) slot = i;
    if (!slot) return 0;
    char *name = NULL;
    SDL_asprintf(&name, "%.*s", (int)length, (const char *)path);
    SDL_Surface *file = SDL_LoadSurface(name), *image = file ? SDL_ConvertSurface(file, SDL_PIXELFORMAT_RGBA32) : NULL;
    SDL_free(name);
    SDL_DestroySurface(file);
    // The PS1's biggest texture was 256 pixels. Halving a big one a few times keeps more of it than one big jump.
    while (image && (image->w > 256 || image->h > 256)) {
        float by = SDL_max(256.0f / SDL_max(image->w, image->h), 0.5f);
        SDL_Surface *small = SDL_ScaleSurface(image, SDL_max((int)(image->w * by), 1), SDL_max((int)(image->h * by), 1), SDL_SCALEMODE_LINEAR);
        SDL_DestroySurface(image);
        image = small;
    }
    if (image && image->pitch != image->w * 4) {
        SDL_DestroySurface(image);
        image = NULL;
    }
    bool done = image && set_picture(slot, image->pixels, (uint32_t)image->w, (uint32_t)image->h);
    SDL_DestroySurface(image);
    return done ? slot : 0;
}

void window_drop_picture(uint32_t slot) {
    if (slot < 3 || slot >= SLOTS) return;
    SDL_ReleaseGPUTexture(card, pictures[slot]);
    pictures[slot] = NULL;
}

// Says which texture the next corners of the world get.
void window_part(uint32_t slot, uint32_t count) {
    if (part_count == part_room) {
        void *more = SDL_realloc(parts, (part_room * 2 + 64) * sizeof *parts);
        if (!more) return;
        parts = more;
        part_room = part_room * 2 + 64;
    }
    parts[part_count].slot = slot < SLOTS && pictures[slot] ? slot : 0;
    parts[part_count++].count = count;
}

// The font sits next to the program, in the data folder. Gives 1 if it could be read.
int32_t window_font(void) {
    char *path = NULL;
    SDL_asprintf(&path, "%sdata/font.png", SDL_GetBasePath());
    SDL_Surface *file = SDL_LoadSurface(path), *font = file ? SDL_ConvertSurface(file, SDL_PIXELFORMAT_RGBA32) : NULL;
    SDL_free(path);
    if (!font || font->pitch != font->w * 4) return 0;
    set_picture(FONT, font->pixels, font->w, font->h);
    SDL_DestroySurface(file);
    SDL_DestroySurface(font);
    return 1;
}

// Copies the folder that the program is in, and gives how long its name is.
size_t window_home(uint8_t *out, size_t room) {
    const char *path = SDL_GetBasePath();
    size_t n = path ? SDL_min(SDL_strlen(path), room) : 0;
    SDL_memcpy(out, path, n);
    return n;
}

// Puts files in the order that the editor lists them: folders first, and what's in a folder right after it.
static int by_name(const void *left, const void *right) {
    const char *a = *(char *const *)left, *b = *(char *const *)right;
    for (;;) {
        // Compare one folder or file name at a time.
        size_t n = strcspn(a, "/"), m = strcspn(b, "/");
        if (!n || !m) return (n != 0) - (m != 0);
        if ((a[n] == '/') != (b[m] == '/')) return a[n] == '/' ? -1 : 1;
        int order = SDL_strncasecmp(a, b, SDL_min(n, m));
        if (!order) order = (n > m) - (n < m);
        if (!order) order = SDL_strncmp(a, b, n);
        if (order || a[n] != '/') return order;
        a += n + 1, b += m + 1;
    }
}

static char *text_of(const uint8_t *text, size_t length) {
    char *out = NULL;
    SDL_asprintf(&out, "%.*s", (int)length, (const char *)text);
    return out;
}

// Copies the names of everything in a folder, and in the folders inside it. Each one is on its own line, and
// folders end with /. Gives how long that is.
size_t window_files(const uint8_t *folder, size_t length, uint8_t *out, size_t room) {
    char *path = text_of(folder, length);
    int count = 0;
    size_t used = 0;
    char **found = SDL_GlobDirectory(path, NULL, 0, &count);
    char **names = SDL_calloc((size_t)count + 1, sizeof *names);
    for (int i = 0; i < count; i++) {
        char *full = NULL;
        SDL_PathInfo info = {0};
        SDL_asprintf(&full, "%s/%s", path, found[i]);
        SDL_GetPathInfo(full, &info);
        SDL_free(full);
        SDL_asprintf(&names[i], "%s%s", found[i], info.type == SDL_PATHTYPE_DIRECTORY ? "/" : "");
    }
    SDL_qsort(names, (size_t)count, sizeof *names, by_name);
    for (int i = 0; i < count; i++) {
        size_t size = SDL_strlen(names[i]);
        if (used + size + 1 <= room) {
            SDL_memcpy(out + used, names[i], size);
            used += size;
            out[used++] = '\n';
        }
        SDL_free(names[i]);
    }
    SDL_free(names);
    SDL_free(found);
    SDL_free(path);
    return used;
}

// When a file was last changed, or 0 if it isn't there.
uint64_t window_file_time(const uint8_t *path, size_t length) {
    char *file = text_of(path, length);
    SDL_PathInfo info = {0};
    bool is_there = SDL_GetPathInfo(file, &info) && info.type == SDL_PATHTYPE_FILE;
    SDL_free(file);
    // In microseconds, as data/blender.py can't set it more exactly than that.
    return is_there ? (uint64_t)info.modify_time / 1000 : 0;
}

// Runs another program in the background, which is how Blender reads models for us.
static SDL_Process *job;
int32_t window_start_job(const uint8_t *words, size_t length) {
    if (job) return 0;
    char *text = text_of(words, length), *rest = text;
    const char *args[32] = {0};
    for (int i = 0; i < 31 && rest; i++) {
        args[i] = rest;
        rest = SDL_strchr(rest, '\n');
        if (rest) *rest++ = 0;
    }
    SDL_PropertiesID how = SDL_CreateProperties();
    SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
    SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
    SDL_SetNumberProperty(how, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
    job = SDL_CreateProcessWithProperties(how);
    SDL_DestroyProperties(how);
    SDL_free(text);
    return job != NULL;
}
int32_t window_job(void) {
    int code = 0;
    if (!job) return 0;
    if (!SDL_WaitProcess(job, false, &code)) return 1;
    SDL_DestroyProcess(job);
    job = NULL;
    return code == 0 ? 2 : 3;
}

// The files that were dropped on the window, once.
size_t window_dropped(uint8_t *out, size_t room) {
    size_t n = SDL_min(SDL_strlen(dropped), room);
    SDL_memcpy(out, dropped, n);
    dropped[0] = 0;
    return n;
}

// These change files, and give 1 if it worked.
int32_t window_copy_file(const uint8_t *from, size_t from_length, const uint8_t *to, size_t to_length) {
    char *a = text_of(from, from_length), *b = text_of(to, to_length);
    SDL_PathInfo info = {0};
    bool done = SDL_GetPathInfo(a, &info) && info.type == SDL_PATHTYPE_FILE && SDL_CopyFile(a, b);
    SDL_free(a);
    SDL_free(b);
    return done;
}
int32_t window_new_folder(const uint8_t *path, size_t length) {
    char *folder = text_of(path, length);
    bool done = SDL_CreateDirectory(folder);
    SDL_free(folder);
    return done;
}
int32_t window_rename(const uint8_t *from, size_t from_length, const uint8_t *to, size_t to_length) {
    char *a = text_of(from, from_length), *b = text_of(to, to_length);
    bool done = SDL_RenamePath(a, b);
    SDL_free(a);
    SDL_free(b);
    return done;
}

// Moves a file to the Trash, so you can still get it back. Only Apple's own code can do that, and this is how
// to call it from C.
int32_t window_trash(const uint8_t *path, size_t length) {
    char *file = text_of(path, length);
    id name = ((id (*)(Class, SEL, const char *))objc_msgSend)(objc_getClass("NSString"), sel_registerName("stringWithUTF8String:"), file);
    id url = ((id (*)(Class, SEL, id))objc_msgSend)(objc_getClass("NSURL"), sel_registerName("fileURLWithPath:"), name);
    id files = ((id (*)(Class, SEL))objc_msgSend)(objc_getClass("NSFileManager"), sel_registerName("defaultManager"));
    BOOL done = ((BOOL (*)(id, SEL, id, id *, id *))objc_msgSend)(files, sel_registerName("trashItemAtURL:resultingItemURL:error:"), url, NULL, NULL);
    SDL_free(file);
    return done;
}

// Shows a file in the Finder.
void window_reveal(const uint8_t *path, size_t length) {
    char *file = text_of(path, length);
    SDL_DestroyProcess(SDL_CreateProcess((const char *[]){"/usr/bin/open", "-R", file, NULL}, false));
    SDL_free(file);
}

void window_copy(const uint8_t *words, size_t length) {
    char *text = text_of(words, length);
    SDL_SetClipboardText(text);
    SDL_free(text);
}
size_t window_paste(uint8_t *out, size_t room) {
    char *text = SDL_GetClipboardText();
    size_t n = text ? SDL_strlen(text) : 0;
    // Better nothing than half of it.
    if (n > room) n = 0;
    SDL_memcpy(out, text, n);
    SDL_free(text);
    return n;
}

// Chooses the triangles for a list. Every three corners make one.
void window_triangles(uint32_t list, const float *numbers, size_t count) {
    if (list > 1) return;
    size_t size = SDL_min(count * 4, ROOM);
    lists[list].count = (uint32_t)(size / CORNER);
    lists[list].is_new = true;
    if (list == 0) part_count = 0;
    void *box = SDL_MapGPUTransferBuffer(card, lists[list].carrier, true);
    if (box) SDL_memcpy(box, numbers, size);
    SDL_UnmapGPUTransferBuffer(card, lists[list].carrier);
}

static bool make_canvas(uint32_t width, uint32_t height) {
    if (canvas && width == canvas_width && height == canvas_height) return true;
    SDL_ReleaseGPUTexture(card, canvas);
    SDL_ReleaseGPUTexture(card, depth);
    canvas = new_texture(width, height, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    depth = new_texture(width, height, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    canvas_width = width, canvas_height = height;
    return canvas && depth;
}

static void draw_list(SDL_GPURenderPass *pass, int list) {
    if (!lists[list].count) return;
    SDL_BindGPUGraphicsPipeline(pass, lists[list].recipe);
    SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){.buffer = lists[list].corners}, 1);
    // The panels only use the font. The world goes part by part, as each can have its own texture.
    for (uint32_t i = 0, first = 0; i < (list ? 1 : part_count); i++) {
        uint32_t count = SDL_min(list ? lists[list].count : parts[i].count, lists[list].count - first);
        if (!count) continue;
        SDL_BindGPUFragmentSamplers(pass, 0, &(SDL_GPUTextureSamplerBinding){.texture = pictures[list ? FONT : parts[i].slot], .sampler = lists[list].reader}, 1);
        SDL_DrawGPUPrimitives(pass, count, 1, first, 0);
        first += count;
    }
}

// Draws everything and shows it, once the screen is ready for it. `view` is the View in shaders.h, and
// then where in the window the 3D picture goes: x, y, width and height.
void window_show(const float *view, size_t count) {
    if (count != 28) return;
    // The graphics card works from a list of jobs. We write the list, then hand it over.
    SDL_GPUCommandBuffer *jobs = SDL_AcquireGPUCommandBuffer(card);
    if (!jobs) return;
    SDL_GPUTexture *screen = NULL;
    uint32_t width = 0, height = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(jobs, window, &screen, &width, &height);
    if (screen && make_canvas((uint32_t)view[21], (uint32_t)view[22])) {
        // Job 1: send over any new corners.
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(jobs);
        for (int i = 0; i < 2; i++) {
            if (lists[i].is_new && lists[i].count)
                SDL_UploadToGPUBuffer(copy, &(SDL_GPUTransferBufferLocation){.transfer_buffer = lists[i].carrier}, &(SDL_GPUBufferRegion){.buffer = lists[i].corners, .size = lists[i].count * CORNER}, true);
            lists[i].is_new = false;
        }
        SDL_EndGPUCopyPass(copy);

        // Job 2: draw the world on the canvas, which starts out as nothing but fog.
        SDL_PushGPUVertexUniformData(jobs, 0, view, 24 * 4);
        SDL_PushGPUFragmentUniformData(jobs, 0, view, 24 * 4);
        SDL_GPUColorTargetInfo paper = {
            .texture = canvas, .clear_color = {view[16], view[17], view[18], 1}, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE,
        };
        SDL_GPUDepthStencilTargetInfo far_away = {.texture = depth, .clear_depth = 1, .load_op = SDL_GPU_LOADOP_CLEAR};
        SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(jobs, &paper, 1, &far_away);
        draw_list(pass, 0);
        SDL_EndGPURenderPass(pass);

        // Job 3: stretch the canvas over its part of the window, keeping the pixels sharp.
        float dense = window_density();
        uint32_t x = SDL_min((uint32_t)(view[24] * dense), width - 1), y = SDL_min((uint32_t)(view[25] * dense), height - 1);
        SDL_BlitGPUTexture(jobs, &(SDL_GPUBlitInfo){
            .source = {.texture = canvas, .w = canvas_width, .h = canvas_height},
            .destination = {.texture = screen, .x = x, .y = y, .w = SDL_min((uint32_t)(view[26] * dense), width - x), .h = SDL_min((uint32_t)(view[27] * dense), height - y)},
            .load_op = SDL_GPU_LOADOP_CLEAR, .clear_color = {0, 0, 0, 1}, .filter = SDL_GPU_FILTER_NEAREST,
        });

        // Job 4: draw the panels on top.
        float size[4] = {(float)width / dense, (float)height / dense};
        SDL_PushGPUVertexUniformData(jobs, 0, size, sizeof size);
        pass = SDL_BeginGPURenderPass(jobs, &(SDL_GPUColorTargetInfo){.texture = screen, .load_op = SDL_GPU_LOADOP_LOAD, .store_op = SDL_GPU_STOREOP_STORE}, 1, NULL);
        draw_list(pass, 1);
        SDL_EndGPURenderPass(pass);
    }
    SDL_SubmitGPUCommandBuffer(jobs);
    // A hidden window has no screen to wait for, so rest a little instead.
    if (!screen) SDL_Delay(10);
}

void window_close(void) { SDL_Quit(); }
