//
// Created by ingsto on 14.11.26.
//
// SkyDome: Himmel als Vollbild-Shader (Atmosphaere, Sonne, Mond, Sterne,
// volumetrische Wolken). Portiert aus dem SkyDome-Beispiel von
// raylib-extended (extensions/skydome_example.cpp), angepasst an libsgl:
//   * Shader auf GLSL 4.60, zusaetzlich u_exposure, u_sunStrength,
//     u_moonStrength
//   * Wolkenvolumen als Klassenmitglied statt freier Textur
//   * Sonnenstand, Wolkenzeit und Sternendrehung ueber die Klasse gesteuert
//
#include <sgl/SkyDome.hpp>

#include <sgl/GL.hpp>
#include <sgl/GLState.hpp>
#include <sgl/Log.hpp>
#include <sgl/Window.hpp>

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>

namespace sgl {

using namespace gl;

namespace {
constexpr f32 Pi = 3.14159265358979323846f;

// Wolkenvolumen: Rechenkern erzeugt kachelbares fBm und Worley-Zellen
constexpr const char* NoiseComputeShader = R"SKY(
#version 460 core

layout(local_size_x = 8, local_size_y = 8, local_size_z = 8) in;

layout(binding = 0, rgba16f) writeonly uniform image3D imgNoise;

uniform int u_size;             // Volume resolution (128)
uniform int u_fbmPeriod;        // Lattice period of the first fBm octave (cells per volume)
uniform int u_worleyPeriod;     // Lattice period of the big Worley cells

// PCG style hash, the lattice cell is wrapped by the period so the volume tiles seamlessly
uvec3 HashCell(ivec3 cell, int period)
{
    ivec3 wrapped = ivec3(mod(vec3(cell), vec3(float(period))));
    uint x = uint(wrapped.x + period)*1597334677u ^ uint(wrapped.y + period)*3812015801u ^ uint(wrapped.z + period)*2798796415u;

    x = (x ^ (x >> 17u))*0xed5ad4bbu;
    x = (x ^ (x >> 11u))*0xac4c1b51u;
    x = x ^ (x >> 15u);

    return uvec3(x*73856093u, x*19349663u, x*83492791u);
}

float Hash01(uvec3 h)
{
    return float((h.x >> 8u) & 0x00ffffffu)/16777215.0;
}

// Periodic gradient noise, the gradients are random unit vectors on the lattice
float PeriodicGradientNoise(vec3 position, int period)
{
    vec3 cell = floor(position);
    vec3 offset = position - cell;
    vec3 weight = offset*offset*(3.0 - 2.0*offset);

    float sum = 0.0;

    for (int corner = 0; corner < 8; corner++)
    {
        vec3 cornerOffset = vec3(float(corner & 1), float((corner >> 1) & 1), float((corner >> 2) & 1));
        uvec3 hash = HashCell(ivec3(cell) + ivec3(cornerOffset), period);

        vec3 gradient = normalize(vec3(Hash01(hash), Hash01(hash.yzx), Hash01(hash.zxy))*2.0 - 1.0);
        vec3 cornerWeight = mix(1.0 - weight, weight, cornerOffset);

        sum += dot(gradient, offset - cornerOffset)*cornerWeight.x*cornerWeight.y*cornerWeight.z;
    }

    return sum;
}

// Four octaves of periodic gradient noise, the period doubles with every octave
float PeriodicFbm(vec3 position)
{
    float sum = 0.0;
    float amplitude = 1.0;
    float amplitudeSum = 0.0;
    float frequency = 1.0;

    for (int octave = 0; octave < 4; octave++)
    {
        sum += PeriodicGradientNoise(position*frequency, int(float(u_fbmPeriod)*frequency))*amplitude;
        amplitudeSum += amplitude;
        amplitude *= 0.5;
        frequency *= 2.0;
    }

    return clamp(sum/amplitudeSum*1.45 + 0.5, 0.0, 1.0);
}

// Periodic Worley F1 distance, the feature points sit at hashed positions inside every cell
float PeriodicWorley(vec3 position, int period)
{
    vec3 cell = floor(position);
    vec3 offset = position - cell;

    float minimum = 1.0;

    for (int z = -1; z <= 1; z++)
    {
        for (int y = -1; y <= 1; y++)
        {
            for (int x = -1; x <= 1; x++)
            {
                vec3 neighbour = vec3(float(x), float(y), float(z));
                uvec3 hash = HashCell(ivec3(cell) + ivec3(neighbour), period);

                vec3 feature = vec3(Hash01(hash), Hash01(hash.yzx ^ 0x9e3779b9u), Hash01(hash.zxy ^ 0x85ebca6bu));
                vec3 difference = neighbour + feature - offset;

                minimum = min(minimum, length(difference));
            }
        }
    }

    return clamp(minimum, 0.0, 1.0);
}

void main()
{
    ivec3 texel = ivec3(gl_GlobalInvocationID);

    if ((texel.x >= u_size) || (texel.y >= u_size) || (texel.z >= u_size)) return;

    vec3 uv = (vec3(texel) + 0.5)/float(u_size);

    // R: soft fBm for the cloud body, G: big billows, B: small billows for the edges
    float fbm = PeriodicFbm(uv*float(u_fbmPeriod));
    float bigBillow = 1.0 - PeriodicWorley(uv*float(u_worleyPeriod), u_worleyPeriod);
    float smallBillow = 1.0 - PeriodicWorley(uv*float(u_worleyPeriod*3), u_worleyPeriod*3);

    imageStore(imgNoise, texel, vec4(fbm, bigBillow, smallBillow, 1.0));
}
)SKY";

constexpr const char* SkyVertexShader = R"SKY(
#version 460 core

out vec2 v_ndc;

void main()
{
    // Oversized triangle that covers the whole viewport (-1,-1) (3,-1) (-1,3)
    vec2 position = vec2((gl_VertexID == 1)? 3.0 : -1.0, (gl_VertexID == 2)? 3.0 : -1.0);

    v_ndc = position;
    gl_Position = vec4(position, 1.0, 1.0);
}
)SKY";

