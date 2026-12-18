#include "atlas_shared.h"
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
struct AtlasUniforms {
    float2 to_clip;
    float edge_delta;
    uint first_sibling;
};
[[vk::binding(0,0)]] ConstantBuffer<AtlasUniforms> root;
#ifndef PETAFAB_WEBGL
[[vk::binding(1,0)]] StructuredBuffer<Quad> quadBuffer;
#endif
[[vk::binding(2,0)]] Texture2DArray<float4> glyphPages;
[[vk::binding(3,0)]] SamplerState glyphSampler;
[[vk::binding(4,0)]] Texture2D<float4> imagePage;
[[vk::binding(5,0)]] SamplerState imageSampler;
[[vk::binding(6,0)]] Texture2D<uint4> pathData;
float4 pathWord(uint index) {
    return asfloat(pathData.Load(int3(index & 1023u, index >> 10, 0)));
}
#else
#include <NoGraphicsAPI/shader.slang>
GPU_ROOT(AtlasRoot, root);
#endif

struct Vertex {
    float4 position : SV_Position;
    float2 pixel : TEXCOORD0;
    float2 uv : TEXCOORD1;
#ifdef PETAFAB_WEBGL
    nointerpolation float4 bounds : TEXCOORD2;
    nointerpolation float4 uvRect : TEXCOORD3;
    nointerpolation float4 fill : TEXCOORD4;
    nointerpolation float4 stroke : TEXCOORD5;
    nointerpolation float2 shape : TEXCOORD6;
    nointerpolation uint2 material : TEXCOORD7;
#else
    nointerpolation uint id : TEXCOORD2;
#endif
};

#ifdef PETAFAB_WEBGL
struct AtlasInstance {
    [[vk::location(0)]] float4 bounds : TEXCOORD0;
    [[vk::location(1)]] float4 uvRect : TEXCOORD1;
    [[vk::location(2)]] float4 fill : TEXCOORD2;
    [[vk::location(3)]] float4 stroke : TEXCOORD3;
    [[vk::location(4)]] float2 shape : TEXCOORD4;
    [[vk::location(5)]] uint2 material : TEXCOORD5;
    [[vk::location(6)]] float2 corner : TEXCOORD6;
};

Quad instanceQuad(float4 bounds, float4 uv, float4 fill, float4 stroke, float2 shape, uint2 material) {
    Quad q = {bounds, uv, fill, stroke, shape.x, shape.y, material.x, material.y};
    return q;
}
#else
Quad displayedQuad(uint id) {
#ifdef PETAFAB_WEBGPU
    Quad q = quadBuffer[id];
#else
    Quad q = root.quads[id];
#endif
    if (id == 0) q.bounds.w += root.edge_delta;
    if (id >= root.first_sibling) q.bounds.yw += root.edge_delta;
    return q;
}
#endif

