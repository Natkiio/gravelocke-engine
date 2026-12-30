// Shaders: tiny programs that run on the graphics card. They're in Metal, Apple's language for them.
static const char *SHADERS = R"(
#include <metal_stdlib>
using namespace metal;

// Must match Camera.numbers in camera.blood.
struct View {
    float4 eye;     // Where the camera is, and the nearest distance it can see.
    float4 right;   // The camera's right, and how much it can see that way.
    float4 up;      // The camera's up, and how much it can see that way.
    float4 ahead;   // Where it's looking, and the furthest distance it can see.
    float4 fog;     // The fog's colour, and how far away it starts.
    float4 more;    // Where the fog is solid, the picture's width and height, and 1 for the PS1 look.
};

struct Corner {
    float3 place [[attribute(0)]];
    float2 spot [[attribute(1)]]; // Where it is on the texture.
    float3 color [[attribute(2)]];
};

struct Out {
    float4 place [[position]];
    float2 spot;
    float2 bent_spot [[center_no_perspective]]; // The PS1 way, which ignores distance.
    float3 color;
    float fog;
};

// Runs once for each corner, and says where on the screen it goes.
vertex Out corner_shader(Corner in [[stage_in]], constant View &v [[buffer(0)]]) {
    Out out;
    float3 from_eye = in.place - v.eye.xyz;
    float x = dot(from_eye, v.right.xyz), y = dot(from_eye, v.up.xyz), distance = dot(from_eye, v.ahead.xyz);
    float near = v.eye.w, far = v.ahead.w;

    // The graphics card divides everything by the last number. That's what makes far things small.
    out.place = float4(x / v.right.w, y / v.up.w, (distance - near) * far / (far - near), distance);

    // The PS1 could only put corners on whole pixels, so things wobble as they move.
    if (v.more.w > 0.5 && distance > near) {
        float2 half_size = v.more.yz * 0.5;
        out.place.xy = floor(out.place.xy / distance * half_size + 0.5) / half_size * distance;
    }
    out.spot = in.spot;
    out.bent_spot = in.spot;
    out.color = in.color;
    out.fog = saturate((length(from_eye) - v.fog.w) / (v.more.x - v.fog.w));
    return out;
}

// Runs once for each pixel, and says what colour it is.
fragment float4 pixel_shader(Out in [[stage_in]], constant View &v [[buffer(0)]], texture2d<float> picture [[texture(0)]], sampler reader [[sampler(0)]]) {
    bool ps1 = v.more.w > 0.5;
    float4 paint = picture.sample(reader, ps1 ? in.bent_spot : in.spot);
    // See-through parts of a texture are holes, for things like fences and leaves.
    if (paint.a < 0.5) discard_fragment();
    float3 color = paint.rgb * in.color;
    color = mix(color, v.fog.rgb, in.fog);
    if (ps1) {
        // The PS1 had 32 levels of each colour. It hid the steps between them with this pattern.
        const float pattern[16] = { -4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2 };
        float nudge = pattern[(int(in.place.y) & 3) * 4 + (int(in.place.x) & 3)];
        color = floor(clamp(color * 255.0 + nudge, 0.0, 255.0) / 8.0) / 31.0;
    }
    return float4(color, 1);
}

// The editor's panels are flat, so their corners are already places in the window.
vertex Out panel_corner_shader(Corner in [[stage_in]], constant float4 &window_size [[buffer(0)]]) {
    Out out = {};
    out.place = float4(in.place.x / window_size.x * 2 - 1, 1 - in.place.y / window_size.y * 2, 0, 1);
    out.spot = in.spot;
    out.color = in.color;
    return out;
}

// A letter is a piece of the font's picture. Plain boxes have a spot below 0, which means no picture.
fragment float4 panel_pixel_shader(Out in [[stage_in]], texture2d<float> font [[texture(0)]], sampler reader [[sampler(0)]]) {
    return float4(in.color, in.spot.x < 0 ? 1.0 : font.sample(reader, in.spot).a);
}
)";