constexpr const char* SkyFragmentShader = R"SKY(
#version 460 core

in vec2 v_ndc;
out vec4 fragColor;

uniform mat4 u_invViewProj;             // Inverse of projection*view, used to build the view ray
uniform vec3 u_cameraPosition;

uniform vec3 u_sunDirection;            // Unit vector towards the sun
uniform vec3 u_moonDirection;           // Unit vector towards the moon

uniform float u_time;                   // Animation time in seconds
uniform float u_starAngle;              // Rotation of the star field around the celestial pole

uniform sampler3D u_cloudNoise;         // Tileable 3D cloud noise (fBm in R, billows in G and B)
uniform float u_cloudCoverage;          // 0: clear sky, 1: overcast
uniform float u_cloudOpacity;           // Global fade of the cloud layer
uniform float u_cloudScale;             // Cloud size in world units
uniform vec2 u_cloudWind;               // Wind direction and speed in the cloud plane
uniform int u_cloudSteps;               // Ray marching steps through the cloud slab

uniform float u_starsStrength;          // 0 = keine Sterne
uniform float u_sunStrength;            // 0 = keine Sonne
uniform float u_moonStrength;           // 0 = kein Mond
uniform float u_exposure;               // Gesamthelligkeit (nur LDR-Ausgabe)
uniform float u_hdrOutput;               // 1 = lineare HDR-Ausgabe fuer Render3d

const float PI = 3.14159265359;

// Must match CAMERA_HEIGHT, CLOUD_BASE_HEIGHT and CLOUD_THICKNESS on the C++ side
const float CLOUD_BASE_HEIGHT = 1500.0;
const float CLOUD_THICKNESS = 900.0;

//----------------------------------------------------------------------------------
// Helpers
//----------------------------------------------------------------------------------

// Rotation matrix around an arbitrary axis (Rodrigues)
mat3 RotationAroundAxis(const vec3 axis, const float angle)
{
    const float c = cos(angle);
    const float s = sin(angle);
    const float t = 1.0 - c;

    const vec3 column0 = vec3(t*axis.x*axis.x + c, t*axis.x*axis.y + s*axis.z, t*axis.x*axis.z - s*axis.y);
    const vec3 column1 = vec3(t*axis.x*axis.y - s*axis.z, t*axis.y*axis.y + c, t*axis.y*axis.z + s*axis.x);
    const vec3 column2 = vec3(t*axis.x*axis.z + s*axis.y, t*axis.y*axis.z - s*axis.x, t*axis.z*axis.z + c);

    return mat3(column0, column1, column2);
}

float Hash13(vec3 p)
{
    p = fract(p*0.3183099 + vec3(0.1, 0.2, 0.3));
    p *= 17.0;

    return fract(p.x*p.y*p.z*(p.x + p.y + p.z));
}

// Unit vector towards the sun projected on the horizon plane, guards the zero length case
vec3 SunAzimuth()
{
    const vec2 horizontal = u_sunDirection.xz;
    const float length = max(length(horizontal), 0.0001);

    return vec3(horizontal.x/length, 0.0, horizontal.y/length);
}

//----------------------------------------------------------------------------------
// Atmosphere: night, dusk and day keyframes blended by the sun elevation
//----------------------------------------------------------------------------------
vec3 Atmosphere(vec3 direction)
{
    const float elevation = max(direction.y, 0.0);
    const float horizon = exp(-elevation*4.5);            // Smooth haze, no hard knee at the horizon

    // 0 while the sun is below the horizon, 1 when it is up
    const float toDusk = smoothstep(-0.22, -0.02, u_sunDirection.y);
    const float toDay = smoothstep(0.02, 0.30, u_sunDirection.y);

    const vec3 nightZenith = vec3(0.005, 0.009, 0.026);
    const vec3 nightHorizon = vec3(0.020, 0.030, 0.062);
    const vec3 duskZenith = vec3(0.070, 0.090, 0.240);
    const vec3 duskHorizon = vec3(0.900, 0.380, 0.130);
    const vec3 dayZenith = vec3(0.050, 0.220, 0.620);
    const vec3 dayHorizon = vec3(0.480, 0.640, 0.860);

    const vec3 zenith = mix(mix(nightZenith, duskZenith, toDusk), dayZenith, toDay);
    const vec3 horizonColor = mix(mix(nightHorizon, duskHorizon, toDusk), dayHorizon, toDay);

    vec3 color = mix(zenith, horizonColor, horizon);

    // Warm glow on the sun side of the horizon, strongest at dusk
    const vec3 directionAzimuth = vec3(direction.x, 0.0, direction.z);
    const float towardsSun = pow(max(dot(normalize(directionAzimuth + vec3(0.0, 0.0, 0.0001)), SunAzimuth()), 0.0), 3.0);

    color += vec3(1.0, 0.42, 0.12)*towardsSun*horizon*toDusk*(1.0 - toDay)*1.15;

    return color;
}

