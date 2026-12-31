// The outgoing theme frame, revealed away from the theme-switch point by an
// organic gooey front. The mask keeps the old frame outside the front and
// lets the already painted new theme show inside it: the new theme spreads
// over the old one from where the switch was clicked.
varying vec2 vTexCoord;
uniform sampler2D uTexture;
uniform vec4 uTransform;
uniform vec4 uBounds;
uniform vec2 uFlags;
// Logical output rectangle of the texture quad, and the switch point in the
// same logical output coordinates.
uniform vec4 uTarget;
uniform vec2 uOrigin;
uniform float uRadius;
uniform float uAlpha;

float gooHash(vec2 p)
{
    return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453123);
}

float gooNoise(vec2 p)
{
    vec2 i = floor(p);
    vec2 f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = gooHash(i);
    float b = gooHash(i + vec2(1.0, 0.0));
    float c = gooHash(i + vec2(0.0, 1.0));
    float d = gooHash(i + vec2(1.0, 1.0));
    return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void shade()
{
    vec2 uv = vTexCoord * uTransform.xy + uTransform.zw;
    vec4 texel = vec4(0.0);
    if (uv.x >= uBounds.x && uv.y >= uBounds.y && uv.x <= uBounds.z && uv.y <= uBounds.w)
        texel = texture2D(uTexture, uv);
    vec3 rgb = mix(texel.rgb, texel.bgr, uFlags.x);
    float a = mix(1.0, texel.a, uFlags.y);

    vec2 p = uTarget.xy + vTexCoord * uTarget.zw;
    vec2 d = p - uOrigin;
    // Slightly taller than wide, so the blob reads as flowing rather than a
    // perfect circle.
    float r = length(d * vec2(1.0, 0.94));
    float angle = atan(d.y, d.x);
    float emerged = smoothstep(8.0, 150.0, uRadius);

    // Slow lobes in the radius make fingers that trail as the front grows.
    float lobe = sin(angle * 3.0 + 0.9 + uRadius * 0.004) * 0.070
               + sin(angle * 5.0 - 1.7 - uRadius * 0.006) * 0.040
               + sin(angle * 7.0 + 2.1 + uRadius * 0.009) * 0.022;
    // Two octaves of low-frequency noise bend the front into soft, rounded
    // fingers instead of a ragged edge. Their phase drifts with the radius so
    // the fingers keep flowing while the front slows down.
    float n1 = gooNoise(d * 0.020 + vec2(17.0, 9.0) + uRadius * 0.0025);
    float n2 = gooNoise(d * 0.042 + vec2(3.0, 41.0) - uRadius * 0.002);
    float edge = uRadius * (1.0 + lobe * emerged)
               + ((n1 - 0.5) * 0.18 * uRadius + (n2 - 0.5) * 18.0) * emerged;

    // Soft gooey front: wide at large radii, never a hard circle.
    float feather = max(3.0, uRadius * 0.055);
    float newCoverage = 1.0 - smoothstep(edge - feather, edge + feather, r);

    // Wet glossy rim on the advancing edge: light on dark themes, dark on
    // light themes.
    float rim = smoothstep(edge - feather * 2.4, edge - feather * 0.4, r)
              * (1.0 - smoothstep(edge - feather * 0.4, edge + feather * 0.4, r));
    float lum = dot(rgb, vec3(0.299, 0.587, 0.114));
    vec3 rimColor = mix(vec3(0.97), vec3(0.06), smoothstep(0.32, 0.68, lum));
    rgb = mix(rgb, rimColor, rim * 0.14);

    // Premultiplied source-over: the old frame stays outside the front.
    float keep = (1.0 - newCoverage) * uAlpha;
    gl_FragColor = vec4(rgb, a) * keep;
}