[shader("vertex")]
#ifdef PETAFAB_WEBGL
Vertex vertexMain(AtlasInstance v) {
    Quad q = instanceQuad(v.bounds, v.uvRect, v.fill, v.stroke, v.shape, v.material);
    float2 corner = v.corner;
    float2 translation = float2(0,0);
#else
Vertex vertexMain(uint vertex : SV_VertexID, uint id : SV_InstanceID) {
    static const float2 corners[6] = {float2(0,0),float2(1,0),float2(1,1),float2(0,0),float2(1,1),float2(0,1)};
    float2 translation = float2(0,0);
#ifndef PETAFAB_WEBGPU
    if (root.placements != nullptr) {
        QuadPlacement p = root.placements[id];
        id = p.slot;
        translation = float2(p.x,p.y) + root.translation;
    }
#endif
    Quad q = displayedQuad(id);
    float2 corner = corners[vertex];
#endif
    float pad = (q.textured == atlasGlyph || q.textured == atlasShimmerGlyph || q.textured == atlasSurfaceGlyph || q.textured == atlasImage || q.textured == atlasSurfacePath || q.textured == atlasPath) ? 0.0 : 1.0;
    if (q.textured == atlasShadow) pad = 3.0 * q.uv.x + 1.0;
    uint tag = q.textured & 31u;
    if (tag == atlasGradientGlyph || tag == atlasGradientPath) pad = 0;
    Vertex o;
    o.pixel = lerp(q.bounds.xy-pad, q.bounds.zw+pad, corner);
    o.position = float4((o.pixel + translation) * root.to_clip - 1, 0, 1);
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
    o.position.y = -o.position.y;
#endif
    o.uv = lerp(q.uv.xy, q.uv.zw, corner);
#ifdef PETAFAB_WEBGL
    o.bounds = q.bounds;
    o.uvRect = q.uv;
    o.fill = q.fill;
    o.stroke = q.stroke;
    o.shape = v.shape;
    o.material = v.material;
#else
    o.id = id;
#endif
    return o;
}

float distanceToLine(float2 point, float2 start, float2 end) {
    float2 line = end - start;
    return length(point - start - line * saturate(dot(point - start, line) / dot(line, line)));
}

// Minification or fractional display scale changes the logical area covered by one pixel.
float rectCoverage(float2 pixelMin, float2 pixelMax, float2 pixelWidth, float2 rectMin, float2 rectMax) {
    float2 overlap = saturate((min(pixelMax, rectMax) - max(pixelMin, rectMin)) / pixelWidth);
    return overlap.x * overlap.y;
}

// Approximate the standard normal CDF for an analytic box blur. gpui-component
// specifies shadow blur as a standard deviation in logical scene units.
float normalCDF(float x) {
    float a=abs(x)*0.70710678;
    float t=1.0/(1.0+a*(0.278393+a*(0.230389+a*(0.000972+a*0.078108))));
    float tail=0.5*t*t*t*t;
    return x<0.0 ? tail : 1.0-tail;
}

float roundedShadow(float2 p,float2 halfSize,float radius,float sigma) {
    float2 d=abs(p);
    float r=min(radius,min(halfSize.x,halfSize.y));
    if (d.x<halfSize.x-r-3.0*sigma || d.y<halfSize.y-r-3.0*sigma || r==0.0) {
        return (normalCDF((halfSize.x-p.x)/sigma)-normalCDF((-halfSize.x-p.x)/sigma)) *
               (normalCDF((halfSize.y-p.y)/sigma)-normalCDF((-halfSize.y-p.y)/sigma));
    }
    // At a corner integrate four horizontal rounded-rectangle cross sections.
    float from=max(p.y-3.0*sigma,-halfSize.y), to=min(p.y+3.0*sigma,halfSize.y);
    float dy=max(0.0,to-from)*0.25, sum=0.0;
    [unroll] for (int n=0;n<4;++n) {
        float y=from+(float(n)+0.5)*dy;
        float edge=max(0.0,abs(y)-halfSize.y+r);
        float w=halfSize.x-r+sqrt(max(0.0,r*r-edge*edge));
        float xMask=normalCDF((w-p.x)/sigma)-normalCDF((-w-p.x)/sigma);
        float normalized=(y-p.y)/sigma;
        sum+=xMask*exp(-0.5*normalized*normalized);
    }
    return saturate(sum*dy*0.39894228/sigma);
}

// Signed edge distances in logical pixels or normalized shape coordinates.
float roundedDistance(Quad q, float2 pixel) {
    float2 halfSize = (q.bounds.zw - q.bounds.xy) * 0.5;
    float r = min(q.radius, min(halfSize.x, halfSize.y));
    float2 d = abs(pixel - q.bounds.xy - halfSize) - halfSize + r;
    return length(max(d, 0)) + min(max(d.x, d.y), 0) - r;
}

float2 bandDistances(Quad q, float2 pixel) {
    float2 p = (pixel - q.bounds.xy) / max(q.bounds.zw - q.bounds.xy, 0.0001);
    return float2(p.y - lerp(q.uv.x, q.uv.y, saturate(p.x)),
                  lerp(q.uv.z, q.uv.w, saturate(p.x)) - p.y);
}

float2 arcDistances(Quad q, float2 pixel) {
    float2 halfSize = 0.5 * (q.bounds.zw - q.bounds.xy);
    float2 p = pixel - q.bounds.xy - halfSize;
    float r = min(halfSize.x, halfSize.y);
    float halfStroke = 0.5 * min(q.border, r);
    float start = dot(p, q.uv.xy), end = dot(p, q.uv.zw);
    return float2(abs(length(p) - (r - halfStroke)) - halfStroke,
                  q.radius > 0.5 ? max(start, end) : min(start, end));
}

float checkDistance(Quad q, float2 pixel) {
    float2 p = (pixel - q.bounds.xy) / max(q.bounds.zw - q.bounds.xy, 0.001);
    float2 join = float2(0.43, 0.7);
    return min(distanceToLine(p, float2(0.18, 0.47), join),
               distanceToLine(p, join, float2(0.84, 0.28))) - 0.075;
}

#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
// WebGPU requires uniform control flow for screen-space derivatives. Take the
// pixel footprint before material selection, then sample the selected distance
// field a physical pixel away along each axis.
#define EDGE_WIDTH(field, value) (abs(field(q, i.pixel + float2(pixelStep.x, 0)) - (value)) + abs(field(q, i.pixel + float2(0, pixelStep.y)) - (value)))
#else
#define EDGE_WIDTH(field, value) fwidth(value)
#endif

#include "slug.slang"
#include "surface.slang"

float glyphMask(uint page, float2 uv, bool filtered) {
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
    return glyphPages.SampleLevel(glyphSampler, float3(uv, float(page)), 0).r;
#else
    Texture2D<float4> tex = gpu_texture<Texture2D<float4>>(gpu_nonuniform_index(page));
    if (filtered) return tex.SampleLevel(gpu_sampler(1), uv, 0).r;
    return tex.SampleLevel(gpu_sampler(0), uv, 0).r;
#endif
}

float3 unpackRGB(float word) {
    uint c = uint(word);
    return float3(c >> 16u, (c >> 8u) & 255u, c & 255u) / 255.0;
}

float3 rampColor(Quad q, float2 pixel, bool ink) {
    uint slot = (q.textured >> 5u) & 31u;
    float angle = float((q.textured >> 10u) & 4095u) * (6.28318530718 / 4096.0);
    float stop = float(q.textured >> 22u) * .001;
    float2 axis = float2(cos(angle), sin(angle));
    float2 span = max(ink ? float2(q.fill.w, q.fill.w) : q.bounds.zw-q.bounds.xy, .001);
    float2 center = ink ? float2(q.radius, q.border) : (q.bounds.zw + q.bounds.xy) * .5;
    float2 p = pixel - center;
    float3 a = unpackRGB(q.fill.x), b = unpackRGB(q.fill.y), c = unpackRGB(q.fill.z);
#ifdef GOO_PUBLISHED_PAINT
    if (slot >= 3u) return gooPaint(slot - 2u, p / span + .5, angle, stop, a, b, c);
#endif
    float t;
    if (slot == 0u) t = saturate(.5 + dot(p,axis) / dot(span,abs(axis)));
    else if (slot == 1u) t = saturate(length(p/span - .18*axis)*1.45);
    else t = fract((atan2(p.y,p.x + 1e-6) - angle) / 6.28318530718);
    return t < stop ? lerp(a,b,t/max(stop,.0001)) : lerp(b,c,(t-stop)/max(1-stop,.0001));
}

float3 backdrop(uint page, float2 pos) {
    float2 uv = saturate(pos * root.to_clip * .5);
#ifdef PETAFAB_WEBGL
    uv.y = 1.0 - uv.y;
#endif
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
    return imagePage.SampleLevel(imageSampler,uv,0).rgb;
#else
    Texture2D<float4> tex = gpu_texture<Texture2D<float4>>(gpu_nonuniform_index(page));
    return tex.SampleLevel(gpu_sampler(1),uv,0).rgb;
#endif
}

// Equal mass samples of a Gaussian disk in logical pixels. Keep the
// snapshot in screen space across nested clips and density changes.
float3 frosted(Quad q, float2 p) {
    if (q.uv.x <= 0) return backdrop(q.page,p);
    float3 sum = 0;
    float2 dir = float2(1,0);
    for (int k=0; k<64; ++k) {
        float radius = sqrt(-2.0*log(1.0-(float(k)+.5)/64.0));
        sum += backdrop(q.page,p + dir*(radius*q.uv.x));
        dir = -.737368879*dir + .675490294*float2(-dir.y,dir.x);
    }
    return sum / 64.0;
}

[shader("fragment")]
float4 fragmentMain(Vertex i) : SV_Target0 {
    float2 pixelStep = fwidth(i.pixel);
#ifdef PETAFAB_WEBGL
    Quad q = instanceQuad(i.bounds, i.uvRect, i.fill, i.stroke, i.shape, i.material);
#else
    Quad q = displayedQuad(i.id);
#endif
    uint tag = q.textured & 31u;
    if (tag == atlasGradientGlyph || tag == atlasGradientPath) {
        float2 units = max(abs(q.uv.zw-q.uv.xy) * pixelStep / max(q.bounds.zw-q.bounds.xy,.0001), .000001);
        float mask;
        if (tag == atlasGradientPath) mask = slugCoverage(q.page,q.stroke,i.uv,1.0/units);
        else mask = glyphMask(q.page,i.uv,false);
        return float4(rampColor(q,i.pixel,true)*mask,mask);
    }
    if (tag == atlasGradient || tag == atlasInset || tag == atlasGlass) {
        float d = roundedDistance(q,i.pixel);
        float aa = max(EDGE_WIDTH(roundedDistance,d),.001);
        float mask = saturate(.5-d/aa);
        if (tag == atlasGradient) {
            if (q.border > 0) mask -= saturate(.5-(d+q.border)/aa);
            return float4(rampColor(q,i.pixel,false)*mask,mask);
        }
        if (tag == atlasInset) {
            if (q.uv.x <= 0) return 0;
            float2 halfSize = (q.bounds.zw-q.bounds.xy)*.5;
            float core = roundedShadow(i.pixel-q.bounds.xy-halfSize,halfSize,q.radius,q.uv.x);
            return q.fill * (mask*(1.0-core));
        }
        if (mask <= 0) return 0;
        float3 col = q.fill.rgb + (1-q.fill.a)*frosted(q,i.pixel);
        return float4(col*mask,mask);
    }
    if (q.textured == atlasPath) return q.fill * slugCoverage(q.page, q.stroke, i.uv, float2(q.border > 0 ? q.border : q.radius, q.radius) / pixelStep);
    if (q.textured == atlasSurfacePath) {
        float2 units = max(abs(q.uv.zw-q.uv.xy) * pixelStep / max(q.bounds.zw-q.bounds.xy,.0001), .000001);
        float coverage = slugCoverage(q.page & 0xfffffu, q.stroke, i.uv, 1.0 / units);
        if (coverage == 0) return 0;
        float page = float((q.page >> 20u) & 2047u);
        q.textured = atlasSurfaceGlyph;
        q.stroke = float4(q.radius, q.border, (q.page >> 31u) != 0 ? -max(.5,page) : page, 0);
        return float4(surfaceShade(q,i.pixel,pixelStep,0)*coverage,coverage);
    }
    if (q.textured == atlasSurfaceBox) {
        float d = roundedDistance(q,i.pixel);
        float aa = max(EDGE_WIDTH(roundedDistance,d),.001);
        float cover = saturate(.5-d/aa);
        float2 slope = float2(roundedDistance(q,i.pixel+float2(1,0))-d,roundedDistance(q,i.pixel+float2(0,1))-d);
        float2 bevel = slope * smoothstep(-max(q.uv.y*.10,2),0,d);
        float3 lit = surfaceShade(q,i.pixel,pixelStep,bevel);
        float3 paint = lerp(lit,q.stroke.rgb,saturate(.5+(d+q.border)/aa));
        return float4(paint*cover,cover);
    }
    if (q.textured == atlasGlyph || q.textured == atlasSurfaceGlyph || q.textured == atlasShimmerGlyph) {
        if (q.textured == atlasSurfaceGlyph) {
            float coverage = glyphMask(q.page,i.uv,true);
            if (coverage == 0) return float4(0,0,0,0);
            float2 duv = (q.uv.zw-q.uv.xy)*pixelStep/max(q.bounds.zw-q.bounds.xy,.001);
            float2 x = float2(duv.x,0), y = float2(0,duv.y);
            float2 edge = float2(glyphMask(q.page,i.uv-x,true)-glyphMask(q.page,i.uv+x,true),
                                 glyphMask(q.page,i.uv-y,true)-glyphMask(q.page,i.uv+y,true));
            return float4(surfaceShade(q,i.pixel,pixelStep,edge*.6)*coverage,coverage);
        }
        float coverage = glyphMask(q.page,i.uv,false);
        float4 base = q.fill * coverage;
        if (q.textured == atlasShimmerGlyph) {
            // GPUI overlays twelve nested clips of the same glyph mask.
            // Collapse repeated src-over into one atlas sample and one draw.
            float normalized = abs(i.pixel.x - q.stroke.w) / q.radius;
            float layers = clamp(ceil(12.0 * (1.0 - normalized)), 0.0, 12.0);
            float peakLayer = 1.0 - pow(0.25, 1.0 / 12.0);
            float alpha = 1.0 - pow(1.0 - coverage * peakLayer, layers);
            return base * (1.0 - alpha) + float4(q.stroke.xyz, 1.0) * alpha;
        }
        return base;
    }
    if (q.textured == atlasImage) {
        float2 uv = i.uv;
        if (q.stroke.w != 0) {
            // Inverse rotation around the image center in logical pixels.
            float2 size = q.bounds.zw-q.bounds.xy;
            float2 p = (uv-0.5)*size;
            uv = 0.5+float2(dot(p,q.stroke.xy),dot(p,float2(-q.stroke.y,q.stroke.x)))/size;
            if (any(uv<0) || any(uv>1)) return float4(0,0,0,0);
        }
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
        float4 pixel = imagePage.SampleLevel(imageSampler, uv, 0);
#else
        Texture2D<float4> tex = gpu_texture<Texture2D<float4>>(gpu_nonuniform_index(q.page));
        float4 pixel = tex.SampleLevel(gpu_sampler(1), uv, 0);
#endif
        if (q.radius > 0) {
            float dist = roundedDistance(q, i.pixel);
            pixel.a *= saturate(0.5-dist/max(EDGE_WIDTH(roundedDistance, dist),0.001));
        }
        if (q.fill.a > 0) return q.fill * pixel.a;
        return float4(pixel.rgb * pixel.a, pixel.a);
    }
    if (q.textured == atlasShadow) {
        float2 halfSize=0.5*(q.bounds.zw-q.bounds.xy);
        return q.fill*roundedShadow(i.pixel-q.bounds.xy-halfSize,halfSize,q.radius,q.uv.x);
    }
    if (q.textured == atlasBand) {
        float2 size = max(q.bounds.zw - q.bounds.xy, 0.0001);
        float2 p = (i.pixel - q.bounds.xy) / size;
        float2 distances = bandDistances(q, i.pixel);
        float2 aa = max(EDGE_WIDTH(bandDistances, distances), 0.00001);
        float edge = saturate(0.5 + distances.x / aa.x) * saturate(0.5 + distances.y / aa.y);
        float inside = step(0.0, p.x) * (1.0 - step(1.0, p.x));
        return lerp(q.fill, q.stroke, saturate(p.y)) * edge * inside;
    }
    if (q.textured == atlasArc) {
        float2 distances = arcDistances(q, i.pixel);
        float2 aa = max(EDGE_WIDTH(arcDistances, distances), 0.001);
        float arc = saturate(0.5 - distances.x / aa.x);
        if (q.radius < 1.0) arc *= saturate(0.5 + distances.y / aa.y);
        return q.radius <= 0 ? float4(0,0,0,0) : q.fill * arc;
    }
    if (q.textured == atlasComponentCheck) {
        // Lucide Check (ISC), the mark used by GPUI Component checkboxes and radios.
        float2 p = 24.0 * (i.pixel - q.bounds.xy) / max(q.bounds.zw - q.bounds.xy, 0.001);
        float2 pixelSize = 24.0 * pixelStep / max(q.bounds.zw-q.bounds.xy, 0.001);
        float coverage = 0.0;
        [unroll] for (int y = 0; y < 4; ++y)
            [unroll] for (int x = 0; x < 4; ++x) {
                float2 at = p + ((float2(x, y) + 0.5) / 4.0 - 0.5) * pixelSize;
                float d = min(distanceToLine(at, float2(20, 6), float2(9, 17)),
                              distanceToLine(at, float2(9, 17), float2(4, 12)));
                coverage += d <= 1.0 ? 1.0 : 0.0;
            }
        return q.fill * (coverage / 16.0);
    }
    if (q.textured == atlasCheckMark || q.textured == atlasBaseCheckMark) {
        float2 p = (i.pixel - q.bounds.xy) / max(q.bounds.zw - q.bounds.xy, 0.001);
        float d;
        if (q.textured == atlasBaseCheckMark) {
            // The 12px specimen uses a 16-unit viewBox with round caps and join.
            p *= 16.0;
            float2 join = float2(6.25, 11.25);
            float2 pixelSize = 16.0 * pixelStep / max(q.bounds.zw-q.bounds.xy, 0.001);
            float coverage = 0.0;
            [unroll] for (int y = 0; y < 4; ++y)
                [unroll] for (int x = 0; x < 4; ++x) {
                    float2 at = p + ((float2(x, y) + 0.5) / 4.0 - 0.5) * pixelSize;
                    float distance = min(distanceToLine(at, float2(3.25, 8.25), join),
                                         distanceToLine(at, join, float2(12.75, 4.25)));
                    coverage += distance <= 0.9 ? 1.0 : 0.0;
                }
            return q.fill * (coverage / 16.0);
        } else {
            d = checkDistance(q, i.pixel);
        }
        return q.fill * saturate(0.5 - d / max(EDGE_WIDTH(checkDistance, d), 0.001));
    }
    float outer, inner;
    if (q.radius == 0.0) {
        float2 width = max(pixelStep, 1.0e-6);
        float2 pixelMin = i.pixel - 0.5 * width, pixelMax = i.pixel + 0.5 * width;
        outer = rectCoverage(pixelMin, pixelMax, width, q.bounds.xy, q.bounds.zw);
        inner = q.border > 0 ? rectCoverage(pixelMin, pixelMax, width, q.bounds.xy + q.border, q.bounds.zw - q.border) : outer;
    } else {
        float d = roundedDistance(q, i.pixel);
        float aa = max(EDGE_WIDTH(roundedDistance, d),0.001);
        outer = saturate(0.5-d/aa);
        inner = saturate(0.5-(d+q.border)/aa);
    }
    float4 fill = q.fill;
    if (q.textured == atlasSplitFill && i.pixel.x >= lerp(q.bounds.x, q.bounds.z, q.uv.w))
        fill = float4(q.uv.xyz * q.fill.a, q.fill.a);
    return fill*inner + q.stroke*(outer-inner);
}