//----------------------------------------------------------------------------------
// Sun and moon: disc plus halo, both disappear behind the horizon
//----------------------------------------------------------------------------------
vec3 SunDisc(vec3 direction)
{
    const float cosine = max(dot(direction, u_sunDirection), 0.0);
    const float aboveHorizon = smoothstep(-0.04, 0.02, u_sunDirection.y);

    const float disc = smoothstep(0.99965, 0.99985, cosine);
    const float halo = pow(cosine, 220.0)*0.55 + pow(cosine, 12.0)*0.10;

    return (vec3(1.00, 0.94, 0.80)*disc*8.0 + vec3(1.00, 0.80, 0.55)*halo)*aboveHorizon;
}

vec3 MoonDisc(vec3 direction)
{
    const float cosine = max(dot(direction, u_moonDirection), 0.0);
    const float aboveHorizon = smoothstep(-0.04, 0.02, u_moonDirection.y);

    const float disc = smoothstep(0.99990, 0.99995, cosine);
    const float halo = pow(cosine, 400.0)*0.35 + pow(cosine, 40.0)*0.05;

    return (vec3(0.92, 0.95, 1.00)*disc*2.6 + vec3(0.60, 0.70, 0.95)*halo)*aboveHorizon;
}
//----------------------------------------------------------------------------------
// Stars: two hashed layers of point stars, the field turns around the celestial pole
//----------------------------------------------------------------------------------
vec3 StarField(const vec3 direction)
{
    if (u_starsStrength <= 0.001) return vec3(0.0);

    const vec3 poleAxis = normalize(vec3(0.35, 0.85, 0.25));
    const vec3 rotated = RotationAroundAxis(poleAxis, u_starAngle)*direction;

    vec3 color = vec3(0.0);

    for (int layer = 0; layer < 2; layer++)
    {
        const float density = (layer == 0)? 85.0 : 175.0;
        const vec3 grid = rotated*density;

        const vec3 cell = floor(grid);
        const vec3 local = fract(grid);

        const float presence = Hash13(cell + float(layer)*37.0);

        if (presence > 0.952)
        {
            const vec3 offset = vec3(Hash13(cell + 1.7), Hash13(cell + 3.1), Hash13(cell + 5.3));
            const float cellDistance = length(local - offset);

            const float size = mix(0.12, 0.34, Hash13(cell + 7.9));
            const float brightness = mix(0.30, 1.60, Hash13(cell + 11.3));
            const float twinkle = 0.72 + 0.28*sin(u_time*2.1 + presence*90.0);
            const vec3 tint = mix(vec3(0.72, 0.80, 1.00), vec3(1.00, 0.90, 0.74), Hash13(cell + 13.7));

            color += tint*smoothstep(size, 0.0, cellDistance)*brightness*twinkle;
        }
    }

    // No stars on the horizon, and none while the sun is up
    return color*smoothstep(0.0, 0.10, direction.y)*u_starsStrength;
}

//----------------------------------------------------------------------------------
// Clouds: density from the tiled 3D noise, wind offset plus a slowly changing slice
//----------------------------------------------------------------------------------
float CloudDensity(const vec3 position)
{
    // The third coordinate drifts as well, so the clouds evolve instead of only sliding by
    const vec3 drift = vec3(u_cloudWind.x, 0.0, u_cloudWind.y)*u_time*0.012;
    const vec3 uv = position/u_cloudScale + drift;

    // Large scale weather map: big regions stay clear while others get dense, without it the
    // noise covers the sky evenly and the clouds look like sprinkled dust
    const float weather = texture(u_cloudNoise, vec3(uv.x*0.25, uv.z*0.25, 0.35)).r;
    const float coverage = clamp(u_cloudCoverage*(0.30 + 1.60*weather), 0.0, 1.0);

    // Domain warp breaks up the regular Worley lattice, otherwise the cells tile visibly
    const vec3 warp = vec3(texture(u_cloudNoise, uv*0.70 + vec3(0.11, 0.53, 0.27)).r,
                           texture(u_cloudNoise, uv*1.30 + vec3(0.42, 0.17, 0.68)).g,
                           texture(u_cloudNoise, uv*1.90 + vec3(0.73, 0.31, 0.09)).b) - 0.5;

    const vec3 warped = uv + warp*0.35;

    const float body = texture(u_cloudNoise, warped + vec3(0.0, 0.0, u_time*0.004)).r;
    const float billow = texture(u_cloudNoise, warped*1.8 + vec3(u_time*0.006)).g;
    const float detail = texture(u_cloudNoise, warped*1.6 - vec3(u_time*0.011)).b;

    const float combined = body*0.50 + billow*0.42 + detail*0.08;

    // The billows shape the body, the detail channel only eats into the edges
    const float cloud = clamp((combined - (1.0 - coverage))*4.5, 0.0, 1.0);
    const float erosion = smoothstep(0.05, 0.55, billow + 0.20)*smoothstep(0.0, 0.40, detail + 0.20);

    return max(cloud*erosion - detail*0.10, 0.0);
}

// Grobe Dichte nur fuer die Selbstbeschattung. Die vollen Wolken-Details
// (Weather-Map, Domain-Warp, Erosion) sind fuer die Lichtproben nicht noetig
// und kosten pro Probe mehrere 3D-Texturzugriffe.
float CloudShadowDensity(const vec3 position)
{
    const vec3 drift = vec3(u_cloudWind.x, 0.0, u_cloudWind.y)*u_time*0.012;
    return texture(u_cloudNoise, position/u_cloudScale + drift + vec3(0.0, 0.0, u_time*0.004)).r;
}

