#pragma once
#include <NoGraphicsAPIUtility/shader_types.h>

// The quad layout is shared with existing binary paint packets. For a horizontal
// split fill, uv.xyz holds the trailing linear RGB and uv.w the normalized stop.
static const uint32 atlasGlyph = 1;
static const uint32 atlasSplitFill = 2;
static const uint32 atlasCheckMark = 3;
static const uint32 atlasImage = 4;
static const uint32 atlasBaseCheckMark = 5;
static const uint32 atlasComponentCheck = 6;
// An arc stores the inward normals of its start and end rays in uv.xy and uv.zw.
static const uint32 atlasArc = 7;
static const uint32 atlasBand = 8;
// The glyph keeps its atlas UVs; stroke.rgb is the highlight, stroke.w is
// the sweep center, and radius is the half-width in logical pixels.
static const uint32 atlasShimmerGlyph = 9;
// Box bounds include spread and offset. uv.x is the Gaussian standard deviation.
static const uint32 atlasShadow = 10;
// Local coordinates in uv, band transform in stroke, first horizontal band in page.
static const uint32 atlasPath = 11;

// Material origin, logical repeat and light angle in fill. Box UV or glyph stroke holds size, map index and press state.
static const uint32 atlasSurfaceBox = 12;
static const uint32 atlasSurfaceGlyph = 13;
// Preserve path UV and band transform. Radius/border carry material dimensions.
// Page holds 20 bits of band offset, 11 of texture index and the linear-output bit.
static const uint32 atlasSurfacePath = 14;
// Coverage tags occupy five bits. The remaining bits store a paint slot,
// rotation and middle stop. fill.xyz stores three exact 24-bit colors.
static const uint32 atlasGradient = 15;
static const uint32 atlasGradientGlyph = 16;
static const uint32 atlasGradientPath = 17;
static const uint32 atlasInset = 18;
static const uint32 atlasGlass = 19;

struct Quad
{
    float4 bounds;
    float4 uv;
    float4 fill;
    float4 stroke;
    float radius;
    float border;
    uint32 page;
    uint32 textured;
};

static const uint32 pathBands = 8;
struct PathCurve { float2 a, b, c; };
#if !defined(PETAFAB_WEBGPU) && !defined(PETAFAB_WEBGL)
struct PathBand { PathCurve* curves; uint32 count, padding; };

struct QuadPlacement { uint32 slot; float x, y; };

struct AtlasRoot
{
    Quad* quads;
    float2 to_clip;
    float2 reserved; // Preserve the live material shader ABI.
    PathBand* paths;
    QuadPlacement* placements;
    float2 translation;
};

#if !defined(__SLANG__)
static_assert(sizeof(PathCurve) == 24 && sizeof(PathBand) == 16);
static_assert(sizeof(AtlasRoot) == 48 && sizeof(QuadPlacement) == 12);
#endif
#endif
