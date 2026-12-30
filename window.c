// The window and the graphics card. Blood can't talk to either itself, so SDL does it, and this file
// sits in between.
#include <SDL3/SDL.h>
#include "shaders.h"

#define CORNER 24 // The size of one corner: x, y, z, red, green and blue, with 4 bytes each.
#define ROOM (1024 * 1024) // The most bytes of corners we can draw at once.

static SDL_Window *window;
static SDL_GPUDevice *card;
static SDL_GPUGraphicsPipeline *recipe;
static SDL_GPUBuffer *corners;         // Corners, in the graphics card's own memory.
static SDL_GPUTransferBuffer *carrier; // Carries them there from ours.
static uint32_t corner_count;
static SDL_FColor background;

static SDL_GPUShader *shader(const char *name, SDL_GPUShaderStage stage) {
    SDL_GPUShaderCreateInfo info = {
        .code = (const uint8_t *)SHADERS, .code_size = SDL_strlen(SHADERS) + 1, .entrypoint = name, .format = SDL_GPU_SHADERFORMAT_MSL, .stage = stage,
    };
    return SDL_CreateGPUShader(card, &info);
}

// The recipe tells the graphics card how to turn our corners into a picture.
static int make_recipe(void) {
    SDL_GPUShader *corner = shader("corner_shader", SDL_GPU_SHADERSTAGE_VERTEX), *pixel = shader("pixel_shader", SDL_GPU_SHADERSTAGE_FRAGMENT);
    if (!corner || !pixel) return 0;
    SDL_GPUVertexBufferDescription list = {.slot = 0, .pitch = CORNER, .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX};
    SDL_GPUVertexAttribute parts[] = {
        {.location = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 0},  // Its place.
        {.location = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, .offset = 12}, // Its colour.
    };
    SDL_GPUColorTargetDescription screen = {.format = SDL_GetGPUSwapchainTextureFormat(card, window)};
    SDL_GPUGraphicsPipelineCreateInfo info = {
        .vertex_shader = corner,
        .fragment_shader = pixel,
        .vertex_input_state = {.vertex_buffer_descriptions = &list, .num_vertex_buffers = 1, .vertex_attributes = parts, .num_vertex_attributes = 2},
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .target_info = {.color_target_descriptions = &screen, .num_color_targets = 1},
    };
    recipe = SDL_CreateGPUGraphicsPipeline(card, &info);
    SDL_ReleaseGPUShader(card, corner);
    SDL_ReleaseGPUShader(card, pixel);
    return recipe != NULL;
}

// Opens the window. Gives 1 if it worked, or 0 if it didn't.
int32_t window_open(int32_t width, int32_t height) {
    if (!SDL_Init(SDL_INIT_VIDEO)) return 0;
    window = SDL_CreateWindow("Gravelocke", width, height, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    card = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_MSL, false, NULL);
    if (!window || !card || !SDL_ClaimWindowForGPUDevice(card, window)) return 0;
    corners = SDL_CreateGPUBuffer(card, &(SDL_GPUBufferCreateInfo){.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = ROOM});
    carrier = SDL_CreateGPUTransferBuffer(card, &(SDL_GPUTransferBufferCreateInfo){.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = ROOM});
    return corners && carrier && make_recipe();
}

// Reads what happened since last time. Gives 0 once the window has been closed.
int32_t window_read(void) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) if (event.type == SDL_EVENT_QUIT) return 0;
    return 1;
}

// Chooses the colour behind everything. Each part goes from 0 to 255.
void window_fill(uint8_t red, uint8_t green, uint8_t blue) { background = (SDL_FColor){red / 255.0f, green / 255.0f, blue / 255.0f, 1}; }

// Chooses the triangles to draw. Every three corners make one.
void window_triangles(const float *numbers, size_t count) {
    size_t size = SDL_min(count * 4, ROOM);
    corner_count = (uint32_t)(size / CORNER);
    void *box = SDL_MapGPUTransferBuffer(card, carrier, true);
    if (box) SDL_memcpy(box, numbers, size);
    SDL_UnmapGPUTransferBuffer(card, carrier);
}

// Draws the picture and shows it, once the screen is ready for it.
void window_show(void) {
    // The graphics card works from a list of jobs. We write the list, then hand it over.
    SDL_GPUCommandBuffer *jobs = SDL_AcquireGPUCommandBuffer(card);
    if (!jobs) return;
    if (corner_count) {
        SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(jobs);
        SDL_GPUTransferBufferLocation from = {.transfer_buffer = carrier};
        SDL_GPUBufferRegion to = {.buffer = corners, .size = corner_count * CORNER};
        SDL_UploadToGPUBuffer(copy, &from, &to, true);
        SDL_EndGPUCopyPass(copy);
    }
    SDL_GPUTexture *screen = NULL;
    SDL_WaitAndAcquireGPUSwapchainTexture(jobs, window, &screen, NULL, NULL);
    if (screen) {
        SDL_GPUColorTargetInfo paper = {.texture = screen, .clear_color = background, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE};
        SDL_GPURenderPass *draw = SDL_BeginGPURenderPass(jobs, &paper, 1, NULL);
        SDL_BindGPUGraphicsPipeline(draw, recipe);
        SDL_BindGPUVertexBuffers(draw, 0, &(SDL_GPUBufferBinding){.buffer = corners}, 1);
        SDL_DrawGPUPrimitives(draw, corner_count, 1, 0, 0);
        SDL_EndGPURenderPass(draw);
    }
    SDL_SubmitGPUCommandBuffer(jobs);
    // A hidden window has no screen to wait for, so rest a little instead.
    if (!screen) SDL_Delay(10);
}

void window_close(void) { SDL_Quit(); }