//----------------------------------------------------------------------------------
// Cloud layer: ray/slab intersection plus a density march with two sun probes per step
//----------------------------------------------------------------------------------
vec3 RenderClouds(const vec3 direction, const vec3 skyColor)
{
    if ((direction.y < 0.01) || (u_cloudOpacity <= 0.001)) return skyColor;

    const float base = CLOUD_BASE_HEIGHT;
    const float top = CLOUD_BASE_HEIGHT + CLOUD_THICKNESS;

    // Ray/slab intersection, both ends clipped: a grazing ray must not march backwards
    float entry = max((base - u_cameraPosition.y)/direction.y, 0.0);
    float exit = (top - u_cameraPosition.y)/direction.y;

    if (exit <= entry) return skyColor;

    const float marchDistance = min(exit - entry, 26000.0);   // Long rays towards the horizon are cut off
    const float stepLength = marchDistance/float(u_cloudSteps);

    const float toDay = smoothstep(0.02, 0.30, u_sunDirection.y);
    const float toDusk = smoothstep(-0.22, -0.02, u_sunDirection.y);
    const float sunUp = smoothstep(-0.08, 0.10, u_sunDirection.y);

    // Night clouds are lit by the moon and the night sky, day clouds by the sun
    const vec3 skyLight = mix(vec3(0.020, 0.028, 0.055), mix(vec3(0.34, 0.30, 0.34), vec3(0.50, 0.60, 0.76), toDay), toDusk);
    const vec3 sunLight = mix(vec3(1.00, 0.45, 0.18), vec3(1.00, 0.96, 0.88), toDay);

    float transmittance = 1.0;
    vec3 scattered = vec3(0.0);

    for (int i = 0; i < u_cloudSteps; i++)
    {
        const vec3 position = u_cameraPosition + direction*(entry + stepLength*(float(i) + 0.5));

        // The slab thins out towards its top, that is what gives the layer its volume
        const float verticalProfile = mix(1.0, 0.30, clamp((position.y - base)/CLOUD_THICKNESS, 0.0, 1.0));
        const float density = CloudDensity(position)*verticalProfile;

        if (density > 0.002)
        {
            // Zwei billige Dichteproben zur Sonne reichen fuer die
            // Selbstbeschattung. Bei Nacht (sunUp == 0) entfallen sie ganz.
            float light = 0.0;
            if (sunUp > 0.001)
            {
                const float shadow = CloudShadowDensity(position + u_sunDirection*400.0)*0.6 +
                                     CloudShadowDensity(position + u_sunDirection*1200.0)*0.4;
                light = exp(-shadow*2.2)*sunUp;
            }

            // Bases are darker than the tops, the powder term brightens the thin edges
            const float heightFraction = clamp((position.y - base)/CLOUD_THICKNESS, 0.0, 1.0);
            const float heightShade = mix(0.40, 1.20, heightFraction);

            // Die aktuelle Dichte ersetzt eine zusaetzliche Probe weiter oben;
            // dichte Bereiche bleiben dadurch unten dunkel, duenne Raender hell.
            const float occlusion = exp(-density*1.6);
            const float powder = 1.0 - exp(-density*6.0);

            // Forward scattering: the edges facing the sun glow (silver lining)
            const float forwardScatter = pow(max(dot(direction, u_sunDirection), 0.0), 6.0);

            const vec3 color = skyLight*(0.55 + 0.45*occlusion) +
                               sunLight*(light*(0.40 + 0.85*powder)*1.5 + forwardScatter*0.8);

            // Grazing rays lose the layer gradually, otherwise the horizon turns into a white bar
            const float grazing = smoothstep(0.0, 0.16, direction.y);
            const float extinction = (1.0 - exp(-density*stepLength*0.0022))*u_cloudOpacity*grazing;

            scattered += transmittance*color*heightShade*extinction;
            transmittance *= 1.0 - extinction;

            if (transmittance < 0.03) break;
        }
    }

    const float horizonFade = exp(-max(entry, 0.0)/26000.0)*smoothstep(0.0, 0.06, direction.y);

    return skyColor*transmittance + scattered*horizonFade;
}

void main()
{
    // Reconstruct the world space view direction of this pixel from the inverse view projection
    const vec4 farPoint = u_invViewProj*vec4(v_ndc, 1.0, 1.0);
    const vec3 direction = normalize(farPoint.xyz/farPoint.w - u_cameraPosition);

    vec3 color = Atmosphere(direction);
    color += StarField(direction);
    color += SunDisc(direction)*u_sunStrength;
    color += MoonDisc(direction)*u_moonStrength;

    color = RenderClouds(direction, color);

    // Below the horizon the sky fades into a dark ground, so the dome does not float
    color = mix(vec3(0.045, 0.050, 0.060), color, smoothstep(-0.07, 0.012, direction.y));

    // HDR: linear an Render3d geben, der Tonemap passiert dort.
    // LDR: wie im Original intern tonemappen und gammen.
    if (u_hdrOutput < 0.5)
    {
        // Tone mapping and gamma, the sun disc is far above 1.0. A white point below 1 keeps the
        // mid tones saturated instead of washing the daytime sky out to grey
        color = color/(color + vec3(0.85));
        color = pow(color, vec3(1.0/2.2));
        color *= u_exposure;

        // One step of dither against the banding of the smooth gradient in 8 bit
        color += (Hash13(vec3(gl_FragCoord.xy, u_time)) - 0.5)/255.0;
    }

    fragColor = vec4(color, 1.0);
}
)SKY";

