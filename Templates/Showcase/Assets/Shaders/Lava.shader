// Lava: a crust that cracks over something molten, moving slowly.
// A surface shader: the engine lights what it returns.

properties {
    float speed = 0.35 range 0 3
    float scale = 1.6 range 0.2 8
    color glow = 4 1.1 0.15 1
    color crust = 0.05 0.035 0.03 1
}

Surface surface(Surface s, Input in, Props props) {
    float2 p = in.position.xz * props.scale;
    float t = in.time * props.speed;
    float w = sin(p.x * 1.7 + t) + sin(p.y * 2.3 - t * 1.3) + sin((p.x + p.y) * 1.1 + t * 0.7) + sin(length(p) * 2.0 - t * 1.7);
    float heat = pow(saturate(0.5 + 0.22 * w), 3.0);
    s.color = mix(props.crust.rgb, props.glow.rgb * 0.2, heat);
    s.emissive = props.glow.rgb * heat * 1.5;
    s.roughness = mix(0.9, 0.35, heat);
    s.metallic = 0.0;
    return s;
}
