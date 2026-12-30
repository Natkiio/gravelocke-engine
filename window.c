// The window, the graphics card, the keys and the mouse. Blood can't talk to them itself, so SDL does
// it, and this file sits in between.
#include <SDL3/SDL.h>
#include "shaders.h"

#define CORNER 32 // The size of one corner in bytes: 8 numbers with 4 bytes each.
#define ROOM (4 * 1024 * 1024) // The most bytes of corners we can draw at once.

static SDL_Window *window;
static SDL_GPUDevice *card;
static SDL_GPUGraphicsPipeline *recipe;
static SDL_GPUBuffer *corners;         // Corners, in the graphics card's own memory.
static SDL_GPUTransferBuffer *carrier; // Carries them there from ours.
static uint32_t corner_count;
static SDL_GPUTexture *picture; // The texture.
static SDL_GPUSampler *reader;  // How to read it: sharp squares, repeating.
static SDL_GPUTexture *canvas;  // We draw here first, then stretch it over the window.
static SDL_GPUTexture *depth;   // How far away each pixel of the canvas is, so near things hide far ones.
static uint32_t canvas_width, canvas_height;

static uint64_t last_time;
static float seconds, mouse_x, mouse_y;
static bool pressed[SDL_SCANCODE_COUNT];

static SDL_GPUShader *shader(const char *name, SDL_GPUShaderStage stage, uint32_t pictures) {
    SDL_GPUShaderCreateInfo info = {
        .code = (const uint8_t *)SHADERS, .code_size = SDL_strlen(SHADERS) + 1, .entrypoint = name, .format = SDL_GPU_SHADERFORMAT_MSL,
        .stage = stage, .num_uniform_buffers = 1, .num_samplers = pictures,
    };
    return SDL_CreateGPUShader(card, &info);
}

// The recipe tells the graphics card how to turn our corners into a picture.
static int make_recipe(void) {
    SDL_GPUShader *corner = shader("corner_shader", SDL_GPU_SHADERSTAGE_VERTEX, 0), *pixel = shader("pixel_shader", SDL_GPU_SHADERSTAGE_FRAGMENT, 1);
    if (!corner || !pixel) return 0;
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
        // Skip triangles that face away from us, as they're on the far side of something solid.
        .rasterizer_state = {.cull_mode = SDL_GPU_CULLMODE_BACK, .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE},
        .depth_stencil_state = {.enable_depth_test = true, .enable_depth_write = true, .compare_op = SDL_GPU_COMPAREOP_LESS},
        .target_info = {
            .color_target_descriptions = &paper, .num_color_targets = 1,
            .has_depth_stencil_target = true, .depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
        },
    };
    recipe = SDL_CreateGPUGraphicsPipeline(card, &info);
    SDL_ReleaseGPUShader(card, corner);
    SDL_ReleaseGPUShader(card, pixel);
    return recipe != NULL;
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
    corners = SDL_CreateGPUBuffer(card, &(SDL_GPUBufferCreateInfo){.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = ROOM});
    carrier = SDL_CreateGPUTransferBuffer(card, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = ROOM});
    reader = SDL_CreateGPUSampler(card, &(SDL_GPUSamplerCreateInfo){0});
    last_time = SDL_GetTicksNS();
    return corners && carrier && reader && make_recipe();
}

// Reads what happened since last time. Gives 0 once the window has been closed.
int32_t window_read(void) {
    uint64_t now = SDL_GetTicksNS();
    // After a long pause, carry on as if it was short, so that nothing leaps.
    seconds = SDL_min((now - last_time) / 1e9f, 0.1f);
    last_time = now;
    mouse_x = mouse_y = 0;
    SDL_zeroa(pressed);
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (event.type == SDL_EVENT_QUIT) return 0;
        if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) pressed[event.key.scancode] = true;
        // Hold a button and drag to look around. The pointer hides, so it can't run into an edge.
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) SDL_SetWindowRelativeMouseMode(window, true);
        if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) SDL_SetWindowRelativeMouseMode(window, false);
        if (event.type == SDL_EVENT_MOUSE_MOTION && event.motion.state) mouse_x += event.motion.xrel, mouse_y += event.motion.yrel;
    }
    return 1;
}

float window_seconds(void) { return seconds; }
float window_mouse_x(void) { return mouse_x; }
float window_mouse_y(void) { return mouse_y; }

// How wide the window is, compared to its height.
float window_shape(void) {
    int width = 16, height = 9;
    SDL_GetWindowSize(window, &width, &height);
    return (float)width / (float)SDL_max(height, 1);
}
int32_t window_height(void) {
    int width = 0, height = 0;
    SDL_GetWindowSizeInPixels(window, &width, &height);
    return height;
}