// Skaliert das intern gerenderte Himmelsbild auf das eigentliche Ziel.
constexpr const char* SkyCopyVertexShader = R"SKY(
#version 460 core

out vec2 v_uv;

void main()
{
    const vec2 position = vec2((gl_VertexID == 1)? 3.0 : -1.0, (gl_VertexID == 2)? 3.0 : -1.0);
    v_uv = position*0.5 + 0.5;
    gl_Position = vec4(position, 0.0, 1.0);
}
)SKY";

constexpr const char* SkyCopyFragmentShader = R"SKY(
#version 460 core

in vec2 v_uv;
out vec4 fragColor;

uniform sampler2D u_source;

void main()
{
    fragColor = texture(u_source, v_uv);
}
)SKY";

f32 SmoothStep(const f32 edge0, const f32 edge1, const f32 value) {
    const f32 t = std::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);

    return t * t * (3.0f - (2.0f * t));
}

bool HasCurrentContext() {
    if (GetCurrentWindow() == nullptr || glCreateTextures == nullptr) {
        SLOGE << "SkyDome: kein aktiver OpenGL-Kontext (CreateWindow noetig)";

        return false;
    }

    return true;
}

GLuint CompileStage(const GLenum type, const char* source) {
    const GLuint stage = glCreateShader(type);

    glShaderSource(stage, 1, &source, nullptr);
    glCompileShader(stage);

    GLint compiled = GL_FALSE;

    glGetShaderiv(stage, GL_COMPILE_STATUS, &compiled);

    if (compiled == GL_FALSE) {
        char log[4096] = {0};

        glGetShaderInfoLog(stage, sizeof(log) - 1, nullptr, log);
        SLOGE << "SkyDome: Shader laesst sich nicht uebersetzen: " << log;
        glDeleteShader(stage);

        return 0;
    }

    return stage;
}

GLuint LinkProgram(const GLuint vertex, const GLuint fragment) {
    const GLuint program = glCreateProgram();

    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);

    glDeleteShader(vertex);
    glDeleteShader(fragment);

    GLint linked = GL_FALSE;

    glGetProgramiv(program, GL_LINK_STATUS, &linked);

    if (linked == GL_FALSE) {
        char log[4096] = {0};

        glGetProgramInfoLog(program, sizeof(log) - 1, nullptr, log);
        SLOGE << "SkyDome: Programm laesst sich nicht linken: " << log;
        glDeleteProgram(program);

        return 0;
    }

    return program;
}

// 3D-Noise fuer die Wolkenschicht, per Compute-Shader erzeugt
GLuint CreateNoiseVolume(const i32 size) {
    if (glDispatchCompute == nullptr || glBindImageTexture == nullptr ||
        glTextureStorage3D == nullptr) {
        SLOGE << "SkyDome: Compute-Shader oder 3D-Texturen werden nicht unterstuetzt";
        return 0;
    }

    const GLuint compute = CompileStage(GL_COMPUTE_SHADER, NoiseComputeShader);

    if (compute == 0)
        return 0;

    const GLuint program = glCreateProgram();

    glAttachShader(program, compute);
    glLinkProgram(program);
    glDeleteShader(compute);

    GLint linked = GL_FALSE;

    glGetProgramiv(program, GL_LINK_STATUS, &linked);

    if (linked == GL_FALSE) {
        char log[4096] = {0};

        glGetProgramInfoLog(program, sizeof(log) - 1, nullptr, log);
        SLOGE << "SkyDome: Compute-Programm laesst sich nicht linken: " << log;
        glDeleteProgram(program);

        return 0;
    }

    const i32 mipLevels = 1 + static_cast<i32>(std::floor(std::log2(static_cast<f32>(size))));

    GLuint texture = 0;

    glCreateTextures(GL_TEXTURE_3D, 1, &texture);
    glTextureStorage3D(texture, mipLevels, GL_RGBA16F, size, size, size);
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_R, GL_REPEAT);

    GetGLState().useProgram(program);
    glBindImageTexture(0, texture, 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    glUniform1i(glGetUniformLocation(program, "u_size"), size);
    glUniform1i(glGetUniformLocation(program, "u_fbmPeriod"), 6);
    glUniform1i(glGetUniformLocation(program, "u_worleyPeriod"), 12);

    const i32 groups = (size + 7) / 8;

    glDispatchCompute(static_cast<GLuint>(groups), static_cast<GLuint>(groups),
                      static_cast<GLuint>(groups));
    glMemoryBarrier(GL_TEXTURE_UPDATE_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    GetGLState().useProgram(0);

    glDeleteProgram(program);

    glGenerateTextureMipmap(texture);

    return texture;
}
} // namespace

SkyDome::~SkyDome() {
    unload();
}

