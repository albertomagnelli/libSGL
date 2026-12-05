// Aurora – Vollbild-Hintergrund für sgl::ShaderBackground.
//
// Der automatisch erzeugte Vertex-Shader liefert vUv (0..1, unten links).
// ShaderBackground setzt zusätzlich uResolution, uTime und uFrame.
// uHdrOutput ist 1, wenn die Ausgabe linear an Render3d/PostProcessing geht,
// und 0 für die direkte Ausgabe ins Fenster.

#version 460 core

in vec2 vUv;
out vec4 fragColor;

uniform vec2  uResolution;
uniform float uTime;
uniform int   uFrame;
uniform float uHdrOutput;

// ─── Rauschen ───────────────────────────────────────────────────────────────

float Hash21(vec2 p) {
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

float ValueNoise(vec2 p) {
    vec2 i = floor(p);
    vec2 f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);

    float a = Hash21(i);
    float b = Hash21(i + vec2(1.0, 0.0));
    float c = Hash21(i + vec2(0.0, 1.0));
    float d = Hash21(i + vec2(1.0, 1.0));

    return mix(mix(a, b, u.x), mix(c, d, u.x), u.y);
}

float Fbm(vec2 p) {
    const mat2 rotation = mat2(0.80, 0.60, -0.60, 0.80);
    float value = 0.0;
    float amplitude = 0.5;

    for (int octave = 0; octave < 5; ++octave) {
        value += amplitude * ValueNoise(p);
        p = rotation * p * 2.03 + 17.1;
        amplitude *= 0.5;
    }

    return value;
}

// ─── Farbverlauf ────────────────────────────────────────────────────────────

vec3 Palette(float t) {
    t = clamp(t, 0.0, 1.0);

    const vec3 deepSpace = vec3(0.010, 0.016, 0.055);
    const vec3 midnight  = vec3(0.035, 0.075, 0.210);
    const vec3 violet    = vec3(0.250, 0.095, 0.430);
    const vec3 magenta   = vec3(0.870, 0.235, 0.390);
    const vec3 gold      = vec3(1.000, 0.690, 0.310);

    vec3 color = mix(deepSpace, midnight, smoothstep(0.00, 0.32, t));
    color = mix(color, violet,  smoothstep(0.30, 0.60, t));
    color = mix(color, magenta, smoothstep(0.62, 0.84, t));
    color = mix(color, gold,    smoothstep(0.86, 1.00, t));
    return color;
}

// ─── Hauptprogramm ──────────────────────────────────────────────────────────

void main() {
    vec2 uv = vUv;
    float aspect = uResolution.x / max(uResolution.y, 1.0);
    vec2 p = (uv - 0.5) * vec2(aspect, 1.0);

    float t = uTime * 0.055;

    // Domain-Warping: zwei Fbm-Ebenen verzerren die eigentliche Nebel-Ebene.
    vec2 q = vec2(Fbm(p * 2.4 + vec2(0.0, t)),
                  Fbm(p * 2.4 + vec2(5.2, -t)));

    vec2 r = vec2(Fbm(p * 2.0 + 3.8 * q + vec2(1.7, 9.2) + t),
                  Fbm(p * 2.0 + 3.8 * q + vec2(8.3, 2.8) - t));

    float nebula = Fbm(p * 2.6 + 4.2 * r);

    // Grundfarbe und Helligkeit des Nebels.
    vec3 color = Palette(nebula * 1.15 - 0.05);
    color *= 0.22 + 0.95 * nebula;

    // Warmer Horizont und leuchtender Kern.
    float horizon = exp(-abs(p.y + 0.18) * 6.0);
    color += vec3(0.80, 0.26, 0.52) * horizon * 0.28;

    float core = exp(-length(p - vec2(0.0, -0.05)) * 4.0);
    color += vec3(1.00, 0.62, 0.28) * core * 0.40;

    // Polarlichter: eine zweite, weiche Fbm-Schicht mit sinusförmigen Bändern.
    float ribbonNoise = Fbm(vec2(p.x * 1.8 + uTime * 0.03, p.y * 4.2 - uTime * 0.02));
    float band = sin(p.x * 3.0 + p.y * 5.0 + ribbonNoise * 6.0 + uTime * 0.42);
    float aurora = smoothstep(0.45, 1.0, band) * smoothstep(0.22, 0.82, ribbonNoise);
    color += vec3(0.12, 0.78, 0.86) * aurora * 0.36;

    // Sterne auf einem 3-Pixel-Raster; jede Zelle bekommt einen eigenen Seed.
    vec2 starGrid = uv * uResolution / 3.0;
    vec2 starCell = floor(starGrid);
    vec2 starLocal = fract(starGrid) - 0.5;
    float starSeed = Hash21(starCell);
    float star = step(0.992, starSeed);
    float twinkle = 0.55 + 0.45 * sin(uTime * 2.2 + starSeed * 91.0);
    float starShape = smoothstep(1.05, 0.0, length(starLocal) * 3.0);
    vec3 starColor = mix(vec3(0.72, 0.82, 1.0), vec3(1.0, 0.86, 0.66),
                         fract(starSeed * 7.3));
    color += starColor * star * starShape * twinkle *
             mix(0.45, 1.0, smoothstep(0.78, 0.30, nebula));

    // Vignette und feines Filmkorn.
    float vignette = smoothstep(1.25, 0.30, length(p));
    color *= mix(0.30, 1.0, vignette);

    float grain = Hash21(uv * uResolution + float(uFrame) * 19.19) - 0.5;
    color += grain * 0.012;

    if (uHdrOutput > 0.5) {
        // Render3d/PostProcessing übernimmt Tonemapping und sRGB-Ausgabe.
        fragColor = vec4(max(color, vec3(0.0)) * 1.25, 1.0);
    } else {
        // Direkte Ausgabe: linear -> sRGB.
        color = clamp(color, 0.0, 1.0);
        fragColor = vec4(pow(color, vec3(0.4545)), 1.0);
    }
}
