// Hologram: bands of light that climb the object, and a rim that glows.

properties {
    float speed = 1.2 range 0 10
    float stripes = 9 range 1 40
    color glow = 0.2 1.4 2.6 1
}

Surface surface(Surface s, Input in, Props props) {
    float band = pow(0.5 + 0.5 * sin(in.position.y * props.stripes - in.time * props.speed * 3.0), 6.0);
    float rim = pow(1.0 - saturate(dot(normalize(in.normal), normalize(in.view))), 2.5);
    s.color = s.color * 0.2;
    s.emissive += props.glow.rgb * (band * 1.6 + rim * 1.2 + 0.08);
    s.roughness = 0.2;
    return s;
}