SkyDome::SkyDome(SkyDome&& other) noexcept
    : m_config(other.m_config), m_animationTime(other.m_animationTime),
      m_starAngle(other.m_starAngle), m_program(other.m_program),
      m_vertexArray(other.m_vertexArray), m_noiseTexture(other.m_noiseTexture),
      m_copyProgram(other.m_copyProgram), m_copySource(other.m_copySource),
      m_scaledFramebuffer(other.m_scaledFramebuffer), m_scaledColor(other.m_scaledColor),
      m_scaledWidth(other.m_scaledWidth), m_scaledHeight(other.m_scaledHeight),
      m_scaledHdr(other.m_scaledHdr), m_uniforms(other.m_uniforms),
      m_sunDirection(other.m_sunDirection), m_moonDirection(other.m_moonDirection) {
    other.m_program = 0;
    other.m_vertexArray = 0;
    other.m_noiseTexture = 0;
    other.m_copyProgram = 0;
    other.m_scaledFramebuffer = 0;
    other.m_scaledColor = 0;
}

SkyDome& SkyDome::operator=(SkyDome&& other) noexcept {
    if (this == &other)
        return *this;

    unload();

    m_config = other.m_config;
    m_animationTime = other.m_animationTime;
    m_starAngle = other.m_starAngle;
    m_program = other.m_program;
    m_vertexArray = other.m_vertexArray;
    m_noiseTexture = other.m_noiseTexture;
    m_copyProgram = other.m_copyProgram;
    m_copySource = other.m_copySource;
    m_scaledFramebuffer = other.m_scaledFramebuffer;
    m_scaledColor = other.m_scaledColor;
    m_scaledWidth = other.m_scaledWidth;
    m_scaledHeight = other.m_scaledHeight;
    m_scaledHdr = other.m_scaledHdr;
    m_uniforms = other.m_uniforms;
    m_sunDirection = other.m_sunDirection;
    m_moonDirection = other.m_moonDirection;

    other.m_program = 0;
    other.m_vertexArray = 0;
    other.m_noiseTexture = 0;
    other.m_copyProgram = 0;
    other.m_scaledFramebuffer = 0;
    other.m_scaledColor = 0;

    return *this;
}

bool SkyDome::create() {
    return create(Config{});
}

bool SkyDome::create(const Config& config) {
    if (!HasCurrentContext())
        return false;

    unload();

    m_config = config;
    m_config.noiseSize = std::clamp(config.noiseSize, 16, 128);
    m_config.cloudSteps = std::clamp(config.cloudSteps, 4, 128);
    m_config.renderScale = std::clamp(config.renderScale, 0.25f, 1.0f);

    const GLuint vertex = CompileStage(GL_VERTEX_SHADER, SkyVertexShader);
    const GLuint fragment = CompileStage(GL_FRAGMENT_SHADER, SkyFragmentShader);

    if ((vertex == 0) || (fragment == 0))
        return false;

    m_program = LinkProgram(vertex, fragment);

    if (m_program == 0)
        return false;

    // Programm zum Hochskalieren des internen Himmelsziels. Schlaegt es fehl,
    // wird weiter in voller Aufloesung gerendert.
    const GLuint copyVertex = CompileStage(GL_VERTEX_SHADER, SkyCopyVertexShader);
    const GLuint copyFragment = CompileStage(GL_FRAGMENT_SHADER, SkyCopyFragmentShader);
    if ((copyVertex != 0) && (copyFragment != 0)) {
        m_copyProgram = LinkProgram(copyVertex, copyFragment);
        if (m_copyProgram != 0) {
            m_copySource = glGetUniformLocation(m_copyProgram, "u_source");
        }
    } else {
        if (copyVertex != 0)
            glDeleteShader(copyVertex);
        if (copyFragment != 0)
            glDeleteShader(copyFragment);
    }

    m_uniforms.inverseViewProjection = glGetUniformLocation(m_program, "u_invViewProj");
    m_uniforms.cameraPosition = glGetUniformLocation(m_program, "u_cameraPosition");
    m_uniforms.sunDirection = glGetUniformLocation(m_program, "u_sunDirection");
    m_uniforms.moonDirection = glGetUniformLocation(m_program, "u_moonDirection");
    m_uniforms.time = glGetUniformLocation(m_program, "u_time");
    m_uniforms.starAngle = glGetUniformLocation(m_program, "u_starAngle");
    m_uniforms.cloudNoise = glGetUniformLocation(m_program, "u_cloudNoise");
    m_uniforms.cloudCoverage = glGetUniformLocation(m_program, "u_cloudCoverage");
    m_uniforms.cloudOpacity = glGetUniformLocation(m_program, "u_cloudOpacity");
    m_uniforms.cloudScale = glGetUniformLocation(m_program, "u_cloudScale");
    m_uniforms.cloudWind = glGetUniformLocation(m_program, "u_cloudWind");
    m_uniforms.cloudSteps = glGetUniformLocation(m_program, "u_cloudSteps");
    m_uniforms.starsStrength = glGetUniformLocation(m_program, "u_starsStrength");
    m_uniforms.sunStrength = glGetUniformLocation(m_program, "u_sunStrength");
    m_uniforms.moonStrength = glGetUniformLocation(m_program, "u_moonStrength");
    m_uniforms.exposure = glGetUniformLocation(m_program, "u_exposure");
    m_uniforms.hdrOutput = glGetUniformLocation(m_program, "u_hdrOutput");

    glCreateVertexArrays(1, &m_vertexArray);

    // Ohne sichtbare Wolken wird kein Volumen erzeugt; das spart Speicher und
    // funktioniert auch auf Treibern ohne Compute-Shader.
    if (m_config.clouds && m_config.cloudOpacity > 0.0f) {
        m_noiseTexture = CreateNoiseVolume(m_config.noiseSize);

        if (m_noiseTexture == 0) {
            SLOGE << "SkyDome: Wolkenvolumen laesst sich nicht erzeugen";

            unload();

            return false;
        }
    }

    setTimeOfDay(m_config.timeOfDay);

    SLOGD << "SkyDome bereit: " << m_config.noiseSize << "^3 Wolkenvolumen, " << m_config.cloudSteps
          << " Schritte, Tageszeit " << m_config.timeOfDay << " h";

    return true;
}

