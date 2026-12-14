#pragma once
#include <NoGraphicsAPIUtility/shader_types.h>

struct ModelRoot
{
    float4* positions;
    uint32 normalOffset;
    float yaw;
    float pitch;
    float scale;
    float aspect;
    uint32 encodeSRGB;
    float4 albedo;
};
#ifndef __SLANG__
static_assert(sizeof(ModelRoot) == 48);
#endif
