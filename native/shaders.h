// The shaders, in Metal's language. They make the PS1 look: corners that jump between whole pixels,
// textures that bend, light worked out only at corners, and 15-bit colour with a dither pattern.
static const char *SHADERS = R"(
#include <metal_stdlib>
using namespace metal;

struct Lamp { float4 at; float4 color; };
struct Frame {
    float4x4 vp;
    float4 eye;      // w: time
    float4 fog;      // w: where it starts
    float4 ambient;  // w: where it's solid
    float4 screen;   // width, height, style (0 PS1, 1 PS2), clouds
    float4 sun;      // the way to the sun; w: how many lamps
    float4 sun_color;
    float4 right, up, ahead, sky;
    Lamp lamps[16];
};
struct Draw { float4x4 place; float4 tint; float4 more; }; // more: own light, how clear of fog (plus 2 if unlit), tiles, highlight

struct In {
    float3 p [[attribute(0)]];
    float3 n [[attribute(1)]];
    float2 uv [[attribute(2)]];
    float4 color [[attribute(3)]];
};
struct Out {
    float4 at [[position]];
    float2 uv;
    float2 bent_uv [[center_no_perspective]];
    float4 color [[center_no_perspective]];
    float fog;
    float mark [[flat]];
};

vertex Out solid_vs(In in [[stage_in]], constant Frame &f [[buffer(0)]], constant Draw &d [[buffer(1)]]) {
    Out o;
    float4 world = d.place * float4(in.p, 1);
    float3 n = (d.place * float4(in.n, 0)).xyz;
    bool has_n = dot(in.n, in.n) > 0.01;
    n = has_n ? normalize(n) : float3(0);
    float3 light = float3(1);
    bool unlit = d.more.y > 1.5;
    if (!unlit) {
        light = f.ambient.rgb;
        light += f.sun_color.rgb * (has_n ? max(dot(n, f.sun.xyz), 0.0) : 0.6);
        for (int i = 0; i < int(f.sun.w); i++) {
            float3 to = f.lamps[i].at.xyz - world.xyz;
            float far = length(to);
            float k = saturate(1.0 - far / f.lamps[i].at.w);
            if (k <= 0) continue;
            float facing = has_n ? max(dot(n, to / max(far, 0.001)), 0.0) * 0.75 + 0.25 : 1.0;
            light += f.lamps[i].color.rgb * k * k * facing;
        }
    }
    light += d.more.x;
    o.at = f.vp * world;
    if (f.screen.z < 0.5 && o.at.w > 0) {
        float2 grid = f.screen.xy * 0.5;
        o.at.xy = floor(o.at.xy / o.at.w * grid + 0.5) / grid * o.at.w;
    }
    o.uv = in.uv * d.more.z;
    o.bent_uv = o.uv;
    o.color = float4(in.color.rgb * d.tint.rgb * light, in.color.a * d.tint.a);
    o.fog = saturate((distance(world.xyz, f.eye.xyz) - f.fog.w) / max(f.ambient.w - f.fog.w, 0.01)) ;
    // Things that are clear of the fog still have mist around their feet.
    o.fog *= 1.0 - (d.more.y - (unlit ? 2.0 : 0.0)) * smoothstep(-1.0, 7.0, world.y - f.eye.y);
    o.mark = d.more.w;
    return o;
}

static float3 retro(float3 c, float2 at, float style) {
    const float dither[16] = { -4, 0, -3, 1, 2, -2, 3, -1, -3, 1, -4, 0, 3, -1, 2, -2 };
    float d = dither[(int(at.y) & 3) * 4 + (int(at.x) & 3)];
    if (style > 0.5) return saturate(c + d / 1020.0);
    return floor(clamp(c * 255.0 + d, 0.0, 255.0) / 8.0) * 8.0 / 255.0;
}

fragment float4 solid_fs(Out in [[stage_in]], constant Frame &f [[buffer(0)]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]]) {
    float4 c = t.sample(s, f.screen.z < 0.5 ? in.bent_uv : in.uv);
    if (c.a < 0.5) discard_fragment();
    float3 rgb = mix(saturate(c.rgb * in.color.rgb), f.fog.rgb, in.fog);
    rgb = mix(rgb, float3(1.0, 0.62, 0.2), in.mark);
    return float4(retro(rgb, in.at.xy, f.screen.z), 1);
}

// Smoke, fire and other see-through things.
fragment float4 blend_fs(Out in [[stage_in]], constant Frame &f [[buffer(0)]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]]) {
    float4 c = t.sample(s, in.uv);
    float a = c.a * in.color.a;
    if (a < 0.02) discard_fragment();
    return float4(retro(mix(saturate(c.rgb * in.color.rgb), f.fog.rgb, in.fog), in.at.xy, f.screen.z), a);
}

fragment float4 glow_fs(Out in [[stage_in]], constant Frame &f [[buffer(0)]], texture2d<float> t [[texture(0)]], sampler s [[sampler(0)]]) {
    float4 c = t.sample(s, in.uv);
    float a = c.a * in.color.a * (1.0 - in.fog);
    return float4(retro(saturate(c.rgb * in.color.rgb * a), in.at.xy, f.screen.z), 1);
}

struct SkyOut { float4 at [[position]]; float2 spot; };

vertex SkyOut sky_vs(uint i [[vertex_id]]) {
    float2 p = float2(i == 1 ? 3 : -1, i == 2 ? 3 : -1);
    return { float4(p, 1, 1), p };
}

static float hash(float2 p) { return fract(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
static float soft(float2 p) {
    float2 i = floor(p), t = fract(p);
    t = t * t * (3 - 2 * t);
    return mix(mix(hash(i), hash(i + float2(1, 0)), t.x), mix(hash(i + float2(0, 1)), hash(i + 1), t.x), t.y);
}

fragment float4 sky_fs(SkyOut in [[stage_in]], constant Frame &f [[buffer(0)]]) {
    float3 way = normalize(f.ahead.xyz + f.right.xyz * in.spot.x * f.right.w + f.up.xyz * in.spot.y * f.up.w);
    float rise = max(way.y, 0.0);
    float3 c = mix(f.fog.rgb, f.sky.rgb, smoothstep(0.0, 0.7, rise));
    if (f.screen.w > 0 && way.y > 0.02) {
        // Where this line of sight meets a flat layer of cloud.
        float2 p = way.xz / way.y * float2(1.3, 0.8) + float2(f.eye.w * 0.03, f.eye.w * 0.015);
        float n = soft(p) * 0.6 + soft(p * 2.3) * 0.28 + soft(p * 5.1) * 0.12;
        c = mix(c, mix(f.sky.rgb * 0.55, f.sky.rgb * 1.7 + 0.08, smoothstep(0.35, 0.8, n)), f.screen.w * smoothstep(0.02, 0.35, rise));
    }
    return float4(retro(saturate(c), in.at.xy, f.screen.z), 1);
}
)";