void SkyDome::unload() {
    if (GetCurrentWindow() != nullptr) {
        if (m_program != 0)
            glDeleteProgram(m_program);
        if (m_copyProgram != 0)
            glDeleteProgram(m_copyProgram);
        if (m_vertexArray != 0)
            glDeleteVertexArrays(1, &m_vertexArray);
        if (m_noiseTexture != 0)
            glDeleteTextures(1, &m_noiseTexture);
        if (m_scaledFramebuffer != 0)
            glDeleteFramebuffers(1, &m_scaledFramebuffer);
        if (m_scaledColor != 0)
            glDeleteTextures(1, &m_scaledColor);
    }

    m_program = 0;
    m_copyProgram = 0;
    m_copySource = -1;
    m_vertexArray = 0;
    m_noiseTexture = 0;
    m_scaledFramebuffer = 0;
    m_scaledColor = 0;
    m_scaledWidth = 0;
    m_scaledHeight = 0;
    m_scaledHdr = false;
}

bool SkyDome::isValid() const {
    return m_program != 0;
}

void SkyDome::update(const f32 deltaTime) {
    m_animationTime += deltaTime;
    m_starAngle = (m_config.timeOfDay / 24.0f) * 2.0f * Pi;
}

void SkyDome::setTimeOfDay(const f32 hours) {
    m_config.timeOfDay = std::fmod(std::fmod(hours, 24.0f) + 24.0f, 24.0f);

    // Sonne laeuft auf einem um celestialTilt geneigten Kreis:
    // 6 h Aufgang, 12 h hoechster Stand, 18 h Untergang
    const f32 angle = ((m_config.timeOfDay - 6.0f) / 24.0f) * 2.0f * Pi;

    const f32 tilt = std::clamp(m_config.celestialTilt, 0.2f, 1.0f);
    const vec3 east(1.0f, 0.0f, 0.0f);
    const vec3 tiltedUp(0.0f, tilt, std::sqrt(std::max(0.0f, 1.0f - (tilt * tilt))));

    m_sunDirection = glm::normalize((std::cos(angle) * east) + (std::sin(angle) * tiltedUp));
    m_moonDirection = glm::normalize(-m_sunDirection + vec3(0.18f, 0.22f, -0.12f));

    m_starAngle = (m_config.timeOfDay / 24.0f) * 2.0f * Pi;
}

f32 SkyDome::timeOfDay() const {
    return m_config.timeOfDay;
}

void SkyDome::setCloudCoverage(const f32 coverage) {
    m_config.cloudCoverage = std::clamp(coverage, 0.0f, 1.0f);
}

f32 SkyDome::cloudCoverage() const {
    return m_config.cloudCoverage;
}

void SkyDome::setCloudOpacity(const f32 opacity) {
    m_config.cloudOpacity = std::clamp(opacity, 0.0f, 1.0f);
}

f32 SkyDome::cloudOpacity() const {
    return m_config.cloudOpacity;
}

void SkyDome::setCloudWind(const vec2& wind) {
    m_config.cloudWind = wind;
}

vec2 SkyDome::cloudWind() const {
    return m_config.cloudWind;
}

void SkyDome::setCloudSteps(const i32 steps) {
    m_config.cloudSteps = std::clamp(steps, 4, 128);
}

i32 SkyDome::cloudSteps() const {
    return m_config.cloudSteps;
}

void SkyDome::setRenderScale(const f32 scale) {
    m_config.renderScale = std::clamp(scale, 0.25f, 1.0f);
}

f32 SkyDome::renderScale() const {
    return m_config.renderScale;
}

void SkyDome::setStarsStrength(const f32 strength) {
    m_config.starsStrength = std::clamp(strength, 0.0f, 1.0f);
}

f32 SkyDome::starsStrength() const {
    return m_config.starsStrength;
}

void SkyDome::setExposure(const f32 exposure) {
    m_config.exposure = std::max(0.0f, exposure);
}

f32 SkyDome::exposure() const {
    return m_config.exposure;
}

void SkyDome::setHdrOutput(const bool hdr) {
    m_config.hdrOutput = hdr;
}

bool SkyDome::hdrOutput() const {
    return m_config.hdrOutput;
}

void SkyDome::setCloudsVisible(const bool visible) {
    m_config.clouds = visible;
}

bool SkyDome::cloudsVisible() const {
    return m_config.clouds;
}

u32 SkyDome::noiseTexture() const {
    return m_noiseTexture;
}

i32 SkyDome::noiseSize() const {
    return m_config.noiseSize;
}

vec3 SkyDome::sunDirection() const {
    return m_sunDirection;
}

vec3 SkyDome::moonDirection() const {
    return m_moonDirection;
}

