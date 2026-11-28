// Debug.metal
// Colored lines in world space, for debug drawing, and the frame debugger's copies: what a pass
// of the frame left behind, turned into a small picture the editor can show.

#include "Common.metal"

struct LineOut {
    float4 position [[position]];
    float4 color;
};

vertex LineOut vertex_line(uint vertexID [[vertex_id]],
                           constant LineVertex *vertices [[buffer(MMBufferVertices)]],
                           constant PassUniforms &pass [[buffer(MMBufferPass)]]) {
    LineVertex v = vertices[vertexID];
    LineOut out;
    out.position = pass.viewProjection * float4(v.position, 1.0);
    out.color = v.color;
    return out;
}

fragment float4 fragment_line(LineOut in [[stage_in]]) {
    return in.color;
}

// ---------------------------------------------------------------- the frame debugger

// What a pass drew, as a picture: bright colors brought into range and given their gamma (the
// picture is plain BGRA8, not sRGB, so this shader does that itself), one channel as grey, the
// prepass's normals as they are stored.
fragment float4 fragment_show_color(FullscreenOut in [[stage_in]],
                                    constant ShowUniforms &show [[buffer(MMBufferPass)]],
                                    texture2d<float> source [[texture(0)]],
                                    sampler linearSampler [[sampler(MMSamplerLinearClamp)]]) {
    float4 texel = source.sample(linearSampler, in.uv);
    int mode = int(show.look.x + 0.5);
    float3 color = mode == 1 ? float3(texel.r) : texel.rgb;
    if (mode != 2) color = pow(color / (1.0 + color), float3(1.0 / 2.2));      // as much as the eye would see of it
    return float4(color, 1.0);
}

// How far things are, as a picture: what is near is bright, what is far dark, with the near
// range stretched so that it can be seen at all (depth itself crowds everything near 1).
static float4 depthAsPicture(float depth) {
    return float4(float3(pow(saturate(1.0 - depth), 0.4)), 1.0);
}

fragment float4 fragment_show_depth(FullscreenOut in [[stage_in]],
                                    constant ShowUniforms &show [[buffer(MMBufferPass)]],
                                    depth2d<float> source [[texture(0)]],
                                    sampler linearSampler [[sampler(MMSamplerLinearClamp)]]) {
    return depthAsPicture(source.sample(linearSampler, in.uv));
}

// One slice of a depth array: a cascade of the sun's shadow map.
fragment float4 fragment_show_depth_slice(FullscreenOut in [[stage_in]],
                                          constant ShowUniforms &show [[buffer(MMBufferPass)]],
                                          depth2d_array<float> source [[texture(0)]],
                                          sampler linearSampler [[sampler(MMSamplerLinearClamp)]]) {
    return depthAsPicture(source.sample(linearSampler, in.uv, uint(show.look.y + 0.5)));
}