// Keys go by their names, such as "W" and "Left Shift".
static SDL_Scancode key(const uint8_t *name, size_t length) {
    char word[32] = {0};
    SDL_memcpy(word, name, SDL_min(length, sizeof word - 1));
    return SDL_GetScancodeFromName(word);
}
int32_t window_held(const uint8_t *name, size_t length) { return SDL_GetKeyboardState(NULL)[key(name, length)]; }
int32_t window_pressed(const uint8_t *name, size_t length) { return pressed[key(name, length)]; }

// Sends a texture to the graphics card. Each pixel is red, green, blue and 255.
void window_picture(const uint8_t *pixels, size_t count, uint32_t size) {
    if (count != (size_t)size * size * 4) return;
    picture = new_texture(size, size, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    SDL_GPUTransferBuffer *box = SDL_CreateGPUTransferBuffer(card, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = (uint32_t)count});
    SDL_memcpy(SDL_MapGPUTransferBuffer(card, box, false), pixels, count);
    SDL_UnmapGPUTransferBuffer(card, box);
    SDL_GPUCommandBuffer *jobs = SDL_AcquireGPUCommandBuffer(card);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(jobs);
    SDL_UploadToGPUTexture(copy, &(SDL_GPUTextureTransferInfo){.transfer_buffer = box}, &(SDL_GPUTextureRegion){.texture = picture, .w = size, .h = size, .d = 1}, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(jobs);
    SDL_ReleaseGPUTransferBuffer(card, box);
}

// Chooses the triangles to draw. Every three corners make one.
void window_triangles(const float *numbers, size_t count) {
    size_t size = SDL_min(count * 4, ROOM);
    corner_count = (uint32_t)(size / CORNER);
    void *box = SDL_MapGPUTransferBuffer(card, carrier, true);
    if (box) SDL_memcpy(box, numbers, size);
    SDL_UnmapGPUTransferBuffer(card, carrier);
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

// Draws the picture and shows it, once the screen is ready for it. `view` is the View in shaders.h.
void window_show(const float *view, size_t count) {
    if (count != 24 || !picture) return;
    // The graphics card works from a list of jobs. We write the list, then hand it over.
    SDL_GPUCommandBuffer *jobs = SDL_AcquireGPUCommandBuffer(card);
    if (!jobs) return;
    SDL_GPUTexture *screen = NULL;
    uint32_t width = 0, height = 0;
    SDL_WaitAndAcquireGPUSwapchainTexture(jobs, window, &screen, &width, &height);
    if (screen && corner_count && make_canvas((uint32_t)view[21], (uint32_t)view[22])) {
        // Job 1: send the corners over.
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(jobs);
        SDL_GPUTransferBufferLocation from = {.transfer_buffer = carrier};
        SDL_GPUBufferRegion to = {.buffer = corners, .size = corner_count * CORNER};
        SDL_UploadToGPUBuffer(copy, &from, &to, true);
        SDL_EndGPUCopyPass(copy);

        // Job 2: draw them on the canvas, which starts out as nothing but fog.
        SDL_PushGPUVertexUniformData(jobs, 0, view, 24 * 4);
        SDL_PushGPUFragmentUniformData(jobs, 0, view, 24 * 4);
        SDL_GPUColorTargetInfo paper = {
            .texture = canvas, .clear_color = {view[16], view[17], view[18], 1}, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE,
        };
        SDL_GPUDepthStencilTargetInfo far_away = {.texture = depth, .clear_depth = 1, .load_op = SDL_GPU_LOADOP_CLEAR};
        SDL_GPURenderPass *draw = SDL_BeginGPURenderPass(jobs, &paper, 1, &far_away);
        SDL_BindGPUGraphicsPipeline(draw, recipe);
        SDL_BindGPUVertexBuffers(draw, 0, &(SDL_GPUBufferBinding){.buffer = corners}, 1);
        SDL_BindGPUFragmentSamplers(draw, 0, &(SDL_GPUTextureSamplerBinding){.texture = picture, .sampler = reader}, 1);
        SDL_DrawGPUPrimitives(draw, corner_count, 1, 0, 0);
        SDL_EndGPURenderPass(draw);

        // Job 3: stretch the canvas over the window, keeping the pixels sharp.
        SDL_BlitGPUTexture(jobs, &(SDL_GPUBlitInfo){
            .source = {.texture = canvas, .w = canvas_width, .h = canvas_height}, .destination = {.texture = screen, .w = width, .h = height},
            .load_op = SDL_GPU_LOADOP_DONT_CARE, .filter = SDL_GPU_FILTER_NEAREST,
        });
    }
    SDL_SubmitGPUCommandBuffer(jobs);
    // A hidden window has no screen to wait for, so rest a little instead.
    if (!screen) SDL_Delay(10);
}

void window_close(void) { SDL_Quit(); }