void SkyDome::draw(const mat4& inverseViewProjection, const vec3& cameraPosition) const {
    if (!isValid())
        return;

    GLint drawFramebuffer = 0;
    GLint viewport[4] = {};
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &drawFramebuffer);
    glGetIntegerv(GL_VIEWPORT, viewport);

    const i32 targetWidth = viewport[2];
    const i32 targetHeight = viewport[3];
    bool scaleDown = (m_config.renderScale < 0.999f) && (m_copyProgram != 0) &&
                     (glCreateFramebuffers != nullptr) &&
                     (glNamedFramebufferTexture != nullptr) && (targetWidth > 0) &&
                     (targetHeight > 0);

    if (scaleDown) {
        const i32 scaledWidth =
            std::max(1, static_cast<i32>(std::lround(targetWidth * m_config.renderScale)));
        const i32 scaledHeight =
            std::max(1, static_cast<i32>(std::lround(targetHeight * m_config.renderScale)));

        if (m_scaledFramebuffer == 0)
            glCreateFramebuffers(1, &m_scaledFramebuffer);

        if ((m_scaledColor == 0) || (m_scaledWidth != scaledWidth) ||
            (m_scaledHeight != scaledHeight) || (m_scaledHdr != m_config.hdrOutput)) {
            if (m_scaledColor == 0)
                glCreateTextures(GL_TEXTURE_2D, 1, &m_scaledColor);

            glTextureStorage2D(m_scaledColor, 1,
                               m_config.hdrOutput ? GL_RGBA16F : GL_RGBA8, scaledWidth,
                               scaledHeight);
            glTextureParameteri(m_scaledColor, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTextureParameteri(m_scaledColor, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTextureParameteri(m_scaledColor, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTextureParameteri(m_scaledColor, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glNamedFramebufferTexture(m_scaledFramebuffer, GL_COLOR_ATTACHMENT0, m_scaledColor, 0);
            glNamedFramebufferDrawBuffer(m_scaledFramebuffer, GL_COLOR_ATTACHMENT0);

            m_scaledWidth = scaledWidth;
            m_scaledHeight = scaledHeight;
            m_scaledHdr = m_config.hdrOutput;
        }

        if (glCheckNamedFramebufferStatus != nullptr &&
            glCheckNamedFramebufferStatus(m_scaledFramebuffer, GL_FRAMEBUFFER) !=
                GL_FRAMEBUFFER_COMPLETE) {
            scaleDown = false;
        } else {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_scaledFramebuffer);
            GetGLState().setViewport(0, 0, scaledWidth, scaledHeight);
        }
    }

    GLState& state = GetGLState();
    state.setCapability(GL_DEPTH_TEST, false);
    state.setDepthMask(false);
    state.setCapability(GL_CULL_FACE, false);
    state.setCapability(GL_BLEND, false);

    state.useProgram(m_program);

    glUniformMatrix4fv(m_uniforms.inverseViewProjection, 1, GL_FALSE, &inverseViewProjection[0][0]);
    glUniform3f(m_uniforms.cameraPosition, cameraPosition.x, cameraPosition.y, cameraPosition.z);
    glUniform3f(m_uniforms.sunDirection, m_sunDirection.x, m_sunDirection.y, m_sunDirection.z);
    glUniform3f(m_uniforms.moonDirection, m_moonDirection.x, m_moonDirection.y, m_moonDirection.z);
    glUniform1f(m_uniforms.time, m_animationTime);
    glUniform1f(m_uniforms.starAngle, m_starAngle);

    const bool stars = m_config.stars && (m_config.starsStrength > 0.0f);

    // Sterne verschwinden mit der Sonne (Beleuchtungsstärke wie im Vorbild)
    glUniform1f(m_uniforms.starsStrength,
                stars
                    ? m_config.starsStrength * (1.0f - SmoothStep(-0.10f, 0.02f, m_sunDirection.y))
                    : 0.0f);
    glUniform1f(m_uniforms.sunStrength, m_config.sun ? 1.0f : 0.0f);
    glUniform1f(m_uniforms.moonStrength, m_config.moon ? 1.0f : 0.0f);
    glUniform1f(m_uniforms.exposure, m_config.exposure);
    glUniform1f(m_uniforms.hdrOutput, m_config.hdrOutput ? 1.0f : 0.0f);

    glUniform1f(m_uniforms.cloudCoverage, m_config.cloudCoverage);
    glUniform1f(m_uniforms.cloudOpacity, m_config.clouds ? m_config.cloudOpacity : 0.0f);
    glUniform1f(m_uniforms.cloudScale, m_config.cloudScale);
    glUniform2f(m_uniforms.cloudWind, m_config.cloudWind.x, m_config.cloudWind.y);
    glUniform1i(m_uniforms.cloudSteps, m_config.cloudSteps);

    if (m_noiseTexture != 0)
        glBindTextureUnit(0, m_noiseTexture);
    glUniform1i(m_uniforms.cloudNoise, 0);

    state.bindVertexArray(m_vertexArray);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    if (scaleDown) {
        // Zurueck in das eigentliche Ziel und das kleinere Himmelsbild
        // bilinear hochskalieren.
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(drawFramebuffer));
        state.setViewport(viewport[0], viewport[1], targetWidth, targetHeight);

        state.useProgram(m_copyProgram);
        glBindTextureUnit(0, m_scaledColor);
        glUniform1i(m_copySource, 0);
        state.bindVertexArray(m_vertexArray);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // Programm vor der VAO loesen, damit das Umschalten der Attributbelegung
    // keine Shader-Neukompilierung ausloest.
    state.useProgram(0);
    state.bindVertexArray(0);

    glBindTextureUnit(0, 0);

    state.setDepthMask(true);
    state.setCapability(GL_DEPTH_TEST, true);
}

} // namespace sgl
