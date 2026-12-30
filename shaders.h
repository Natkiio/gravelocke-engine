// Shaders: tiny programs that run on the graphics card. They're in Metal, Apple's language for them.
static const char *SHADERS = R"(
#include <metal_stdlib>
using namespace metal;

struct Corner { float3 place [[attribute(0)]]; float3 color [[attribute(1)]]; };
struct Out { float4 place [[position]]; float3 color; };

// Runs once for each corner, and says where on the screen it goes.
vertex Out corner_shader(Corner in [[stage_in]]) {
    Out out;
    out.place = float4(in.place, 1);
    out.color = in.color;
    return out;
}

// Runs once for each pixel inside the triangle, and says what colour it is.
fragment float4 pixel_shader(Out in [[stage_in]]) { return float4(in.color, 1); }
)";
