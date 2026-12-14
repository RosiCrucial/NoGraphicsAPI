// A surface is one descriptor with two planes. Base RGB is sRGB. All other
// channels are linear. The right strip contains the 256, 128 and 64 px levels.
struct SurfaceSample {
    float4 baseAO;
    float4 normalRM;
};

float4 surfaceTexel(uint page, float2 uv) {
#if defined(PETAFAB_WEBGPU) || defined(PETAFAB_WEBGL)
    return imagePage.SampleLevel(imageSampler, uv, 0);
#else
    Texture2D<float4> map = gpu_texture<Texture2D<float4>>(gpu_nonuniform_index(page));
    return map.SampleLevel(gpu_sampler(1), uv, 0);
#endif
}

SurfaceSample surfaceLevel(uint page, float2 uv, float level) {
    float side = 512 * exp2(-level);
    float2 offset = level == 0 ? float2(0,0) : float2(512,512-2*side);
    float2 st = (offset + clamp(frac(uv)*side, 0.5, side-0.5))/float2(768,1024);
    SurfaceSample m;
    m.baseAO = surfaceTexel(page, st);
    m.normalRM = surfaceTexel(page, st+float2(0,0.5));
    return m;
}

float3 surfaceShade(Quad q, float2 pixel, float2 stepPx, float2 bevel) {
    bool glyph = q.textured == atlasSurfaceGlyph;
    float4 params = glyph ? q.stroke : q.uv;
    float2 local = pixel - q.fill.xy;
    float2 p = local / max(params.xy,1) - 0.5;
    float2 uv = local / q.fill.z;
    float a = q.fill.w;
    float2 direction = float2(cos(a), sin(a));
    float2 across = float2(-direction.y,direction.x);
    float hot = params.w;
    uint page = uint(abs(params.z));
    float3 rgb;
    if (page == 0) {
        // A procedural alternative to the scanned surfaces.
        float u = 5.7*dot(uv,direction)+1.5*sin(4*dot(uv,across)+a);
        float3 spectrum = 0.52+0.48*cos(u+float3(0,2.0944,4.1888));
        rgb = lerp(float3(.16,.08,.38), spectrum, .84) + 0.32*pow(abs(sin(u*.83)),12);
        rgb += 0.44*max(0,dot(bevel,direction));
    } else {
        float lod = clamp(log2(512*max(stepPx.x,stepPx.y)/q.fill.z),0,3);
        SurfaceSample m = surfaceLevel(page,uv,floor(lod));
        if (frac(lod)>0.001) {
            SurfaceSample b = surfaceLevel(page,uv,ceil(lod));
            m.baseAO = lerp(m.baseAO,b.baseAO,frac(lod));
            m.normalRM = lerp(m.normalRM,b.normalRM,frac(lod));
        }
        float3 base = pow(max(m.baseAO.rgb,0),2.2);
        float metal = m.normalRM.a;
        float rough = clamp(m.normalRM.b,.14,.95);
        float2 slope = (m.normalRM.xy*2-1)*float2(1,-1);
        float3 n = normalize(float3(slope*1.32+bevel+p*float2(.05,.07),sqrt(saturate(1-dot(slope,slope)))+.001));
        float3 v = normalize(float3(p*float2(1.23,1.46),1));
        float3 l = normalize(float3(direction*.73,.91));
        float3 h = normalize(l+v);
        float nl = saturate(dot(n,l)), nv = max(.02,dot(n,v)), nh = saturate(dot(n,h));
        float3 f0 = lerp(float3(.04,.04,.04),base,metal);
        float3 fresnel = f0+(1-f0)*pow(1-saturate(dot(v,h)),5);
        // GGX distribution, Schlick masking and Fresnel, energy-balanced Lambert diffuse.
        float alpha = rough*rough;
        float d = alpha*alpha / (3.141593*pow(nh*nh*(alpha*alpha-1)+1,2));
        float k = (rough+1)*(rough+1)/8;
        float vis = .25/(lerp(nl,1.0,k)*lerp(nv,1.0,k));
        float3 diffuse = (1-fresnel)*(1-metal)*base/3.141593;
        float3 direct = (diffuse+d*vis*fresnel)*nl;
        // Two long studio lights and a softer ceiling reflected by the finish.
        float3 r = reflect(-v,n);
        float band = dot(r.xy,direction);
        float soft = .032+.31*rough;
        float key = 1-smoothstep(.012,.045+soft,abs(band-.145));
        float rim = 1-smoothstep(.015,.05+soft,abs(band+.278));
        float3 room = float3(.15,.17,.215) + float3(1,.955,.9)*3.25*key + float3(.74,.85,1)*2.55*rim;
        room += 1.7*saturate(-r.y) + .9*saturate(1-abs(band+.025)*5);
        room *= 1+(m.normalRM.b-.23)*metal*.9;
        rgb = 1.72*direct + m.baseAO.a*(.25*base*(1-metal)+room*f0*(1-.54*rough));
    }
    // Preserve contrast under a dark button label even at grazing angles.
    if (!glyph) rgb += .16*saturate(1-2*abs(p.y));
    rgb *= hot < 0 ? .62 : 1+.24*hot;
    rgb = 1.32*rgb/(1+rgb);
    return params.z < 0 ? rgb : pow(saturate(rgb),1/2.2);
}
