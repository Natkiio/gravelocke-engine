// Draws the 3D picture with the graphics card. render.blood decides what goes in it.
#include "native.h"
#include "shaders.h"

SDL_GPUDevice *gpu;

#define FLOATS 12 // For each corner: position, normal, texture position, colour.
#define FRAME 184
#define TARGETS 256

typedef struct { SDL_GPUBuffer *buf; uint32_t count; } Mesh;
typedef struct { SDL_GPUTexture *tex; SDL_Texture *ui; } Picture;
// Target 0 is the main view. The others are small pictures of models.
typedef struct { SDL_GPUTexture *color, *depth; SDL_Texture *ui; uint32_t w, h; } Target;

static Mesh *meshes;
static uint32_t mesh_count;
static Picture *pictures;
static uint32_t picture_count;
static Target targets[TARGETS];
static SDL_GPUGraphicsPipeline *pipes[6]; // solid, both sides, see-through, glowing, lines, sky
static SDL_GPUSampler *sharp, *smooth;
static SDL_GPUBuffer *quads;
static uint32_t quad_room;

static SDL_GPUShader *shader(const char *name, bool is_vertex, int uniforms, int samplers) {
    SDL_GPUShaderCreateInfo i = {
        .code = (const Uint8 *)SHADERS, .code_size = strlen(SHADERS), .entrypoint = name, .format = SDL_GPU_SHADERFORMAT_MSL,
        .stage = is_vertex ? SDL_GPU_SHADERSTAGE_VERTEX : SDL_GPU_SHADERSTAGE_FRAGMENT,
        .num_uniform_buffers = uniforms, .num_samplers = samplers,
    };
    SDL_GPUShader *s = SDL_CreateGPUShader(gpu, &i);
    if (!s) SDL_Log("shader %s: %s", name, SDL_GetError());
    return s;
}

static SDL_GPUGraphicsPipeline *pipe_for(int kind) {
    static const char *names[] = {"solid_fs", "solid_fs", "blend_fs", "glow_fs", "solid_fs", "sky_fs"};
    bool sky = kind == 5, see_through = kind == 2 || kind == 3;
    SDL_GPUShader *vs = shader(sky ? "sky_vs" : "solid_vs", true, sky ? 0 : 2, 0);
    SDL_GPUShader *fs = shader(names[kind], false, 1, sky ? 0 : 1);
    if (!vs || !fs) return NULL;
    SDL_GPUVertexBufferDescription buf = {.slot = 0, .pitch = FLOATS * 4};
    SDL_GPUVertexAttribute at[] = {
        {0, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 0}, {1, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3, 12},
        {2, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, 24}, {3, 0, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, 32},
    };
    SDL_GPUColorTargetDescription color = {.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM};
    if (see_through) color.blend_state = (SDL_GPUColorTargetBlendState){
        .enable_blend = true, .color_blend_op = SDL_GPU_BLENDOP_ADD, .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
        .src_color_blendfactor = kind == 2 ? SDL_GPU_BLENDFACTOR_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE,
        .dst_color_blendfactor = kind == 2 ? SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA : SDL_GPU_BLENDFACTOR_ONE,
        .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO, .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
    };
    SDL_GPUGraphicsPipelineCreateInfo i = {
        .vertex_shader = vs, .fragment_shader = fs,
        .vertex_input_state = {&buf, sky ? 0 : 1, at, sky ? 0 : 4},
        .primitive_type = kind == 4 ? SDL_GPU_PRIMITIVETYPE_LINELIST : SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {.cull_mode = kind == 0 ? SDL_GPU_CULLMODE_BACK : SDL_GPU_CULLMODE_NONE, .front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE},
        .depth_stencil_state = {.compare_op = SDL_GPU_COMPAREOP_LESS_OR_EQUAL, .enable_depth_test = !sky, .enable_depth_write = !sky && !see_through},
        .target_info = {.color_target_descriptions = &color, .num_color_targets = 1, .depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT, .has_depth_stencil_target = true},
    };
    SDL_GPUGraphicsPipeline *p = SDL_CreateGPUGraphicsPipeline(gpu, &i);
    if (!p) SDL_Log("pipeline %d: %s", kind, SDL_GetError());
    SDL_ReleaseGPUShader(gpu, vs);
    SDL_ReleaseGPUShader(gpu, fs);
    return p;
}

// Copies bytes to the graphics card, into a buffer or a texture.
static void upload(const void *data, uint32_t size, SDL_GPUBuffer *buf, SDL_GPUTexture *tex, uint32_t w, uint32_t h) {
    SDL_GPUTransferBufferCreateInfo i = {.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = size};
    SDL_GPUTransferBuffer *t = SDL_CreateGPUTransferBuffer(gpu, &i);
    if (!t) return;
    void *to = SDL_MapGPUTransferBuffer(gpu, t, false);
    if (to) memcpy(to, data, size);
    SDL_UnmapGPUTransferBuffer(gpu, t);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(cmd);
    if (buf) SDL_UploadToGPUBuffer(pass, &(SDL_GPUTransferBufferLocation){t, 0}, &(SDL_GPUBufferRegion){buf, 0, size}, true);
    else SDL_UploadToGPUTexture(pass, &(SDL_GPUTextureTransferInfo){.transfer_buffer = t}, &(SDL_GPUTextureRegion){.texture = tex, .w = w, .h = h, .d = 1}, false);
    SDL_EndGPUCopyPass(pass);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(gpu, t);
}

static SDL_GPUTexture *new_texture(uint32_t w, uint32_t h, SDL_GPUTextureFormat f, SDL_GPUTextureUsageFlags use) {
    SDL_GPUTextureCreateInfo i = {.type = SDL_GPU_TEXTURETYPE_2D, .format = f, .usage = use, .width = w, .height = h, .layer_count_or_depth = 1, .num_levels = 1};
    return SDL_CreateGPUTexture(gpu, &i);
}

// Lets the panels show a texture that lives on the graphics card.
static SDL_Texture *for_panels(SDL_GPUTexture *t, uint32_t w, uint32_t h) {
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_TEXTURE_CREATE_GPU_TEXTURE_POINTER, t);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_WIDTH_NUMBER, w);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_HEIGHT_NUMBER, h);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_FORMAT_NUMBER, SDL_PIXELFORMAT_RGBA32);
    SDL_SetNumberProperty(p, SDL_PROP_TEXTURE_CREATE_ACCESS_NUMBER, SDL_TEXTUREACCESS_STATIC);
    SDL_Texture *out = SDL_CreateTextureWithProperties(ren, p);
    SDL_DestroyProperties(p);
    if (out) SDL_SetTextureScaleMode(out, SDL_SCALEMODE_NEAREST);
    return out;
}

static uint32_t set_picture(uint32_t id, const void *px, uint32_t w, uint32_t h) {
    if (id >= picture_count) {
        id = picture_count++;
        pictures = SDL_realloc(pictures, picture_count * sizeof(Picture));
    } else {
        if (pictures[id].ui) SDL_DestroyTexture(pictures[id].ui);
        SDL_ReleaseGPUTexture(gpu, pictures[id].tex);
    }
    pictures[id].tex = new_texture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    upload(px, w * h * 4, NULL, pictures[id].tex, w, h);
    pictures[id].ui = for_panels(pictures[id].tex, w, h);
    return id;
}

int gfx_start(void) {
    for (int k = 0; k < 6; k++) if (!(pipes[k] = pipe_for(k))) return 0;
    SDL_GPUSamplerCreateInfo s = {.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_REPEAT, .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_REPEAT};
    sharp = SDL_CreateGPUSampler(gpu, &s);
    s.min_filter = s.mag_filter = SDL_GPU_FILTER_LINEAR;
    smooth = SDL_CreateGPUSampler(gpu, &s);
    // Picture 0 is plain white, for things with no texture.
    uint32_t white = 0xFFFFFFFF;
    set_picture(0, &white, 1, 1);
    return 1;
}

static uint8_t holes[4096];

// Which parts of the picture loaded last are see-through, on a grid of 64 by 64. 0 is a hole.
void gfx_holes(uint8_t *out, size_t n) { memcpy(out, holes, n < sizeof holes ? n : sizeof holes); }

// Loads a PNG or BMP file. Gives its number, or 0 if it can't be read. Pass an old number to replace it.
uint32_t gfx_texture(const uint8_t *path, size_t n, uint32_t id) {
    char file[1024];
    take_text(file, sizeof file, path, n);
    SDL_Surface *raw = SDL_LoadSurface(file);
    if (!raw) return 0;
    SDL_Surface *s = SDL_ConvertSurface(raw, SDL_PIXELFORMAT_RGBA32);
    SDL_DestroySurface(raw);
    if (!s) return 0;
    uint8_t *px = SDL_malloc(s->w * s->h * 4);
    for (int y = 0; y < s->h; y++) memcpy(px + y * s->w * 4, (uint8_t *)s->pixels + y * s->pitch, s->w * 4);
    for (int i = 0; i < 4096; i++) holes[i] = px[((i / 64) * s->h / 64 * s->w + (i % 64) * s->w / 64) * 4 + 3];
    id = set_picture(id ? id : UINT32_MAX, px, s->w, s->h);
    SDL_free(px);
    SDL_DestroySurface(s);
    return id;
}

// Sends a shape to the graphics card and gives its number.
uint32_t gfx_mesh(const float *v, size_t n) {
    Mesh m = {NULL, (uint32_t)(n / FLOATS)};
    if (m.count) {
        SDL_GPUBufferCreateInfo i = {.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = m.count * FLOATS * 4};
        m.buf = SDL_CreateGPUBuffer(gpu, &i);
        upload(v, i.size, m.buf, NULL, 0, 0);
    }
    uint32_t id = 0;
    while (id < mesh_count && meshes[id].buf) id++;
    if (id == mesh_count) meshes = SDL_realloc(meshes, ++mesh_count * sizeof(Mesh));
    meshes[id] = m;
    return id;
}

void gfx_forget_mesh(uint32_t id) {
    if (id < mesh_count && meshes[id].buf) {
        SDL_ReleaseGPUBuffer(gpu, meshes[id].buf);
        meshes[id].buf = NULL;
    }
}

static bool ready_target(uint32_t n, uint32_t w, uint32_t h) {
    if (n >= TARGETS || !w || !h) return false;
    Target *t = &targets[n];
    if (t->w == w && t->h == h) return true;
    if (t->ui) SDL_DestroyTexture(t->ui);
    if (t->color) SDL_ReleaseGPUTexture(gpu, t->color);
    if (t->depth) SDL_ReleaseGPUTexture(gpu, t->depth);
    t->color = new_texture(w, h, SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM, SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
    t->depth = new_texture(w, h, SDL_GPU_TEXTUREFORMAT_D32_FLOAT, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET);
    t->ui = for_panels(t->color, w, h);
    t->w = w, t->h = h;
    return t->ui != NULL;
}

SDL_Texture *gfx_picture(uint32_t id) { return id < picture_count ? pictures[id].ui : NULL; }

SDL_Texture *gfx_view(uint32_t n, float *w, float *h) {
    if (n >= TARGETS || !targets[n].ui) return NULL;
    *w = targets[n].w, *h = targets[n].h;
    return targets[n].ui;
}

// Draws one picture. `frame` is the Frame struct in shaders.h. Each draw is 27 numbers: mesh, texture,
// kind, then the Draw struct. `corners` are flat pictures and particles for this frame only, and each
// batch of them is 6 numbers: texture, kind, first corner, how many, own light, unlit.
void gfx_draw(uint32_t target, const float *frame, size_t frame_n, const float *draws, size_t draw_n,
              const float *corners, size_t corner_n, const float *batches, size_t batch_n) {
    if (frame_n != FRAME || !ready_target(target, (uint32_t)frame[28], (uint32_t)frame[29])) return;
    if (corner_n) {
        uint32_t size = (uint32_t)corner_n * 4;
        if (size > quad_room) {
            if (quads) SDL_ReleaseGPUBuffer(gpu, quads);
            quad_room = size * 2;
            SDL_GPUBufferCreateInfo i = {.usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = quad_room};
            quads = SDL_CreateGPUBuffer(gpu, &i);
        }
        upload(corners, size, quads, NULL, 0, 0);
    }
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(gpu);
    if (!cmd) return;
    SDL_GPUColorTargetInfo color = {.texture = targets[target].color, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE, .cycle = true};
    SDL_GPUDepthStencilTargetInfo depth = {.texture = targets[target].depth, .clear_depth = 1, .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_DONT_CARE, .cycle = true};
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &color, 1, &depth);
    SDL_PushGPUVertexUniformData(cmd, 0, frame, FRAME * 4);
    SDL_PushGPUFragmentUniformData(cmd, 0, frame, FRAME * 4);
    SDL_BindGPUGraphicsPipeline(pass, pipes[5]);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_GPUSampler *sampler = frame[30] < 0.5f ? sharp : smooth;
    // Solid things first, then see-through ones over them.
    for (int round = 0; round < 2; round++) {
        int bound = -1;
        for (size_t i = 0; i + 27 <= draw_n; i += 27) {
            const float *d = draws + i;
            uint32_t mesh = (uint32_t)d[0], tex = (uint32_t)d[1];
            int kind = (int)d[2];
            if (kind < 0 || kind > 4 || (kind == 2 || kind == 3) != (round == 1)) continue;
            if (mesh >= mesh_count || !meshes[mesh].buf) continue;
            if (tex >= picture_count) tex = 0;
            if (kind != bound) SDL_BindGPUGraphicsPipeline(pass, pipes[bound = kind]);
            SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){meshes[mesh].buf, 0}, 1);
            SDL_BindGPUFragmentSamplers(pass, 0, &(SDL_GPUTextureSamplerBinding){pictures[tex].tex, sampler}, 1);
            SDL_PushGPUVertexUniformData(cmd, 1, d + 3, 24 * 4);
            SDL_DrawGPUPrimitives(pass, meshes[mesh].count, 1, 0, 0);
        }
        for (size_t i = 0; corner_n && i + 6 <= batch_n; i += 6) {
            const float *b = batches + i;
            uint32_t tex = (uint32_t)b[0];
            int kind = (int)b[1];
            if (kind < 0 || kind > 3 || (kind == 2 || kind == 3) != (round == 1)) continue;
            if (tex >= picture_count) tex = 0;
            float d[24] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, b[4], b[5], 1, 0};
            if (kind != bound) SDL_BindGPUGraphicsPipeline(pass, pipes[bound = kind]);
            SDL_BindGPUVertexBuffers(pass, 0, &(SDL_GPUBufferBinding){quads, 0}, 1);
            SDL_BindGPUFragmentSamplers(pass, 0, &(SDL_GPUTextureSamplerBinding){pictures[tex].tex, sampler}, 1);
            SDL_PushGPUVertexUniformData(cmd, 1, d, sizeof d);
            SDL_DrawGPUPrimitives(pass, (uint32_t)b[3], 1, (uint32_t)b[2], 0);
        }
    }
    SDL_EndGPURenderPass(pass);
    SDL_SubmitGPUCommandBuffer(cmd);
}
