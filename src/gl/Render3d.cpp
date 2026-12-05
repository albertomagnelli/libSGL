#include <sgl/Render3d.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cctype>
#include <cstring>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_transform.hpp>

#include <sgl/Context.hpp>
#include <sgl/Font.hpp>
#include <sgl/GL.hpp>
#include <sgl/GLState.hpp>
#include <sgl/GpuDebug.hpp>
#include <sgl/GpuTimer.hpp>
#include <sgl/Log.hpp>
#include <sgl/Material.hpp>
#include <sgl/Model.hpp>
#include <sgl/Shader.hpp>
#include <sgl/ShaderBackground.hpp>
#include <sgl/SkyDome.hpp>
#include <sgl/Skybox.hpp>
#include <sgl/Texture.hpp>
#include <sgl/Window.hpp>

#include "Primitives3d.hpp"
#include "gl/GlBuffer.hpp"

namespace sgl {

using namespace gl;

namespace detail {

struct Batch3dAccess {
    static const std::vector<Batch3d::Instance>& Instances(const Batch3d& batch) {
        return batch.m_instances;
    }

    static void AddMesh(Batch3d& batch, const Mesh& mesh, const mat4& transform,
                        const AssetId meshId = {}, const AssetId materialId = {},
                        const u32 group = kNoDrawGroup3d,
                        const RenderContentKind kind = RenderContentKind::Unknown) {
        Batch3d::Instance instance;
        instance.mesh = &mesh;
        instance.transform = transform;
        instance.material = mesh.getMaterial().get();
        instance.meshId = meshId;
        instance.materialId = materialId;
        instance.group = group;
        instance.kind = kind;
        batch.m_instances.push_back(instance);
        ++batch.m_revision;
    }

    static void AddMaterial(Batch3d& batch, const Mesh& mesh, const mat4& transform,
                            const Material& material, const AssetId meshId = {},
                            const AssetId materialId = {}, const u32 group = kNoDrawGroup3d,
                            const RenderContentKind kind = RenderContentKind::Unknown) {
        Batch3d::Instance instance;
        instance.mesh = &mesh;
        instance.transform = transform;
        instance.material = &material;
        instance.meshId = meshId;
        instance.materialId = materialId;
        instance.group = group;
        instance.kind = kind;
        batch.m_instances.push_back(instance);
        ++batch.m_revision;
    }

    // Ersetzt nur die Transform-Matrix einer Instanz. Instanzmenge und
    // Einfuegereihenfolge bleiben gleich, damit der Renderer die betroffenen
    // Instanzdaten gezielt nachladen kann.
    static bool SetTransform(Batch3d& batch, const std::size_t index, const mat4& transform) {
        if (index >= batch.m_instances.size()) return false;

        Batch3d::Instance& instance = batch.m_instances[index];
        if (std::memcmp(&instance.transform, &transform, sizeof(mat4)) == 0) return false;

        instance.transform = transform;
        ++batch.m_revision;
        return true;
    }

    static void AddColored(Batch3d& batch, const Mesh& mesh, const mat4& transform,

                           const Color color, const f32 metallic, const f32 roughness) {
        Batch3d::Instance instance;
        instance.mesh = &mesh;
        instance.transform = transform;
        instance.overrideMaterial.active = true;
        instance.overrideMaterial.albedo = color;
        instance.overrideMaterial.metallic = metallic;
        instance.overrideMaterial.roughness = roughness;
        batch.m_instances.push_back(instance);
        ++batch.m_revision;
    }

    static const Mesh* AddTextMesh(Batch3d& batch, Mesh mesh) {
        batch.m_textMeshes.push_back(std::make_unique<Mesh>(std::move(mesh)));
        ++batch.m_revision;
        return batch.m_textMeshes.back().get();
    }
};

}  // namespace detail

namespace {

Render3dStats RenderFrame(std::span<const Batch3d*> batches,
                          const Render3dSettings& settings);

constexpr f32 kEpsilon = 1e-6f;

// ─── Batch-Zugriff ──────────────────────────────────────────────────────────

Batch3d* g_collectingBatch = nullptr;
bool     g_warnedNoCollection = false;

// ─── GPU-Ressourcen ─────────────────────────────────────────────────────────

struct GpuMesh3d {
    u32         firstIndex{0};
    u32         indexCount{0};
    i32         baseVertex{0};
    Aabb        bounds{};
    const void* vertexData{nullptr};
    std::size_t vertexCount{0};
    const void* indexData{nullptr};
    std::size_t indexCountCpu{0};
    u64         revision{0};
    AssetId     assetId{};

    // Frame, in dem das Mesh zuletzt in einem Frame vorkam. Der Pool benutzt ihn
    // fuer die Karenzzeit, bevor er die Range endgueltig freigibt.
    u64         lastUse{0};
};

struct GeometryPool3d {
    u32 vao{0};
    u32 vbo{0};
    u32 ebo{0};

    // CPU-Spiegel der GPU-Puffer. Die Range eines Meshes bleibt erhalten, solange
    // das Mesh im Pool lebt: neue Meshes werden in freien Raum angehaengt,
    // vorhandene nur bei geaenderten Daten neu hochgeladen.
    std::vector<MeshVertex> vertices;
    std::vector<u32>        indices;
    std::size_t             vertexCapacity{0};
    std::size_t             indexCapacity{0};

    // Harte Obergrenze fuer die GPU-Bytes des Pools (0 = unbegrenzt). Sie begrenzt
    // das Wachstum der Kapazitaet und zwingt toten Raum in einen kompakten
    // Neuaufbau.
    std::size_t             maxBytes{0};

    std::unordered_map<const Mesh*, GpuMesh3d> meshes;

    // Zweiter Index: AssetId -> Meshzeiger. Ueber ihn findet der Pool seinen
    // Eintrag wieder, wenn das Mesh-Objekt umgezogen ist, die Daten aber dieselben
    // geblieben sind.
    std::unordered_map<AssetId, const Mesh*, AssetIdHash> byAsset;

    u64 rebuilds{0};
    u64 appends{0};
    u64 updates{0};
    u64 rebinds{0};
    u64 evictions{0};
    u64 cacheHits{0};
    u64 revision{0};

    // Compaction aus dem Intervall (poolCompactionFrames), also ein Neuaufbau trotz
    // fehlender Fragmentierungsregel. `lastCompaction` haelt den Frame dieses
    // Zeitpunkts, damit das Intervall nicht pro Frame neu beginnt.
    u64 compactions{0};
    u64 lastCompaction{0};

    // Zaehlt EnsureMeshes-Aufrufe; die Karenzzeit der Pool-Eintraege daran fest.
    u64 frame{0};
};

// GPU-Raum des Pools: allokierte Kapazitaet, genutzter Range-Bereich (inklusive
// toter Raum aus Entfernungen) und tatsaechlich lebende Mesh-Daten.
std::size_t PoolCapacityBytes(const GeometryPool3d& pool) {
    return pool.vertexCapacity * sizeof(MeshVertex) + pool.indexCapacity * sizeof(u32);
}

std::size_t PoolUsedBytes(const GeometryPool3d& pool) {
    return pool.vertices.size() * sizeof(MeshVertex) + pool.indices.size() * sizeof(u32);
}

std::size_t PoolLiveBytes(const GeometryPool3d& pool) {
    std::size_t vertices = 0;
    std::size_t indices = 0;
    for (const auto& [mesh, entry] : pool.meshes) {
        vertices += entry.vertexCount;
        indices += entry.indexCountCpu;
    }
    return vertices * sizeof(MeshVertex) + indices * sizeof(u32);
}

struct GpuMaterial3d {
    u64 id{0};
    AssetId assetId{};
    Texture2d albedo;
    Texture2d metallic;
    Texture2d roughness;
    Texture2d ao;
    Texture2d normal;
    Texture2d emissive;

    u64 albedoHandle{0};
    u64 metallicHandle{0};
    u64 roughnessHandle{0};
    u64 aoHandle{0};
    u64 normalHandle{0};
    u64 emissiveHandle{0};

    vec4 albedoFactor{1.0f};
    vec4 emissiveFactor{0.0f};
    f32  metallicFactor{1.0f};
    f32  roughnessFactor{1.0f};
    f32  aoFactor{1.0f};
    f32  normalScale{1.0f};
    f32  occlusionStrength{1.0f};
    f32  emissiveStrength{1.0f};
    f32  alphaCutoff{0.5f};
    u32  alphaMode{0};
};

// Muss exakt dem std430-Layout im Shader entsprechen.
struct MaterialRecord {
    uvec2 albedoHandle{0};
    uvec2 metallicHandle{0};
    uvec2 roughnessHandle{0};
    uvec2 aoHandle{0};
    uvec2 normalHandle{0};
    uvec2 emissiveHandle{0};
    vec4 albedoFactor{1.0f};
    vec4 emissiveFactor{0.0f};
    vec4 params0{1.0f, 1.0f, 1.0f, 1.0f};  // metallic, roughness, ao, normalScale
    vec4 params1{1.0f, 1.0f, 0.5f, 0.0f};  // occlusion, emissive, alphaCutoff, alphaMode
    vec4 params2{0.0f};                    // x = hasNormalMap
};
static_assert(sizeof(MaterialRecord) == 128, "MaterialRecord-Layout");

struct DrawElementsIndirectCommand {
    u32 indexCount{0};
    u32 instanceCount{0};
    u32 firstIndex{0};
    i32 baseVertex{0};
    u32 baseInstance{0};
};
static_assert(sizeof(DrawElementsIndirectCommand) == 20, "Indirect-Command-Layout");

struct RenderTarget3d {
    u32 fbo{0};
    u32 color{0};
    u32 resolve{0};
    u32 resolveFbo{0};
    u32 depth{0};
    i32 width{0};
    i32 height{0};
    i32 samples{1};
};

struct GBuffer3d {
    u32 fbo{0};
    u32 albedo{0};
    u32 normal{0};
    u32 emissive{0};
    u32 depth{0};
    i32 width{0};
    i32 height{0};
    i32 samples{1};
};

struct ShadowTarget3d {
    u32 fbo{0};
    u32 depth{0};
    i32 width{0};
    i32 height{0};
};

struct PointShadowTarget3d {
    u32 cube{0};
    u32 fbo{0};
    i32 size{0};
};

struct Bindless3d {
    bool available{false};

    using PFN_GetTextureHandle = GLuint64(GL_APIENTRY*)(GLuint);
    using PFN_MakeResident = void(GL_APIENTRY*)(GLuint64);
    using PFN_MakeNonResident = void(GL_APIENTRY*)(GLuint64);

    PFN_GetTextureHandle getTextureHandle{nullptr};
    PFN_MakeResident      makeResident{nullptr};
    PFN_MakeNonResident   makeNonResident{nullptr};
};

struct FrameBuffers3d {
    glbuffer::RingBuffer instanceMatricesRing;
    glbuffer::RingBuffer instanceCommandsRing;
    glbuffer::RingBuffer boundsMinRing;
    glbuffer::RingBuffer boundsMaxRing;
    glbuffer::RingBuffer commandInfoRing;
    glbuffer::RingBuffer commandsRing;
    glbuffer::RingBuffer visibleIndicesRing;
    glbuffer::RingBuffer materialsRing;
    glbuffer::RingBuffer countersRing;

    u32 instanceMatrices{0};
    u32 instanceCommands{0};
    u32 boundsMin{0};
    u32 boundsMax{0};
    u32 commandInfo{0};
    u32 commands{0};
    u32 visibleIndices{0};
    u32 counters{0};
    u32 materials{0};
    u32 lightUbo{0};
    u32 shadowUbo{0};
    u32 frustumUbo{0};

    std::array<glbuffer::RingBuffer::Slot*, 9> frameSlots{};
    glbuffer::RingBuffer::Slot* visibleIndicesSlot{nullptr};
    glbuffer::RingBuffer::Slot* commandsSlot{nullptr};
    glbuffer::RingBuffer::Slot* countersSlot{nullptr};
};

struct FrameData;

// Wiederverwendbares CPU-Layout eines Batches: Zeiger auf die Instanzen in der
// Einfuegereihenfolge des Batches. Es gilt nur, solange Batch-Id, Revision und
// Instanzanzahl unveraendert bleiben.
struct BatchLayout3d {
    u64                                batchId{0};
    u64                                revision{0};
    std::size_t                        instanceCount{0};
    std::vector<const Batch3d::Instance*> instances;
};

struct MaterialBinding {
    MaterialRecord     record{};
    const GpuMaterial3d* gpu{nullptr};
};

struct CommandGroup {
    const Mesh*          mesh{nullptr};
    const Material*      material{nullptr};
    Batch3d::MaterialOverride overrideMaterial{};
    u32                  firstCommand{0};
    u32                  commandCount{0};
    bool                 castsShadow{true};
    u32                  group{kNoDrawGroup3d};
    RenderContentKind    kind{RenderContentKind::Unknown};
    MaterialBinding      binding{};
};

// Fertiges Frame-Layout: Sortierung, Draw-Gruppen, indirekte Kommandos und
// Instanztransformationen. Es wiederverwendet alles, was sich ohne Aenderung
// der eingereichten Batches, der Mesh-Daten und der Materialien ergibt.
struct FrameLayout3d {
    u64  contentKey{0};
    u64  poolRevision{0};
    bool valid{false};

    // Aufteilung der Kommandoliste in Dreiecke und Linien (siehe FrameData).
    u32  lineCommandStart{0};

    std::vector<const Batch3d::Instance*> sorted;
    std::vector<const Mesh*>              uniqueMeshes;
    std::vector<CommandGroup>             groups;
    std::vector<MaterialRecord>           materials;
    std::vector<DrawElementsIndirectCommand> commands;
    std::vector<vec4>                     boundsMin;
    std::vector<vec4>                     boundsMax;
    std::vector<u32>                      commandMaterial;
    std::vector<uvec4>                    commandInfo;
    std::vector<mat4>                     instanceMatrices;
    std::vector<u32>                      instanceCommands;
};

struct Render3dDevice {
    u64 contextId{0};

    GeometryPool3d pool;

    // Frames, die ein Pool-Eintrag ohne Verwendung überleben darf. 0 = sofort
    // entfernen, sobald das Mesh in einem Frame fehlt.
    u64 meshGraceFrames{120};

    // Harte Obergrenze fuer Pool-Eintraege. 0 = unbegrenzt.
    std::size_t maxPoolMeshes{0};

    // Intervall fuer den gezielten Compaction-Zeitpunkt: alle so vielen Frames wird
    // der Pool verdichtet, wenn toter Raum steht. 0 = nur bei Fragmentierung oder
    // Byte-Grenze.
    u64 poolCompactionFrames{240};

    // Harte Obergrenze fuer die GPU-Bytes der persistenten Instanzpuffer. 0 = unbegrenzt.
    std::size_t maxInstanceBytes{0};

    // Draw-Bereiche des letzten Frames (Diagnose fuer die Draw-Gruppen der Engine).
    std::vector<DrawRangeInfo3d> lastDrawRanges;

    // GPU-Materialien liegen auf dem Heap: ihre Adresse bleibt stabil, auch wenn ein
    // Eintrag auf einen neuen Objektzeiger umgehaengt wird. Caches duerfen daher auf
    // sie zeigen.
    std::unordered_map<const Material*, std::unique_ptr<GpuMaterial3d>> materials;

    // AssetId -> Materialzeiger: damit ein GPU-Material wieder gefunden wird, wenn
    // das Material-Objekt umgezogen ist, seine Revision aber gleich geblieben ist.
    std::unordered_map<AssetId, const Material*, AssetIdHash> materialAssets;
    Texture2d white;
    Texture2d flatNormal;

    u64 materialUploads{0};
    u64 materialRebinds{0};
    u64 instanceUploads{0};

    std::unordered_map<const Batch3d*, BatchLayout3d> batchLayouts;
    u64 batchLayoutRebuilds{0};
    u64 batchLayoutCacheHits{0};

    FrameLayout3d frameLayout;
    u64           frameLayoutRebuilds{0};
    u64           frameLayoutCacheHits{0};

    // Persistente Instanzdaten: bleibt das Frame-Layout unveraendert, liegen die
    // Instanzmatrizen und -kommandos schon auf der GPU und muessen nicht erneut
    // hochgeladen werden.
    u32        persistentInstanceMatrices{0};
    u32        persistentInstanceCommands{0};
    std::size_t instanceMatrixCapacity{0};
    std::size_t instanceCommandCapacity{0};
    u64        persistentInstanceKey{0};
    u64        persistentInstanceRevision{0};
    bool       persistentInstanceValid{false};
    u64        instanceUploadSkips{0};

    // CPU-Spiegel der persistenten Instanzdaten. Er zeigt, was wirklich auf der
    // GPU liegt, und erlaubt es, nach einer Einzel-Aenderung nur die betroffenen
    // Instanzen nachzuladen.
    std::vector<mat4> persistentMatrixData;
    std::vector<u32>  persistentCommandData;
    u64               instanceSlotUploads{0};

    Bindless3d bindless;
    bool       bindlessActive{false};
    u64        whiteHandle{0};
    u64        flatNormalHandle{0};

    Shader forwardBindless;
    Shader forwardClassic;
    Shader gbufferBindless;
    Shader gbufferClassic;
    Shader lighting;
    Shader lightingMsaa;
    Shader shadow;
    Shader pointShadow;
    Shader tonemap;
    Shader cull;
    Shader finalize;

    RenderTarget3d hdr;
    GBuffer3d     gbuffer;
    std::array<ShadowTarget3d, kMaxShadowCascades> shadows{};
    std::array<PointShadowTarget3d, kMaxPointShadowLights> pointShadows{};
    u32 shadowFallback{0};
    u32 pointShadowFallback{0};
    u32 pointShadowActive{0};

    FrameBuffers3d buffers;
    std::unique_ptr<FrameData> frame;
    u32 emptyVao{0};
    bool warnedMsaaFallback{false};
    GpuTimer frameTimer;
    u32 textureBinds{0};
    PostPipeline postPipeline;
};

struct FrameData {
    std::vector<mat4>        instanceMatrices;
    std::vector<u32>         instanceCommands;
    std::vector<vec4>        boundsMin;
    std::vector<vec4>        boundsMax;
    std::vector<uvec4>       commandInfo;
    std::vector<DrawElementsIndirectCommand> commands;
    std::vector<MaterialRecord> materials;
    std::vector<u32>         commandMaterial;
    std::vector<u32>         visible;
    std::vector<CommandGroup> groups;
    std::vector<const Mesh*> uniqueMeshes;
    std::vector<const Batch3d::Instance*> sorted;
    std::unordered_set<const Mesh*> meshSet;

    // Erste Kommandozeile, die mit GL_LINES gezeichnet wird. Linien-Gruppen stehen
    // am Ende der Kommandoliste, damit ein Bindless-Frame mit zwei Aufrufen auskommt.
    u32 lineCommandStart{0};

    // Schluessel des Frame-Layouts: er entscheidet, ob die persistenten
    // Instanzdaten dieses Frames wiederverwendet werden duerfen.
    u64 contentKey{0};
};

// ─── Shader-Quellen ─────────────────────────────────────────────────────────

const char* const kVertexShader = R"(
#ifdef MULTIDRAW
#extension GL_ARB_shader_draw_parameters : require
#endif

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUv;
layout(location = 3) in vec4 aTangent;
layout(location = 6) in vec4 aColor;

layout(std430, binding = 1) readonly buffer InstanceMatrices { mat4 uInstanceMatrices[]; };
layout(std430, binding = 3) readonly buffer VisibleIndices { uint uVisibleIndices[]; };
layout(std430, binding = 8) readonly buffer CommandInfo { uvec4 uCommandInfo[]; };

uniform mat4 uViewProjection;

out vec3  vWorldPos;
out vec3  vNormal;
out vec2  vUv;
out vec3  vTangent;
out float vHandedness;
out vec4  vColor;
flat out uint vMaterialIndex;

#ifndef MULTIDRAW
uniform uint uCommandIndex;
#endif

void main() {
#ifdef MULTIDRAW
    const uint command = gl_DrawIDARB;
#else
    const uint command = uCommandIndex;
#endif
    const uint instanceIndex =
        uVisibleIndices[uCommandInfo[command].z + uint(gl_InstanceID)];
    const mat4 model = uInstanceMatrices[instanceIndex];
    const vec4 world = model * vec4(aPosition, 1.0);
    const mat3 normalMatrix = transpose(inverse(mat3(model)));

    vWorldPos   = world.xyz;
    vNormal     = normalize(normalMatrix * aNormal);
    vTangent    = normalize(mat3(model) * aTangent.xyz);
    vHandedness = aTangent.w;
    vUv         = aUv;
    vColor      = aColor;
    vMaterialIndex = uCommandInfo[command].w;

    gl_Position = uViewProjection * world;
}
)";

const char* const kLightCommon = R"(
const float PI = 3.14159265359;

layout(std140, binding = 0) uniform LightBlock {
    vec4 uLightPositionType[17];
    vec4 uLightDirectionRange[17];
    vec4 uLightColorIntensity[17];
    vec4 uLightSpot[17];
    int  uLightCount;
    int  uShadowLightIndex;
} uLights;

uniform vec3 uCameraPosition;
uniform int  uShading;

vec3 LightVector(const int index, const vec3 worldPosition, out vec3 radiance) {
    const int type = int(uLights.uLightPositionType[index].w);
    vec3 direction;
    float attenuation = 1.0;

    if (type == 0) {
        direction = normalize(-uLights.uLightDirectionRange[index].xyz);
    } else {
        const vec3 toLight = uLights.uLightPositionType[index].xyz - worldPosition;
        const float distance = max(length(toLight), 1e-4);
        direction = toLight / distance;

        const float range = max(uLights.uLightDirectionRange[index].w, 1e-4);
        const float falloff = clamp(1.0 - (distance * distance) / (range * range), 0.0, 1.0);
        attenuation = (falloff * falloff) / (1.0 + distance * distance);

        if (type == 2) {
            const float cosAngle = dot(-direction, normalize(uLights.uLightDirectionRange[index].xyz));
            attenuation *= smoothstep(uLights.uLightSpot[index].y, uLights.uLightSpot[index].x, cosAngle);
        }
    }

    radiance = uLights.uLightColorIntensity[index].rgb *
               uLights.uLightColorIntensity[index].w * attenuation;
    return direction;
}

float DistributionGGX(const vec3 N, const vec3 H, const float roughness) {
    const float a = roughness * roughness;
    const float a2 = a * a;
    const float nDotH = max(dot(N, H), 0.0);
    const float denominator = (nDotH * nDotH * (a2 - 1.0) + 1.0);
    return a2 / max(PI * denominator * denominator, 1e-4);
}

float GeometrySchlickGGX(const float nDotV, const float roughness) {
    const float r = roughness + 1.0;
    const float k = (r * r) / 8.0;
    return nDotV / max(nDotV * (1.0 - k) + k, 1e-4);
}

float GeometrySmith(const vec3 N, const vec3 V, const vec3 L, const float roughness) {
    return GeometrySchlickGGX(max(dot(N, V), 0.0), roughness) *
           GeometrySchlickGGX(max(dot(N, L), 0.0), roughness);
}

vec3 FresnelSchlick(const float cosTheta, const vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

vec3 ShadePbr(const vec3 N, const vec3 V, const vec3 L, const vec3 radiance,
              const vec3 albedo, const float metallic, const float roughness) {
    const vec3 H = normalize(V + L);
    const vec3 F0 = mix(vec3(0.04), albedo, metallic);
    const float NDF = DistributionGGX(N, H, roughness);
    const float G = GeometrySmith(N, V, L, roughness);
    const vec3 F = FresnelSchlick(max(dot(H, V), 0.0), F0);
    const vec3 specular = (NDF * G * F) /
        max(4.0 * max(dot(N, V), 0.0) * max(dot(N, L), 0.0), 1e-4);
    const vec3 kD = (vec3(1.0) - F) * (1.0 - metallic);
    return (kD * albedo / PI + specular) * radiance * max(dot(N, L), 0.0);
}

vec3 ShadePhong(const vec3 N, const vec3 V, const vec3 L, const vec3 radiance,
                const vec3 albedo) {
    const float nDotL = max(dot(N, L), 0.0);
    const vec3 R = reflect(-L, N);
    const float specular = pow(max(dot(R, V), 0.0), 32.0);
    return (albedo * nDotL + vec3(specular * 0.25)) * radiance;
}

vec3 ShadeFlat(const vec3 N, const vec3 L, const vec3 radiance, const vec3 albedo) {
    return albedo * radiance * max(dot(N, L), 0.0);
}
)";

const char* const kShadowSampling = R"(
uniform sampler2DShadow uShadowMap0;
uniform sampler2DShadow uShadowMap1;
uniform sampler2DShadow uShadowMap2;
uniform sampler2DShadow uShadowMap3;
uniform mat4  uShadowMatrices[4];
uniform vec4  uShadowSplits;  // x,y,z = Split-Distanzen, w = Kaskaden
uniform vec4  uShadowParams;  // y = Normal-Bias, z = PCF, w = Radius
uniform vec4  uShadowBias;    // x,y,z,w = normierter Depth-Bias je Kaskade
uniform float uShadowStrength;

float ShadowDepthBias(const int cascade) {
    if (cascade == 0) return uShadowBias.x;
    if (cascade == 1) return uShadowBias.y;
    if (cascade == 2) return uShadowBias.z;
    return uShadowBias.w;
}

float Pcf(sampler2DShadow map, const vec3 coordinate, const vec2 texel) {
    const int radius = int(uShadowParams.w);
    float sum = 0.0;
    float taps = 0.0;
    for (int y = -radius; y <= radius; ++y) {
        for (int x = -radius; x <= radius; ++x) {
            sum += texture(map, vec3(coordinate.xy + vec2(x, y) * texel, coordinate.z));
            taps += 1.0;
        }
    }
    return sum / max(taps, 1.0);
}

float ShadowFactor(const vec3 worldPosition, const vec3 normal) {
    const int count = int(uShadowSplits.w);
    if (count <= 0) return 1.0;

    const float distance = length(worldPosition - uCameraPosition);
    int cascade = 0;
    if (distance > uShadowSplits.x) cascade = 1;
    if (distance > uShadowSplits.y) cascade = 2;
    if (distance > uShadowSplits.z) cascade = 3;
    cascade = min(cascade, count - 1);

    const vec4 lightSpace = uShadowMatrices[cascade] *
                            vec4(worldPosition + normal * uShadowParams.y, 1.0);
    const vec3 coordinate = lightSpace.xyz / lightSpace.w * 0.5 + 0.5;
    if (coordinate.z > 1.0 || coordinate.z < 0.0 ||
        coordinate.x < 0.0 || coordinate.x > 1.0 ||
        coordinate.y < 0.0 || coordinate.y > 1.0) {
        return 1.0;
    }

    const float depth = coordinate.z - ShadowDepthBias(cascade);
    const vec3 sampleCoordinate = vec3(coordinate.xy, depth);

    if (cascade == 0) return Pcf(uShadowMap0, sampleCoordinate, 1.0 / vec2(textureSize(uShadowMap0, 0)));
    if (cascade == 1) return Pcf(uShadowMap1, sampleCoordinate, 1.0 / vec2(textureSize(uShadowMap1, 0)));
    if (cascade == 2) return Pcf(uShadowMap2, sampleCoordinate, 1.0 / vec2(textureSize(uShadowMap2, 0)));
    return Pcf(uShadowMap3, sampleCoordinate, 1.0 / vec2(textureSize(uShadowMap3, 0)));
}

layout(binding = 14) uniform samplerCubeShadow uPointShadow0;
layout(binding = 15) uniform samplerCubeShadow uPointShadow1;
layout(binding = 16) uniform samplerCubeShadow uPointShadow2;
layout(binding = 17) uniform samplerCubeShadow uPointShadow3;
layout(binding = 18) uniform samplerCubeShadow uPointShadow4;
layout(binding = 19) uniform samplerCubeShadow uPointShadow5;
layout(binding = 20) uniform samplerCubeShadow uPointShadow6;
layout(binding = 21) uniform samplerCubeShadow uPointShadow7;
uniform vec4 uPointShadowParams;  // x = Depth-Bias, y = Normal-Bias, z = Winkel-Offset
uniform float uPointShadowStrength;

float PointShadowTap(const int slot, const vec3 direction, const float reference) {
    if (slot == 0) return texture(uPointShadow0, vec4(direction, reference));
    if (slot == 1) return texture(uPointShadow1, vec4(direction, reference));
    if (slot == 2) return texture(uPointShadow2, vec4(direction, reference));
    if (slot == 3) return texture(uPointShadow3, vec4(direction, reference));
    if (slot == 4) return texture(uPointShadow4, vec4(direction, reference));
    if (slot == 5) return texture(uPointShadow5, vec4(direction, reference));
    if (slot == 6) return texture(uPointShadow6, vec4(direction, reference));
    if (slot == 7) return texture(uPointShadow7, vec4(direction, reference));
    return 1.0;
}

float PointShadowFactor(const int lightIndex, const vec3 worldPosition, const vec3 normal) {
    const int slot = int(uLights.uLightSpot[lightIndex].z);
    if (slot < 0) return 1.0;

    const vec3 lightPosition = uLights.uLightPositionType[lightIndex].xyz;
    const float range = max(uLights.uLightDirectionRange[lightIndex].w, 1e-4);
    const vec3 offset = worldPosition + normal * uPointShadowParams.y - lightPosition;
    const float distance = length(offset);
    const float reference = distance / range - uPointShadowParams.x;
    if (reference <= 0.0) return 1.0;

    const vec3 direction = offset / max(distance, 1e-5);
    const float radius = uPointShadowParams.z;
    if (radius <= 0.0) return PointShadowTap(slot, direction, reference);

    const vec3 tangent = normalize(cross(
        abs(direction.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), direction));
    const vec3 bitangent = cross(direction, tangent);

    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            const vec3 sampleDirection =
                normalize(direction + (tangent * float(x) + bitangent * float(y)) * radius);
            sum += PointShadowTap(slot, sampleDirection, reference);
        }
    }
    return sum / 9.0;
}
)";

// Robuster TBN-Aufbau. Der Standard-Tangent eines MeshVertex ist (1,0,0);
// bei Flaechen mit Normalen entlang +/-X wird die projizierte Tangente dann
// null. normalize(0) = NaN wuerde den gesamten Normalenvektor zerstoeren.
const char* const kSurfaceNormal = R"(
vec3 SafeSurfaceNormal(const vec3 sourceNormal, const vec3 sourceTangent,
                       const float handedness, const vec4 normalSample,
                       const float normalScale) {
    const vec3 n = normalize(sourceNormal);

    vec3 t = sourceTangent - n * dot(n, sourceTangent);
    float lengthSquared = dot(t, t);
    if (lengthSquared < 1e-8) {
        const vec3 helper = abs(n.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0);
        t = cross(helper, n);
        lengthSquared = dot(t, t);
    }
    if (lengthSquared < 1e-8) {
        t = vec3(1.0, 0.0, 0.0);
    }

    const vec3 T = normalize(t);
    const float h = handedness < 0.0 ? -1.0 : 1.0;
    const vec3 B = cross(n, T) * h;

    const vec3 sampledNormal = normalSample.rgb * 2.0 - 1.0;
    return normalize(mat3(T, B, n) *
                     vec3(sampledNormal.xy * normalScale, sampledNormal.z));
}
)";

const char* const kBindlessMaterial = R"(
#extension GL_ARB_bindless_texture : require

struct GpuMaterial {
    uvec2 albedoHandle;
    uvec2 metallicHandle;
    uvec2 roughnessHandle;
    uvec2 aoHandle;
    uvec2 normalHandle;
    uvec2 emissiveHandle;
    vec4 albedoFactor;
    vec4 emissiveFactor;
    vec4 params0;
    vec4 params1;
    vec4 params2;
};

layout(std430, binding = 9) readonly buffer MaterialBuffer { GpuMaterial uMaterials[]; };
layout(std430, binding = 8) readonly buffer CommandInfo { uvec4 uCommandInfo[]; };

#define MATERIAL_DATA uMaterials[vMaterialIndex]
#define MATERIAL_ALBEDO texture(sampler2D(MATERIAL_DATA.albedoHandle), vUv)
#define MATERIAL_METALLIC texture(sampler2D(MATERIAL_DATA.metallicHandle), vUv).r
#define MATERIAL_ROUGHNESS texture(sampler2D(MATERIAL_DATA.roughnessHandle), vUv).r
#define MATERIAL_AO texture(sampler2D(MATERIAL_DATA.aoHandle), vUv).r
#define MATERIAL_NORMAL texture(sampler2D(MATERIAL_DATA.normalHandle), vUv)
#define MATERIAL_EMISSIVE texture(sampler2D(MATERIAL_DATA.emissiveHandle), vUv)
#define MATERIAL_ALBEDO_FACTOR MATERIAL_DATA.albedoFactor
#define MATERIAL_EMISSIVE_FACTOR MATERIAL_DATA.emissiveFactor
#define MATERIAL_PARAMS0 MATERIAL_DATA.params0
#define MATERIAL_PARAMS1 MATERIAL_DATA.params1
#define MATERIAL_PARAMS2 MATERIAL_DATA.params2
)";

const char* const kClassicMaterial = R"(
uniform sampler2D uAlbedo;
uniform sampler2D uMetallic;
uniform sampler2D uRoughness;
uniform sampler2D uAo;
uniform sampler2D uNormal;
uniform sampler2D uEmissive;

uniform vec4 uAlbedoFactor;
uniform vec4 uEmissiveFactor;
uniform vec4 uParams0;
uniform vec4 uParams1;
uniform vec4 uParams2;

#define MATERIAL_ALBEDO texture(uAlbedo, vUv)
#define MATERIAL_METALLIC texture(uMetallic, vUv).r
#define MATERIAL_ROUGHNESS texture(uRoughness, vUv).r
#define MATERIAL_AO texture(uAo, vUv).r
#define MATERIAL_NORMAL texture(uNormal, vUv)
#define MATERIAL_EMISSIVE texture(uEmissive, vUv)
#define MATERIAL_ALBEDO_FACTOR uAlbedoFactor
#define MATERIAL_EMISSIVE_FACTOR uEmissiveFactor
#define MATERIAL_PARAMS0 uParams0
#define MATERIAL_PARAMS1 uParams1
#define MATERIAL_PARAMS2 uParams2
)";

const char* const kForwardBody = R"(
in vec3  vWorldPos;
in vec3  vNormal;
in vec2  vUv;
in vec3  vTangent;
in float vHandedness;
flat in uint vMaterialIndex;
in vec4  vColor;

out vec4 fragColor;

void main() {
    vec4 albedoSample = MATERIAL_ALBEDO * MATERIAL_ALBEDO_FACTOR * vColor;
    const int alphaMode = int(MATERIAL_PARAMS1.w + 0.5);
    if (alphaMode == 1 && albedoSample.a < MATERIAL_PARAMS1.z) discard;
    if (albedoSample.a <= 0.0) discard;

    const float metallic = clamp(MATERIAL_METALLIC * MATERIAL_PARAMS0.x, 0.0, 1.0);
    const float roughness = clamp(MATERIAL_ROUGHNESS * MATERIAL_PARAMS0.y, 0.04, 1.0);
    const float ao = clamp(MATERIAL_AO * MATERIAL_PARAMS0.z, 0.0, 1.0);
    const vec3 emissive = MATERIAL_EMISSIVE.rgb * MATERIAL_EMISSIVE_FACTOR.rgb *
                          MATERIAL_PARAMS1.y;

    vec3 N = normalize(vNormal);
    if (MATERIAL_PARAMS2.x > 0.5) {
        N = SafeSurfaceNormal(vNormal, vTangent, vHandedness, MATERIAL_NORMAL,
                              MATERIAL_PARAMS0.w);
    }

    const vec3 V = normalize(uCameraPosition - vWorldPos);

    if (uShading == 0) {
        N = normalize(cross(dFdx(vWorldPos), dFdy(vWorldPos)));
        if (dot(N, V) < 0.0) N = -N;
    }

    vec3 color = albedoSample.rgb * 0.04 * mix(1.0, ao, MATERIAL_PARAMS1.x);

    for (int i = 0; i < uLights.uLightCount; ++i) {
        vec3 radiance;
        const vec3 L = LightVector(i, vWorldPos, radiance);
        if (radiance.x <= 0.0 && radiance.y <= 0.0 && radiance.z <= 0.0) continue;

        if (i == uLights.uShadowLightIndex) {
            radiance *= mix(1.0, ShadowFactor(vWorldPos, N), uShadowStrength);
        } else {
            radiance *= mix(1.0, PointShadowFactor(i, vWorldPos, N), uPointShadowStrength);
        }

        if (uShading == 0) color += ShadeFlat(N, L, radiance, albedoSample.rgb);
        else if (uShading == 1) color += ShadePhong(N, V, L, radiance, albedoSample.rgb);
        else color += ShadePbr(N, V, L, radiance, albedoSample.rgb, metallic, roughness);
    }

    color += emissive;
    fragColor = vec4(color, albedoSample.a);
}
)";

const char* const kGBufferBody = R"(
in vec3  vWorldPos;
in vec3  vNormal;
in vec2  vUv;
in vec3  vTangent;
in float vHandedness;
flat in uint vMaterialIndex;
in vec4  vColor;

layout(location = 0) out vec4 gAlbedo;
layout(location = 1) out vec4 gNormal;
layout(location = 2) out vec4 gEmissive;

void main() {
    vec4 albedoSample = MATERIAL_ALBEDO * MATERIAL_ALBEDO_FACTOR * vColor;
    const int alphaMode = int(MATERIAL_PARAMS1.w + 0.5);
    if (alphaMode == 1 && albedoSample.a < MATERIAL_PARAMS1.z) discard;

    const float metallic = clamp(MATERIAL_METALLIC * MATERIAL_PARAMS0.x, 0.0, 1.0);
    const float roughness = clamp(MATERIAL_ROUGHNESS * MATERIAL_PARAMS0.y, 0.04, 1.0);
    const vec3 emissive = MATERIAL_EMISSIVE.rgb * MATERIAL_EMISSIVE_FACTOR.rgb *
                          MATERIAL_PARAMS1.y;

    vec3 N = normalize(vNormal);
    if (MATERIAL_PARAMS2.x > 0.5) {
        N = SafeSurfaceNormal(vNormal, vTangent, vHandedness, MATERIAL_NORMAL,
                              MATERIAL_PARAMS0.w);
    }

    gAlbedo = vec4(albedoSample.rgb, metallic);
    gNormal = vec4(N, roughness);
    gEmissive = vec4(emissive, 1.0);
}
)";

const char* const kLightingVertex = R"(
out vec2 vUv;

void main() {
    const vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

const char* const kLightingFragment = R"(
in vec2 vUv;
out vec4 fragColor;

#ifdef MSAA
uniform sampler2DMS uGAlbedo;
uniform sampler2DMS uGNormal;
uniform sampler2DMS uGEmissive;
uniform sampler2DMS uDepth;
#define SAMPLE_GBUFFER(tex) texelFetch(tex, ivec2(gl_FragCoord.xy), gl_SampleID)
#else
uniform sampler2D uGAlbedo;
uniform sampler2D uGNormal;
uniform sampler2D uGEmissive;
uniform sampler2D uDepth;
#define SAMPLE_GBUFFER(tex) texture(tex, vUv)
#endif

uniform mat4 uInverseViewProjection;
uniform vec2 uNearFar;
uniform vec4 uClearColor;
uniform int  uSkyActive;

void main() {
    const float depth = SAMPLE_GBUFFER(uDepth).r;
    if (depth >= 1.0) {
        // Mit Himmel bleibt der bereits gezeichnete Himmel stehen.
        if (uSkyActive != 0) discard;
        // Ohne Himmel bekommt der Hintergrund dieselbe Farbe wie im Forward-Pfad.
        fragColor = uClearColor;
        return;
    }

    const vec4 ndc = vec4(vUv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 world = uInverseViewProjection * ndc;
    world /= world.w;

    const vec4 albedoMetallic = SAMPLE_GBUFFER(uGAlbedo);
    const vec4 normalRoughness = SAMPLE_GBUFFER(uGNormal);
    const vec3 emissive = SAMPLE_GBUFFER(uGEmissive).rgb;

    vec3 N = normalize(normalRoughness.xyz);
    const vec3 V = normalize(uCameraPosition - world.xyz);

    if (uShading == 0) {
        N = normalize(cross(dFdx(world.xyz), dFdy(world.xyz)));
        if (dot(N, V) < 0.0) N = -N;
    }

    vec3 color = albedoMetallic.rgb * 0.04;

    for (int i = 0; i < uLights.uLightCount; ++i) {
        vec3 radiance;
        const vec3 L = LightVector(i, world.xyz, radiance);
        if (radiance.x <= 0.0 && radiance.y <= 0.0 && radiance.z <= 0.0) continue;

        if (i == uLights.uShadowLightIndex) {
            radiance *= mix(1.0, ShadowFactor(world.xyz, N), uShadowStrength);
        } else {
            radiance *= mix(1.0, PointShadowFactor(i, world.xyz, N), uPointShadowStrength);
        }

        if (uShading == 0) color += ShadeFlat(N, L, radiance, albedoMetallic.rgb);
        else if (uShading == 1) color += ShadePhong(N, V, L, radiance, albedoMetallic.rgb);
        else color += ShadePbr(N, V, L, radiance, albedoMetallic.rgb,
                               albedoMetallic.a, normalRoughness.a);
    }

    color += emissive;
    fragColor = vec4(color, 1.0);
}
)";

const char* const kTonemapVertex = kLightingVertex;

const char* const kTonemapFragment = R"(
in vec2 vUv;
out vec4 fragColor;

uniform sampler2D uHdr;
uniform float uExposure;

void main() {
    vec3 color = texture(uHdr, vUv).rgb * uExposure;
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0 / 2.2));
    fragColor = vec4(color, 1.0);
}
)";

const char* const kShadowVertex = R"(
layout(location = 0) in vec3 aPosition;

layout(std430, binding = 1) readonly buffer InstanceMatrices { mat4 uInstanceMatrices[]; };
layout(std430, binding = 3) readonly buffer VisibleIndices { uint uVisibleIndices[]; };
layout(std430, binding = 8) readonly buffer CommandInfo { uvec4 uCommandInfo[]; };

uniform mat4 uViewProjection;
uniform uint uCommandIndex;

void main() {
    const uint command = uCommandIndex;
    const uint instanceIndex =
        uVisibleIndices[uCommandInfo[command].z + uint(gl_InstanceID)];
    gl_Position = uViewProjection * uInstanceMatrices[instanceIndex] * vec4(aPosition, 1.0);
}
)";

const char* const kShadowFragment = R"(
void main() {}
)";

const char* const kPointShadowVertex = R"(
layout(location = 0) in vec3 aPosition;

layout(std430, binding = 1) readonly buffer InstanceMatrices { mat4 uInstanceMatrices[]; };
layout(std430, binding = 3) readonly buffer VisibleIndices { uint uVisibleIndices[]; };
layout(std430, binding = 8) readonly buffer CommandInfo { uvec4 uCommandInfo[]; };

uniform mat4 uViewProjection;
uniform uint uCommandIndex;

out vec3 vWorldPosition;

void main() {
    const uint instanceIndex =
        uVisibleIndices[uCommandInfo[uCommandIndex].z + uint(gl_InstanceID)];
    const vec4 world = uInstanceMatrices[instanceIndex] * vec4(aPosition, 1.0);
    vWorldPosition = world.xyz;
    gl_Position = uViewProjection * world;
}
)";

const char* const kPointShadowFragment = R"(
in vec3 vWorldPosition;

uniform vec3  uLightPosition;
uniform float uRange;

void main() {
    // Lineare Tiefe (Distanz / Reichweite): Der Haupt-Shader vergleicht mit
    // demselben Massstab und ist damit unabhaengig von der perspektivischen
    // Tiefenverteilung.
    gl_FragDepth = clamp(length(vWorldPosition - uLightPosition) / max(uRange, 1e-4),
                         0.0, 1.0);
}
)";

const char* const kCullCompute = R"(
layout(local_size_x = 64) in;

layout(std140, binding = 10) uniform FrustumBlock { vec4 uPlanes[6]; };

layout(std430, binding = 1) readonly buffer InstanceMatrices { mat4 uInstanceMatrices[]; };
layout(std430, binding = 2) readonly buffer InstanceCommands { uint uInstanceCommands[]; };
layout(std430, binding = 6) readonly buffer BoundsMin { vec4 uBoundsMin[]; };
layout(std430, binding = 7) readonly buffer BoundsMax { vec4 uBoundsMax[]; };
layout(std430, binding = 8) readonly buffer CommandInfo { uvec4 uCommandInfo[]; };
layout(std430, binding = 3) buffer VisibleIndices { uint uVisibleIndices[]; };
layout(std430, binding = 4) buffer Counters { uint uCounters[]; };

uniform uint uInstanceCount;

void main() {
    const uint instance = gl_GlobalInvocationID.x;
    if (instance >= uInstanceCount) return;

    const uint command = uInstanceCommands[instance];
    const mat4 model = uInstanceMatrices[instance];

    const vec3 localCenter = (uBoundsMin[command].xyz + uBoundsMax[command].xyz) * 0.5;
    const vec3 localExtents = (uBoundsMax[command].xyz - uBoundsMin[command].xyz) * 0.5;
    const vec3 worldCenter = (model * vec4(localCenter, 1.0)).xyz;
    const mat3 rotationScale = mat3(model);
    const vec3 worldExtents = abs(rotationScale[0]) * localExtents.x +
                              abs(rotationScale[1]) * localExtents.y +
                              abs(rotationScale[2]) * localExtents.z;

    for (int i = 0; i < 6; ++i) {
        const vec3 normal = uPlanes[i].xyz;
        const float radius = dot(abs(normal), worldExtents);
        if (dot(normal, worldCenter) + uPlanes[i].w + radius < 0.0) return;
    }

    const uint slot = atomicAdd(uCounters[command], 1u);
    if (slot < uCommandInfo[command].y) {
        uVisibleIndices[uCommandInfo[command].z + slot] = instance;
    }
}
)";

const char* const kFinalizeCompute = R"(
layout(local_size_x = 64) in;

layout(std430, binding = 5) buffer Commands { uint uCommands[]; };
layout(std430, binding = 4) readonly buffer Counters { uint uCounters[]; };

uniform uint uCommandCount;

void main() {
    const uint command = gl_GlobalInvocationID.x;
    if (command >= uCommandCount) return;
    uCommands[command * 5u + 1u] = uCounters[command];
}
)";

// ─── Shader-Zusammenbau ─────────────────────────────────────────────────────

std::string BuildSurfaceShader(const bool bindless, const bool gbuffer) {
    std::string source;
    source += "#pragma stage vertex\n";
    source += kVertexShader;
    source += "\n#pragma stage fragment\n";
    source += bindless ? kBindlessMaterial : kClassicMaterial;
    source += kLightCommon;
    source += kShadowSampling;
    source += kSurfaceNormal;
    source += gbuffer ? kGBufferBody : kForwardBody;
    return source;
}

// ─── Hilfsfunktionen ────────────────────────────────────────────────────────

bool HasExtension(const char* name) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; ++i) {
        const char* extension = reinterpret_cast<const char*>(glGetStringi(GL_EXTENSIONS, i));
        if (extension != nullptr && std::strcmp(extension, name) == 0) return true;
    }
    return false;
}

void LoadBindless(Bindless3d& bindless) {
    if (!HasExtension("GL_ARB_bindless_texture")) return;

    // Software-Rasterizer (llvmpipe/softpipe/swrast) stuerzen in einigen
    // Mesa-Versionen beim Kompilieren der Bindless-Shader ab.
    if (const char* renderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        renderer != nullptr) {
        std::string name(renderer);
        std::ranges::transform(name, name.begin(),
                       [](const unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name.find("llvmpipe") != std::string::npos ||
            name.find("softpipe") != std::string::npos ||
            name.find("swrast") != std::string::npos) {
            return;
        }
    }

    bindless.getTextureHandle =
        reinterpret_cast<Bindless3d::PFN_GetTextureHandle>(GetProcAddress("glGetTextureHandleARB"));
    bindless.makeResident =
        reinterpret_cast<Bindless3d::PFN_MakeResident>(GetProcAddress("glMakeTextureHandleResidentARB"));
    bindless.makeNonResident =
        reinterpret_cast<Bindless3d::PFN_MakeNonResident>(GetProcAddress("glMakeTextureHandleNonResidentARB"));

    bindless.available = bindless.getTextureHandle != nullptr &&
                         bindless.makeResident != nullptr;
}

Texture2d MakeTexture(const Image& image, const bool srgb) {
    TextureOptions options;
    options.mipmaps = MipmapMode::Linear;
    options.minFilter = TextureFilter::Linear;
    options.magFilter = TextureFilter::Linear;
    options.wrapS = TextureWrap::Repeat;
    options.wrapT = TextureWrap::Repeat;
    options.isSrgb = srgb;
    return Texture2d::FromImage(image, options);
}

u64 HandleFor(const Render3dDevice& device, const Texture2d& texture) {
    if (!device.bindless.available || !texture.isValid()) return 0;

    const u64 handle = device.bindless.getTextureHandle(texture.getId());
    if (handle != 0) device.bindless.makeResident(handle);
    return handle;
}

void EnsureSharedTextures(Render3dDevice& device) {
    if (device.white.isValid()) return;

    Image white(1, 1, ImageFormat::Rgba);
    white.fill(std::array<u8, 4>{255, 255, 255, 255});
    device.white = MakeTexture(white, false);

    Image flat(1, 1, ImageFormat::Rgba);
    flat.setChannel(0, 0, 0, 128);
    flat.setChannel(0, 0, 1, 128);
    flat.setChannel(0, 0, 2, 255);
    flat.setChannel(0, 0, 3, 255);
    device.flatNormal = MakeTexture(flat, false);
}

// GpuMaterial3d ist ein Aggregate: erst leer anlegen, dann verschieben.
std::unique_ptr<GpuMaterial3d> MakeGpuMaterial(GpuMaterial3d gpu) {
    auto pointer = std::make_unique<GpuMaterial3d>();
    *pointer = std::move(gpu);
    return pointer;
}

GpuMaterial3d& EnsureMaterial(Render3dDevice& device, const Material& material,
                              const AssetId materialId = {}) {
    auto found = device.materials.find(&material);

    // Der Zeiger ist neu, die AssetId aber bekannt: das Material-Objekt ist
    // umgezogen. Der GPU-Eintrag wird uebernommen, statt Texturen neu zu erzeugen.
    if (found == device.materials.end() && materialId.isValid()) {
        const auto byAsset = device.materialAssets.find(materialId);
        if (byAsset != device.materialAssets.end() && byAsset->second != &material) {
            auto node = device.materials.extract(byAsset->second);
            if (!node.empty()) {
                // Das Heap-Objekt wandert unveraendert auf den neuen Zeiger: alle
                // Caches, die auf seine GPU-Daten zeigen, bleiben gueltig.
                std::unique_ptr<GpuMaterial3d> pointer = std::move(node.mapped());
                found = device.materials.insert_or_assign(&material, std::move(pointer)).first;
                ++device.materialRebinds;
            }
        }
    }

    // Dasselbe Material (gleiche AssetId, gleiche Revision) ist bereits auf der GPU.
    const bool sameAsset = found != device.materials.end() &&
                           (!materialId.isValid() || found->second->assetId == materialId);
    if (sameAsset && found->second->id == material.getId()) {
        if (materialId.isValid()) device.materialAssets.insert_or_assign(materialId, &material);
        return *found->second;
    }

    const AssetId storedId = materialId.isValid() ? materialId
                               : (found != device.materials.end() ? found->second->assetId
                                                                  : AssetId{});

    GpuMaterial3d gpu;
    gpu.id = material.getId();
    gpu.assetId = storedId;
    try {
        gpu.albedo = MakeTexture(material.getAlbedoMap(), true);
        gpu.metallic = MakeTexture(material.getMetallicMap(), false);
        gpu.roughness = MakeTexture(material.getRoughnessMap(), false);
        gpu.ao = MakeTexture(material.getAmbientOcclusionMap(), false);
        gpu.normal = MakeTexture(material.getNormalMap(), false);
        gpu.emissive = MakeTexture(material.getEmissiveMap(), true);
    } catch (const std::exception& error) {
        SLOGW << "Render3d: Materialtextur konnte nicht erzeugt werden: " << error.what();
    }

    gpu.albedoFactor = vec4(1.0f);
    gpu.emissiveFactor = vec4(1.0f);
    gpu.metallicFactor = 1.0f;
    gpu.roughnessFactor = 1.0f;
    gpu.aoFactor = 1.0f;
    gpu.normalScale = material.getNormalScale();
    gpu.occlusionStrength = material.getOcclusionStrength();
    gpu.emissiveStrength = material.getEmissiveStrength();
    gpu.alphaCutoff = material.getAlphaCutoff();
    gpu.alphaMode = static_cast<u32>(material.getAlphaMode());

    if (device.bindless.available) {
        gpu.albedoHandle = HandleFor(device, gpu.albedo);
        gpu.metallicHandle = HandleFor(device, gpu.metallic);
        gpu.roughnessHandle = HandleFor(device, gpu.roughness);
        gpu.aoHandle = HandleFor(device, gpu.ao);
        gpu.normalHandle = HandleFor(device, gpu.normal);
        gpu.emissiveHandle = HandleFor(device, gpu.emissive);
    }

    ++device.materialUploads;

    if (found != device.materials.end()) {
        // Gleicher Zeiger, neue Revision: das Heap-Objekt bleibt erhalten, damit
        // Caches, die auf es zeigen, gueltig bleiben.
        *found->second = std::move(gpu);
        if (storedId.isValid()) device.materialAssets.insert_or_assign(storedId, &material);
        return *found->second;
    }

    auto [entry, inserted] =
        device.materials.insert_or_assign(&material, MakeGpuMaterial(std::move(gpu)));
    if (storedId.isValid()) device.materialAssets.insert_or_assign(storedId, &material);
    return *entry->second;
}

Aabb MeshBounds(const Mesh& mesh) {
    if (mesh.getVertices().empty()) return Aabb{vec3(0.0f), vec3(0.0f)};

    std::vector<vec3> positions;
    positions.reserve(mesh.getVertices().size());
    for (const MeshVertex& vertex : mesh.getVertices()) positions.push_back(vertex.getPosition());
    return Aabb::FromPoints(positions);
}

void CreatePoolObjects(GeometryPool3d& pool) {
    if (pool.vao != 0) return;

    glCreateVertexArrays(1, &pool.vao);
    glCreateBuffers(1, &pool.vbo);
    glCreateBuffers(1, &pool.ebo);

    constexpr auto stride = static_cast<GLsizei>(sizeof(MeshVertex));

    glVertexArrayVertexBuffer(pool.vao, 0, pool.vbo, 0, stride);
    glVertexArrayElementBuffer(pool.vao, pool.ebo);

    const auto attribute = [&pool](const GLuint index, const GLint components,
                                   const GLenum type, const std::size_t offset,
                                   const bool integer) {
        if (integer) {
            glVertexArrayAttribIFormat(pool.vao, index, components, type,
                                       static_cast<GLuint>(offset));
        } else {
            glVertexArrayAttribFormat(pool.vao, index, components, type, GL_FALSE,
                                      static_cast<GLuint>(offset));
        }
        glVertexArrayAttribBinding(pool.vao, index, 0);
        glEnableVertexArrayAttrib(pool.vao, index);
    };

    attribute(0, 3, GL_FLOAT, MeshVertex::PositionOffset(), false);
    attribute(1, 3, GL_FLOAT, MeshVertex::NormalOffset(), false);
    attribute(2, 2, GL_FLOAT, MeshVertex::UvOffset(), false);
    attribute(3, 4, GL_FLOAT, MeshVertex::TangentOffset(), false);
    attribute(4, 4, GL_UNSIGNED_INT, MeshVertex::BoneIdsOffset(), true);
    attribute(5, 4, GL_FLOAT, MeshVertex::BoneWeightsOffset(), false);
    attribute(6, 4, GL_FLOAT, MeshVertex::ColorOffset(), false);
}

void UploadPoolBuffers(GeometryPool3d& pool) {
    glNamedBufferData(pool.vbo, static_cast<GLsizeiptr>(pool.vertexCapacity * sizeof(MeshVertex)),
                      nullptr, GL_DYNAMIC_DRAW);
    if (!pool.vertices.empty()) {
        glNamedBufferSubData(pool.vbo, 0,
                             static_cast<GLsizeiptr>(pool.vertices.size() * sizeof(MeshVertex)),
                             pool.vertices.data());
    }

    glNamedBufferData(pool.ebo, static_cast<GLsizeiptr>(pool.indexCapacity * sizeof(u32)),
                      nullptr, GL_DYNAMIC_DRAW);
    if (!pool.indices.empty()) {
        glNamedBufferSubData(pool.ebo, 0,
                             static_cast<GLsizeiptr>(pool.indices.size() * sizeof(u32)),
                             pool.indices.data());
    }
}

// Zielkapazitaet eines Puffers, begrenzt durch pool.maxBytes. `otherBytes` ist der
// Raum, den der andere Puffer schon belegt. Die Kapazitaet darf nie unter die
// tatsaechlich bentigte Groesse fallen: braucht der Frame mehr als die Grenze,
// ueberschreitet der Pool sie voruebergehend.
std::size_t ClampPoolGrowth(const GeometryPool3d& pool, const std::size_t targetItems,
                            const std::size_t neededItems, const std::size_t itemSize,
                            const std::size_t otherBytes) {
    if (pool.maxBytes == 0u) return targetItems;
    if (otherBytes >= pool.maxBytes) return neededItems;

    const std::size_t roomItems = (pool.maxBytes - otherBytes) / itemSize;
    return std::max(neededItems, std::min(targetItems, roomItems));
}

// Sorgt fuer genug GPU-Raum. Waechst die Kapazitaet, muessen die Spiegel komplett
// hochgeladen werden; sonst reicht spaeter ein Bereich fuer das neue Mesh.
bool GrowPoolCapacity(GeometryPool3d& pool, const std::size_t vertexCount,
                      const std::size_t indexCount) {
    bool grew = false;

    if (vertexCount > pool.vertexCapacity) {
        const std::size_t target =
            std::max(vertexCount, std::max<std::size_t>(pool.vertexCapacity * 2u, 4096u));
        pool.vertexCapacity = ClampPoolGrowth(pool, target, vertexCount, sizeof(MeshVertex),
                                             pool.indexCapacity * sizeof(u32));
        grew = true;
    }
    if (indexCount > pool.indexCapacity) {
        const std::size_t target =
            std::max(indexCount, std::max<std::size_t>(pool.indexCapacity * 2u, 4096u));
        pool.indexCapacity = ClampPoolGrowth(pool, target, indexCount, sizeof(u32),
                                            pool.vertexCapacity * sizeof(MeshVertex));
        grew = true;
    }

    if (grew) UploadPoolBuffers(pool);
    return grew;
}

void RegisterPoolAsset(GeometryPool3d& pool, const Mesh* mesh, const AssetId assetId) {
    if (!assetId.isValid()) return;
    pool.byAsset.insert_or_assign(assetId, mesh);
}

void UnregisterPoolAsset(GeometryPool3d& pool, const Mesh* mesh, const AssetId assetId) {
    if (!assetId.isValid()) return;
    const auto found = pool.byAsset.find(assetId);
    if (found != pool.byAsset.end() && found->second == mesh) pool.byAsset.erase(found);
}

void RebuildPool(GeometryPool3d& pool, const std::vector<const Mesh*>& meshes,
                 const std::vector<AssetId>& meshIds) {
    CreatePoolObjects(pool);
    ++pool.revision;

    pool.vertices.clear();
    pool.indices.clear();
    pool.meshes.clear();
    pool.byAsset.clear();

    for (std::size_t index = 0; index < meshes.size(); ++index) {
        const Mesh* mesh = meshes[index];
        if (mesh == nullptr || mesh->getVertices().empty() || mesh->getIndices().empty()) continue;

        const std::size_t vertexOffset = pool.vertices.size();
        const std::size_t indexOffset = pool.indices.size();

        pool.vertices.insert(pool.vertices.end(), mesh->getVertices().begin(),
                             mesh->getVertices().end());
        pool.indices.insert(pool.indices.end(), mesh->getIndices().begin(), mesh->getIndices().end());

        GpuMesh3d entry;
        entry.firstIndex = static_cast<u32>(indexOffset);
        entry.indexCount = static_cast<u32>(mesh->getIndices().size());
        entry.baseVertex = static_cast<i32>(vertexOffset);
        entry.bounds = MeshBounds(*mesh);
        entry.vertexData = mesh->getVertices().data();
        entry.vertexCount = mesh->getVertices().size();
        entry.indexData = mesh->getIndices().data();
        entry.indexCountCpu = mesh->getIndices().size();
        entry.revision = pool.revision;
        entry.assetId = index < meshIds.size() ? meshIds[index] : AssetId{};
        entry.lastUse = pool.frame;

        pool.meshes.emplace(mesh, entry);
        RegisterPoolAsset(pool, mesh, entry.assetId);
    }

    // Die Kapazitaet bleibt erhalten, damit kompakter Raum nicht sofort wieder
    // eine Neuallokierung ausloest. Ist sie aber deutlich groesser als der
    // kompakte Inhalt, gibt sie den GPU-Raum zurueck - sonst blieb die Kapazitaet
    // auf dem bisherigen Hochstand stehen. Eine gesetzte Obergrenze fuehrt sie
    // zusätzlich auf die Grenze zurueck, soweit die Daten es erlauben.
    pool.vertexCapacity = std::max(pool.vertices.size(), pool.vertexCapacity);
    pool.indexCapacity = std::max(pool.indices.size(), pool.indexCapacity);

    constexpr std::size_t kCompactionHeadroom = 1024u;
    if (pool.vertexCapacity > (pool.vertices.size() + kCompactionHeadroom) * 2u)
        pool.vertexCapacity = pool.vertices.size() + kCompactionHeadroom;
    if (pool.indexCapacity > (pool.indices.size() + kCompactionHeadroom) * 2u)
        pool.indexCapacity = pool.indices.size() + kCompactionHeadroom;

    if (pool.maxBytes != 0u) {
        const std::size_t indexBytes = pool.indexCapacity * sizeof(u32);
        if (pool.maxBytes > indexBytes) {
            pool.vertexCapacity =
                std::max(pool.vertices.size(),
                         std::min(pool.vertexCapacity, (pool.maxBytes - indexBytes) / sizeof(MeshVertex)));
        }

        const std::size_t vertexBytes = pool.vertexCapacity * sizeof(MeshVertex);
        if (pool.maxBytes > vertexBytes) {
            pool.indexCapacity = std::max(pool.indices.size(),
                                          std::min(pool.indexCapacity,
                                                   (pool.maxBytes - vertexBytes) / sizeof(u32)));
        }
    }

    UploadPoolBuffers(pool);
}

void AppendPoolMesh(GeometryPool3d& pool, const Mesh& mesh, const AssetId assetId) {
    const std::size_t vertexOffset = pool.vertices.size();
    const std::size_t indexOffset = pool.indices.size();

    pool.vertices.insert(pool.vertices.end(), mesh.getVertices().begin(), mesh.getVertices().end());
    pool.indices.insert(pool.indices.end(), mesh.getIndices().begin(), mesh.getIndices().end());

    const bool grew = GrowPoolCapacity(pool, pool.vertices.size(), pool.indices.size());
    if (!grew) {
        if (!mesh.getVertices().empty()) {
            glNamedBufferSubData(pool.vbo, static_cast<GLintptr>(vertexOffset * sizeof(MeshVertex)),
                                 static_cast<GLsizeiptr>(mesh.getVertices().size() * sizeof(MeshVertex)),
                                 mesh.getVertices().data());
        }
        if (!mesh.getIndices().empty()) {
            glNamedBufferSubData(pool.ebo, static_cast<GLintptr>(indexOffset * sizeof(u32)),
                                 static_cast<GLsizeiptr>(mesh.getIndices().size() * sizeof(u32)),
                                 mesh.getIndices().data());
        }
    }

    GpuMesh3d entry;
    entry.firstIndex = static_cast<u32>(indexOffset);
    entry.indexCount = static_cast<u32>(mesh.getIndices().size());
    entry.baseVertex = static_cast<i32>(vertexOffset);
    entry.bounds = MeshBounds(mesh);
    entry.vertexData = mesh.getVertices().data();
    entry.vertexCount = mesh.getVertices().size();
    entry.indexData = mesh.getIndices().data();
    entry.indexCountCpu = mesh.getIndices().size();
    entry.revision = pool.revision;
    entry.assetId = assetId;
    entry.lastUse = pool.frame;

    pool.meshes.insert_or_assign(&mesh, entry);
    RegisterPoolAsset(pool, &mesh, assetId);
    ++pool.appends;
}

// Gleiche Groesse, neue Daten: nur die Range des Meshes wird neu geladen.
void UpdatePoolMesh(GeometryPool3d& pool, const Mesh& mesh, GpuMesh3d& entry) {
    if (entry.vertexCount != 0u) {
        glNamedBufferSubData(pool.vbo,
                             static_cast<GLintptr>(static_cast<std::size_t>(entry.baseVertex) *
                                                   sizeof(MeshVertex)),
                             static_cast<GLsizeiptr>(entry.vertexCount * sizeof(MeshVertex)),
                             mesh.getVertices().data());
    }
    if (entry.indexCountCpu != 0u) {
        glNamedBufferSubData(pool.ebo, static_cast<GLintptr>(entry.firstIndex * sizeof(u32)),
                             static_cast<GLsizeiptr>(entry.indexCountCpu * sizeof(u32)),
                             mesh.getIndices().data());
    }

    entry.vertexData = mesh.getVertices().data();
    entry.indexData = mesh.getIndices().data();
    entry.bounds = MeshBounds(mesh);
    entry.revision = pool.revision;
    entry.lastUse = pool.frame;
    ++pool.updates;
}

// Ein Frame ohne das Mesh: der Eintrag ueberlebt die Karenzzeit, danach wird
// seine Range freigegeben. Der Meshzeiger wird dabei nie dereferenziert.
std::size_t PrunePool(Render3dDevice& device, const std::vector<const Mesh*>& meshes,
                      const std::vector<AssetId>& meshIds) {
    GeometryPool3d& pool = device.pool;
    ++pool.frame;

    const std::unordered_set<const Mesh*> live(meshes.begin(), meshes.end());

    // AssetIds dieses Frames. Ein Pool-Eintrag mit einer dieser IDs bleibt erhalten,
    // auch wenn sein Meshzeiger nicht mehr lebt: er wird auf den neuen Zeiger
    // umgehaengt, statt die Geometrie neu hochzuladen.
    std::unordered_map<AssetId, const Mesh*, AssetIdHash> liveAssets;
    for (std::size_t index = 0; index < meshes.size(); ++index) {
        const AssetId assetId = index < meshIds.size() ? meshIds[index] : AssetId{};
        if (assetId.isValid() && meshes[index] != nullptr)
            liveAssets.try_emplace(assetId, meshes[index]);
    }

    std::size_t evicted = 0;
    for (auto entry = pool.meshes.begin(); entry != pool.meshes.end();) {
        const bool keepPointer = live.contains(entry->first);
        const bool keepAsset =
            entry->second.assetId.isValid() && liveAssets.contains(entry->second.assetId);

        if (keepPointer || keepAsset) {
            entry->second.lastUse = pool.frame;
            ++entry;
            continue;
        }

        if (pool.frame - entry->second.lastUse <= device.meshGraceFrames) {
            ++entry;
            continue;
        }

        UnregisterPoolAsset(pool, entry->first, entry->second.assetId);
        entry = pool.meshes.erase(entry);
        ++pool.evictions;
        ++evicted;
    }

    // Harte Grenzen: der Pool darf nicht unbegrenzt wachsen. Ueberzaehlige Eintraege
    // und Byte-Druck werden nach Alter aufgeloeset, zunaechst die am laengsten
    // ungenutzten Eintraege. Eintraege, die dieser Frame braucht, bleiben immer
    // erhalten - braucht der Frame mehr, als die Grenzen erlauben, ueberschreiten
    // sie den Pool voruebergehend.
    const bool bounded = device.maxPoolMeshes != 0u || pool.maxBytes != 0u;
    if (!bounded) return evicted;

    struct Candidate {
        u64         lastUse;
        std::size_t bytes;
        const Mesh* mesh;
    };

    std::vector<Candidate> candidates;
    candidates.reserve(pool.meshes.size());
    for (const auto& entry : pool.meshes) {
        if (live.contains(entry.first)) continue;
        if (entry.second.assetId.isValid() && liveAssets.contains(entry.second.assetId)) continue;

        candidates.push_back({entry.second.lastUse,
                              entry.second.vertexCount * sizeof(MeshVertex) +
                                  entry.second.indexCountCpu * sizeof(u32),
                              entry.first});
    }
    if (candidates.empty()) return evicted;

    std::ranges::sort(candidates, [](const Candidate& a, const Candidate& b) {
        if (a.lastUse != b.lastUse) return a.lastUse < b.lastUse;
        return std::less<const Mesh*>{}(a.mesh, b.mesh);
    });

    std::size_t excessMeshes = 0u;
    if (device.maxPoolMeshes != 0u && pool.meshes.size() > device.maxPoolMeshes)
        excessMeshes = pool.meshes.size() - device.maxPoolMeshes;

    std::size_t liveBytes = PoolLiveBytes(pool);
    auto excessBytes = [&]() -> std::size_t {
        if (pool.maxBytes == 0u || liveBytes <= pool.maxBytes) return 0u;
        return liveBytes - pool.maxBytes;
    };

    for (const Candidate& candidate : candidates) {
        if (excessMeshes == 0u && excessBytes() == 0u) break;

        const auto entry = pool.meshes.find(candidate.mesh);
        if (entry == pool.meshes.end()) continue;

        UnregisterPoolAsset(pool, entry->first, entry->second.assetId);
        pool.meshes.erase(entry);
        ++pool.evictions;
        ++evicted;

        if (excessMeshes != 0u) --excessMeshes;
        liveBytes -= candidate.bytes;
    }

    return evicted;
}

void EnsureMeshes(Render3dDevice& device, const std::vector<const Mesh*>& meshes,
                  const std::vector<AssetId>& meshIds) {
    GeometryPool3d& pool = device.pool;
    CreatePoolObjects(pool);
    PrunePool(device, meshes, meshIds);

    // Erster Frame: der Pool wird einmalig gefuert.
    if (pool.meshes.empty()) {
        if (meshes.empty()) return;
        RebuildPool(pool, meshes, meshIds);
        ++pool.rebuilds;
        return;
    }

    std::vector<std::pair<const Mesh*, AssetId>> appended;
    std::vector<std::pair<const Mesh*, AssetId>> relocated;
    std::vector<const Mesh*> updated;

    for (std::size_t index = 0; index < meshes.size(); ++index) {
        const Mesh* mesh = meshes[index];
        if (mesh == nullptr || mesh->getVertices().empty() || mesh->getIndices().empty()) continue;

        const AssetId assetId = index < meshIds.size() ? meshIds[index] : AssetId{};

        auto found = pool.meshes.find(mesh);
        if (found == pool.meshes.end()) {
            // Der Zeiger ist neu, die AssetId kann aber einen bestehenden Eintrag
            // beschreiben: das Mesh-Objekt ist umgezogen.
            const auto byAsset =
                assetId.isValid() ? pool.byAsset.find(assetId) : pool.byAsset.end();
            if (byAsset != pool.byAsset.end()) {
                const auto old = pool.meshes.find(byAsset->second);
                if (old != pool.meshes.end()) {
                    GpuMesh3d entry = old->second;
                    UnregisterPoolAsset(pool, old->first, entry.assetId);
                    pool.meshes.erase(old);

                    const bool sameData = entry.vertexData == mesh->getVertices().data() &&
                                          entry.indexData == mesh->getIndices().data();
                    const bool sameSize = entry.vertexCount == mesh->getVertices().size() &&
                                          entry.indexCountCpu == mesh->getIndices().size();

                    if (sameSize) {
                        entry.assetId = assetId;
                        pool.meshes.insert_or_assign(mesh, entry);
                        RegisterPoolAsset(pool, mesh, assetId);
                        ++pool.rebinds;

                        if (!sameData) updated.push_back(mesh);
                        continue;
                    }
                }
            }

            appended.emplace_back(mesh, assetId);
            continue;
        }

        if (assetId.isValid()) {
            found->second.assetId = assetId;
            RegisterPoolAsset(pool, mesh, assetId);
        }

        const GpuMesh3d& entry = found->second;
        const bool sameData = entry.vertexData == mesh->getVertices().data() &&
                              entry.indexData == mesh->getIndices().data();
        if (sameData) continue;

        const bool sameSize = entry.vertexCount == mesh->getVertices().size() &&
                              entry.indexCountCpu == mesh->getIndices().size();
        if (sameSize) {
            updated.push_back(mesh);
        } else {
            relocated.emplace_back(mesh, assetId);
        }
    }

    std::size_t liveVertices = 0;
    std::size_t liveIndices = 0;
    for (const auto& [mesh, entry] : pool.meshes) {
        liveVertices += entry.vertexCount;
        liveIndices += entry.indexCountCpu;
    }

    // Liegt deutlich mehr toter als lebender Raum im Pool, wird er kompakt neu
    // aufgebaut. Sonst bleibt die Geometrie der anderen Meshes unangetastet.
    const bool fragmented = pool.vertices.size() > liveVertices * 2u + 4096u ||
                            pool.indices.size() > liveIndices * 2u + 4096u;

    // Byte-Grenze: die Eintraege passen in die Grenze, der genutzte Bereich
    // (inklusive toter Raum) nicht. Compaction holt den toten Raum zurueck.
    const std::size_t liveBytes = liveVertices * sizeof(MeshVertex) + liveIndices * sizeof(u32);
    const bool overCap = pool.maxBytes != 0u && PoolUsedBytes(pool) > pool.maxBytes &&
                         liveBytes <= pool.maxBytes;

    // Gezielter Compaction-Zeitpunkt: unabhaengig von der Fragmentierungsregel wird
    // der Pool verdichtet, wenn toter Raum steht und das Intervall um ist. Der
    // toter Raum bleibt sonst bis zur naechsten Fragmentierung stehen.
    bool scheduled = false;
    if (device.poolCompactionFrames != 0u &&
        pool.frame >= pool.lastCompaction + device.poolCompactionFrames) {
        const std::size_t deadVertices =
            pool.vertices.size() > liveVertices ? pool.vertices.size() - liveVertices : 0u;
        const std::size_t deadIndices =
            pool.indices.size() > liveIndices ? pool.indices.size() - liveIndices : 0u;

        // Bilanz pro Puffer in Bytes: ein Vertex kostet ein Vielfaches eines
        // Index, deshalb wird jeder Puffer nach seinen eigenen Bytes bewertet.
        // Ein dichter Index-Puffer ueberdeckt einen fragmentierten Vertex-Puffer
        // nicht und umgekehrt.
        const std::size_t deadVertexBytes = deadVertices * sizeof(MeshVertex);
        const std::size_t deadIndexBytes = deadIndices * sizeof(u32);
        const std::size_t liveVertexBytes = liveVertices * sizeof(MeshVertex);
        const std::size_t liveIndexBytes = liveIndices * sizeof(u32);

        // Ab einem Viertel toter Bytes lohnt sich der Neuaufbau; unter der
        // Byte-Untergrenze bleibt auch ein deutlicher Anteil toten Raums stehen.
        constexpr std::size_t kCompactionMinDeadBytes = 16u * 1024u;
        const bool vertexWorth = deadVertexBytes >= kCompactionMinDeadBytes &&
                                 deadVertexBytes * 4u >= liveVertexBytes;
        const bool indexWorth = deadIndexBytes >= kCompactionMinDeadBytes &&
                                deadIndexBytes * 4u >= liveIndexBytes;
        scheduled = vertexWorth || indexWorth;
    }

    if (fragmented || overCap || scheduled) {
        RebuildPool(pool, meshes, meshIds);
        ++pool.rebuilds;
        if (scheduled) {
            ++pool.compactions;
            pool.lastCompaction = pool.frame;
        }
        return;
    }

    if (appended.empty() && updated.empty() && relocated.empty()) {
        ++pool.cacheHits;
        return;
    }

    ++pool.revision;

    for (const auto& [mesh, assetId] : relocated) {
        const auto found = pool.meshes.find(mesh);
        if (found != pool.meshes.end()) UnregisterPoolAsset(pool, mesh, found->second.assetId);
        pool.meshes.erase(mesh);
    }
    for (const Mesh* mesh : updated) {
        const auto found = pool.meshes.find(mesh);
        if (found != pool.meshes.end()) UpdatePoolMesh(pool, *mesh, found->second);
    }
    for (const auto& [mesh, assetId] : appended) AppendPoolMesh(pool, *mesh, assetId);
    for (const auto& [mesh, assetId] : relocated) AppendPoolMesh(pool, *mesh, assetId);
}

void EnsureFrameBuffers(Render3dDevice& device) {
    FrameBuffers3d& buffers = device.buffers;
    if (buffers.lightUbo != 0) return;

    glCreateBuffers(1, &buffers.lightUbo);
    glCreateBuffers(1, &buffers.shadowUbo);
    glCreateBuffers(1, &buffers.frustumUbo);
}

i32 ClampTextureSamples(const SampleCount wanted) {
    GLint maxSamples = 1;
    GLint maxColorSamples = 1;
    GLint maxDepthSamples = 1;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    glGetIntegerv(GL_MAX_COLOR_TEXTURE_SAMPLES, &maxColorSamples);
    glGetIntegerv(GL_MAX_DEPTH_TEXTURE_SAMPLES, &maxDepthSamples);

    const i32 limit = std::min({static_cast<i32>(maxSamples),
                                static_cast<i32>(maxColorSamples),
                                static_cast<i32>(maxDepthSamples)});
    const i32 requested = ToSamples(wanted);

    // Abrunden, damit ein vom Treiber gemeldetes Limit nie ueberschritten wird.
    for (const i32 candidate : {8, 4, 2}) {
        if (requested >= candidate && limit >= candidate) return candidate;
    }
    return 1;
}

void CreateColorTexture(u32& texture, const i32 width, const i32 height, const i32 samples,
                        const GLenum internalFormat, const GLenum filter) {
    if (samples > 1) {
        glCreateTextures(GL_TEXTURE_2D_MULTISAMPLE, 1, &texture);
        glTextureStorage2DMultisample(texture, samples, internalFormat, width, height, GL_TRUE);
        return;
    }

    glCreateTextures(GL_TEXTURE_2D, 1, &texture);
    glTextureStorage2D(texture, 1, internalFormat, width, height);
    glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, filter);
    glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, filter);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

bool FramebufferComplete(const u32 fbo) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

void DestroyTarget(RenderTarget3d& target) {
    if (target.color != 0) glDeleteTextures(1, &target.color);
    if (target.resolve != 0) glDeleteTextures(1, &target.resolve);
    if (target.depth != 0) glDeleteTextures(1, &target.depth);
    if (target.fbo != 0) glDeleteFramebuffers(1, &target.fbo);
    if (target.resolveFbo != 0) glDeleteFramebuffers(1, &target.resolveFbo);
    target = {};
}

bool EnsureHdrTarget(Render3dDevice& device, const i32 width, const i32 height,
                     const i32 samples) {
    RenderTarget3d& target = device.hdr;
    if (target.width == width && target.height == height && target.samples == samples &&
        target.fbo != 0) {
        return true;
    }

    DestroyTarget(target);
    target.samples = samples;

    CreateColorTexture(target.color, width, height, samples, GL_RGBA16F, GL_LINEAR);
    CreateColorTexture(target.depth, width, height, samples, GL_DEPTH_COMPONENT24, GL_NEAREST);

    glCreateFramebuffers(1, &target.fbo);
    glNamedFramebufferTexture(target.fbo, GL_COLOR_ATTACHMENT0, target.color, 0);
    glNamedFramebufferTexture(target.fbo, GL_DEPTH_ATTACHMENT, target.depth, 0);

    constexpr GLenum attachment = GL_COLOR_ATTACHMENT0;
    glNamedFramebufferDrawBuffers(target.fbo, 1, &attachment);

    if (samples > 1) {
        CreateColorTexture(target.resolve, width, height, 1, GL_RGBA16F, GL_LINEAR);
        glCreateFramebuffers(1, &target.resolveFbo);
        glNamedFramebufferTexture(target.resolveFbo, GL_COLOR_ATTACHMENT0, target.resolve, 0);
        constexpr GLenum resolveAttachment = GL_COLOR_ATTACHMENT0;
        glNamedFramebufferDrawBuffers(target.resolveFbo, 1, &resolveAttachment);
    }

    target.width = width;
    target.height = height;

    if (!FramebufferComplete(target.fbo)) {
        SLOGW << "Render3d: MSAA-HDR-Ziel unvollstaendig, Fallback auf 1x";
        DestroyTarget(target);
        return samples > 1 && EnsureHdrTarget(device, width, height, 1);
    }
    return true;
}

bool EnsureGBuffer(Render3dDevice& device, const i32 width, const i32 height,
                   const i32 samples) {
    GBuffer3d& target = device.gbuffer;
    if (target.width == width && target.height == height && target.samples == samples &&
        target.fbo != 0) {
        return true;
    }

    if (target.albedo != 0) glDeleteTextures(1, &target.albedo);
    if (target.normal != 0) glDeleteTextures(1, &target.normal);
    if (target.emissive != 0) glDeleteTextures(1, &target.emissive);
    if (target.depth != 0) glDeleteTextures(1, &target.depth);
    if (target.fbo != 0) glDeleteFramebuffers(1, &target.fbo);
    target = {};
    target.samples = samples;

    CreateColorTexture(target.albedo, width, height, samples, GL_RGBA16F, GL_NEAREST);
    CreateColorTexture(target.normal, width, height, samples, GL_RGBA16F, GL_NEAREST);
    CreateColorTexture(target.emissive, width, height, samples, GL_RGBA16F, GL_NEAREST);
    CreateColorTexture(target.depth, width, height, samples, GL_DEPTH_COMPONENT24, GL_NEAREST);

    glCreateFramebuffers(1, &target.fbo);
    glNamedFramebufferTexture(target.fbo, GL_COLOR_ATTACHMENT0, target.albedo, 0);
    glNamedFramebufferTexture(target.fbo, GL_COLOR_ATTACHMENT1, target.normal, 0);
    glNamedFramebufferTexture(target.fbo, GL_COLOR_ATTACHMENT2, target.emissive, 0);
    glNamedFramebufferTexture(target.fbo, GL_DEPTH_ATTACHMENT, target.depth, 0);

    constexpr GLenum attachments[3] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
                                   GL_COLOR_ATTACHMENT2};
    glNamedFramebufferDrawBuffers(target.fbo, 3, attachments);

    target.width = width;
    target.height = height;

    if (!FramebufferComplete(target.fbo)) {
        SLOGW << "Render3d: MSAA-G-Buffer unvollstaendig, Fallback auf 1x";
        if (target.albedo != 0) glDeleteTextures(1, &target.albedo);
        if (target.normal != 0) glDeleteTextures(1, &target.normal);
        if (target.emissive != 0) glDeleteTextures(1, &target.emissive);
        if (target.depth != 0) glDeleteTextures(1, &target.depth);
        if (target.fbo != 0) glDeleteFramebuffers(1, &target.fbo);
        target = {};
        return samples > 1 && EnsureGBuffer(device, width, height, 1);
    }
    return true;
}

void ResolveHdrTarget(Render3dDevice& device) {
    RenderTarget3d& target = device.hdr;
    if (target.samples <= 1 || target.resolveFbo == 0) return;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, target.fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.resolveFbo);
    glBlitFramebuffer(0, 0, target.width, target.height, 0, 0, target.width, target.height,
                      GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

void EnsureShadowTarget(ShadowTarget3d& target, const i32 resolution) {
    if (target.depth != 0 && target.width == resolution && target.height == resolution) return;

    if (target.depth != 0) glDeleteTextures(1, &target.depth);
    if (target.fbo != 0) glDeleteFramebuffers(1, &target.fbo);
    target = {};

    glCreateTextures(GL_TEXTURE_2D, 1, &target.depth);
    glTextureStorage2D(target.depth, 1, GL_DEPTH_COMPONENT24, resolution, resolution);
    glTextureParameteri(target.depth, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(target.depth, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(target.depth, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTextureParameteri(target.depth, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    constexpr f32 border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTextureParameterfv(target.depth, GL_TEXTURE_BORDER_COLOR, border);
    // 0x884E = GL_COMPARE_REF_TO_TEXTURE; der Loader-Header verwendet an
    // dieser Stelle den in dieser Umgebung nicht definierten Alias
    // GL_COMPARE_R_TO_TEXTURE.
    glTextureParameteri(target.depth, GL_TEXTURE_COMPARE_MODE, 0x884Eu);
    glTextureParameteri(target.depth, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glCreateFramebuffers(1, &target.fbo);
    glNamedFramebufferTexture(target.fbo, GL_DEPTH_ATTACHMENT, target.depth, 0);
    glNamedFramebufferDrawBuffer(target.fbo, GL_NONE);
    glNamedFramebufferReadBuffer(target.fbo, GL_NONE);

    target.width = resolution;
    target.height = resolution;
}

void EnsurePointShadowTarget(PointShadowTarget3d& target, const i32 size) {
    if (target.cube != 0 && target.size == size) return;

    if (target.cube != 0) glDeleteTextures(1, &target.cube);
    if (target.fbo != 0) glDeleteFramebuffers(1, &target.fbo);
    target = {};

    glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &target.cube);
    glTextureStorage2D(target.cube, 1, GL_DEPTH_COMPONENT24, size, size);
    glTextureParameteri(target.cube, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTextureParameteri(target.cube, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTextureParameteri(target.cube, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(target.cube, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(target.cube, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(target.cube, GL_TEXTURE_COMPARE_MODE, 0x884Eu);
    glTextureParameteri(target.cube, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glCreateFramebuffers(1, &target.fbo);
    glNamedFramebufferTextureLayer(target.fbo, GL_DEPTH_ATTACHMENT, target.cube, 0, 0);
    glNamedFramebufferDrawBuffer(target.fbo, GL_NONE);
    glNamedFramebufferReadBuffer(target.fbo, GL_NONE);

    if (!FramebufferComplete(target.fbo)) {
        SLOGW << "Render3d: Punktlicht-Schattenziel unvollstaendig";
        glDeleteTextures(1, &target.cube);
        glDeleteFramebuffers(1, &target.fbo);
        target = {};
        return;
    }

    target.size = size;
}

void CreateShadowFallback(Render3dDevice& device) {
    // Die Surface-Shader deklarieren immer sampler2DShadow fuer alle
    // Kaskaden. Sind weniger Kaskaden aktiv, muss trotzdem eine Tiefentextur
    // mit aktivem Depth-Compare gebunden sein - sonst warnen Treiber ueber
    // undefiniertes Verhalten, weil sonst die Default-Textur 0 anliegt.
    glCreateTextures(GL_TEXTURE_2D, 1, &device.shadowFallback);
    glTextureStorage2D(device.shadowFallback, 1, GL_DEPTH_COMPONENT24, 1, 1);
    glTextureParameteri(device.shadowFallback, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(device.shadowFallback, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTextureParameteri(device.shadowFallback, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(device.shadowFallback, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(device.shadowFallback, GL_TEXTURE_COMPARE_MODE, 0x884Eu);
    glTextureParameteri(device.shadowFallback, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    constexpr auto one = 1.0f;
    glClearTexImage(device.shadowFallback, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &one);
}

void CreatePointShadowFallback(Render3dDevice& device) {
    glCreateTextures(GL_TEXTURE_CUBE_MAP, 1, &device.pointShadowFallback);
    glTextureStorage2D(device.pointShadowFallback, 1, GL_DEPTH_COMPONENT24, 1, 1);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_COMPARE_MODE, 0x884Eu);
    glTextureParameteri(device.pointShadowFallback, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    constexpr auto one = 1.0f;
    glClearTexImage(device.pointShadowFallback, 0, GL_DEPTH_COMPONENT, GL_FLOAT, &one);
}

Render3dDevice* DeviceForCurrentContext() {
    Window* window = GetCurrentWindow();
    if (window == nullptr || glCreateTextures == nullptr) {
        SLOGE << "Render3d: kein aktiver OpenGL-Kontext (Window noetig)";
        return nullptr;
    }

    static auto* devices = new std::vector<std::unique_ptr<Render3dDevice>>();
    const u64 contextId = window->getWindowId();

    for (const auto& device : *devices) {
        if (device->contextId == contextId) return device.get();
    }

    auto device = std::make_unique<Render3dDevice>();
    device->contextId = contextId;
    LoadBindless(device->bindless);
    device->bindlessActive = device->bindless.available;
    EnsureSharedTextures(*device);
    CreateShadowFallback(*device);
    CreatePointShadowFallback(*device);

    if (device->bindless.available) {
        device->whiteHandle = HandleFor(*device, device->white);
        device->flatNormalHandle = HandleFor(*device, device->flatNormal);
    }

    glCreateVertexArrays(1, &device->emptyVao);

    devices->push_back(std::move(device));
    return devices->back().get();
}

// ─── Command-/Material-Aufbau ───────────────────────────────────────────────

uvec2 SplitHandle(const u64 handle) {
    return uvec2(static_cast<u32>(handle & 0xffffffffull),
                 static_cast<u32>(handle >> 32u));
}

u64 OverrideHash(const Batch3d::MaterialOverride& material) {
    u64 hash = 1469598103934665603ull;
    const auto mix = [&hash](const u64 value) {
        hash ^= value;
        hash *= 1099511628211ull;
    };
    const auto colorHash = [](const Color& color) {
        return (static_cast<u64>(color.r) << 24u) | (static_cast<u64>(color.g) << 16u) |
               (static_cast<u64>(color.b) << 8u) | static_cast<u64>(color.a);
    };
    mix(colorHash(material.albedo));
    mix(colorHash(material.emissive));
    mix(static_cast<u64>(material.metallic * 1000.0f));
    mix(static_cast<u64>(material.roughness * 1000.0f));
    return hash;
}

MaterialBinding MakeBinding(Render3dDevice& device, const Batch3d::Instance& instance) {
    MaterialBinding binding;

    if (instance.material != nullptr) {
        GpuMaterial3d& gpu = EnsureMaterial(device, *instance.material, instance.materialId);
        binding.gpu = &gpu;

        binding.record.albedoHandle = SplitHandle(gpu.albedoHandle);
        binding.record.metallicHandle = SplitHandle(gpu.metallicHandle);
        binding.record.roughnessHandle = SplitHandle(gpu.roughnessHandle);
        binding.record.aoHandle = SplitHandle(gpu.aoHandle);
        binding.record.normalHandle = SplitHandle(gpu.normalHandle);
        binding.record.emissiveHandle = SplitHandle(gpu.emissiveHandle);
        binding.record.albedoFactor = gpu.albedoFactor;
        binding.record.emissiveFactor = gpu.emissiveFactor;
        binding.record.params0 = vec4(gpu.metallicFactor, gpu.roughnessFactor, gpu.aoFactor,
                                      gpu.normalScale);
        binding.record.params1 = vec4(gpu.occlusionStrength, gpu.emissiveStrength,
                                      gpu.alphaCutoff, static_cast<f32>(gpu.alphaMode));
        const bool hasNormalMap = instance.material->hasNormalMap() &&
                                  (instance.material->getNormalScale() != 0.0f);
        binding.record.params2 = vec4(hasNormalMap ? 1.0f : 0.0f, 0.0f, 0.0f, 0.0f);
        return binding;
    }

    const Batch3d::MaterialOverride& overrideMaterial = instance.overrideMaterial;
    const u64 white = device.whiteHandle;
    const u64 flatNormal = device.flatNormalHandle;

    binding.record.albedoHandle = SplitHandle(white);
    binding.record.metallicHandle = SplitHandle(white);
    binding.record.roughnessHandle = SplitHandle(white);
    binding.record.aoHandle = SplitHandle(white);
    binding.record.normalHandle = SplitHandle(flatNormal);
    binding.record.emissiveHandle = SplitHandle(white);

    binding.record.albedoFactor = overrideMaterial.albedo.toVec4();
    binding.record.emissiveFactor = overrideMaterial.emissive.toVec4();
    binding.record.params0 = vec4(overrideMaterial.metallic, overrideMaterial.roughness,
                                  1.0f, 1.0f);
    binding.record.params1 = vec4(1.0f, 1.0f, 0.5f, 0.0f);
    binding.record.params2 = vec4(0.0f);
    return binding;
}

void ClearFrameData(FrameData& frame) {
    frame.contentKey = 0u;
    frame.instanceMatrices.clear();
    frame.instanceCommands.clear();
    frame.boundsMin.clear();
    frame.boundsMax.clear();
    frame.commandInfo.clear();
    frame.commands.clear();
    frame.materials.clear();
    frame.commandMaterial.clear();
    frame.visible.clear();
    frame.groups.clear();
    frame.uniqueMeshes.clear();
    frame.sorted.clear();
    frame.meshSet.clear();
}

u64 MixHash(const u64 hash, const u64 value) {
    return (hash ^ value) * 1099511628211ull;
}

// Schluessel fuer das Frame-Layout: Identitaet und Aenderungsstand jedes
// eingereichten Batches, die Mesh-Daten, die Material-Revisionen und der
// Bindless-Zustand. Bleibt der Schluessel gleich, ist das komplette Frame-Layout
// (Sortierung, Gruppen, indirekte Kommandos, Instanzmatrizen) identisch.
u64 ComputeFrameContentKey(const Render3dDevice& device, std::span<const Batch3d*> batches,
                           const std::vector<const Mesh*>& meshes,
                           const std::vector<AssetId>& meshIds,
                           const std::vector<const Material*>& materials) {
    u64 hash = 1469598103934665603ull;

    hash = MixHash(hash, static_cast<u64>(batches.size()));
    for (const Batch3d* batch : batches) {
        if (batch == nullptr) {
            hash = MixHash(hash, 0u);
            continue;
        }
        hash = MixHash(hash, batch->getId());
        hash = MixHash(hash, batch->getRevision());
        hash = MixHash(hash, static_cast<u64>(batch->getInstanceCount()));

        // Der Inhalt der Instanzen ist Teil des Layouts: die Draw-Bereiche des
        // Frames tragen ihn.
        u64 kinds = 0u;
        for (const Batch3d::Instance& instance : detail::Batch3dAccess::Instances(*batch)) {
            kinds = MixHash(kinds, static_cast<u64>(instance.kind));
        }
        hash = MixHash(hash, kinds);
    }

    hash = MixHash(hash, device.bindlessActive ? 1u : 0u);

    for (std::size_t index = 0; index < meshes.size(); ++index) {
        const Mesh* mesh = meshes[index];
        hash = MixHash(hash, reinterpret_cast<u64>(mesh->getVertices().data()));
        hash = MixHash(hash, static_cast<u64>(mesh->getVertices().size()));
        hash = MixHash(hash, reinterpret_cast<u64>(mesh->getIndices().data()));
        hash = MixHash(hash, static_cast<u64>(mesh->getIndices().size()));

        if (index < meshIds.size() && meshIds[index].isValid()) {
            hash = MixHash(hash, static_cast<u64>(meshIds[index].index));
            hash = MixHash(hash, static_cast<u64>(meshIds[index].generation));
        }
    }

    for (const Material* material : materials) {
        hash = MixHash(hash, reinterpret_cast<u64>(material));
        hash = MixHash(hash, material->getId());
    }

    return hash;
}

// Haelt die Draw-Bereiche des Frames als Diagnose: pro Gruppe die Range des Meshes
// im Geometrie-Pool und der Bereich der Instanzmatrizen in diesem Frame. Die
// Engine-Draw-Gruppen lassen sich damit gegen die Bereiche auf der GPU pruefen.
void RecordDrawRanges(Render3dDevice& device, const FrameData& frame) {
    device.lastDrawRanges.clear();
    device.lastDrawRanges.reserve(frame.commands.size());

    const std::size_t groupCount = std::min({frame.commands.size(), frame.groups.size(),
                                             frame.commandInfo.size()});

    for (std::size_t index = 0; index < groupCount; ++index) {
        const DrawElementsIndirectCommand& command = frame.commands[index];
        const CommandGroup& group = frame.groups[index];
        const uvec4& info = frame.commandInfo[index];

        DrawRangeInfo3d range;
        range.mesh = group.mesh;
        range.material = group.material;
        range.group = group.group;
        range.contentKind = group.kind;
        range.drawMode =
            group.kind == RenderContentKind::Line ? RenderDrawMode3d::Lines
                                                  : RenderDrawMode3d::Triangles;
        range.castsShadow = group.castsShadow;

        const auto meshEntry = device.pool.meshes.find(group.mesh);
        if (meshEntry != device.pool.meshes.end()) range.meshId = meshEntry->second.assetId;
        if (group.binding.gpu != nullptr) range.materialId = group.binding.gpu->assetId;

        range.firstIndex = command.firstIndex;
        range.indexCount = command.indexCount;
        range.baseVertex = command.baseVertex;
        range.instanceOffset = info.z;
        range.instanceCount = info.y;

        device.lastDrawRanges.push_back(range);
    }
}

void BuildFrameData(Render3dDevice& device, std::span<const Batch3d*> batches,
                    FrameData& frame) {
    ClearFrameData(frame);

    std::size_t totalInstances = 0;
    for (const Batch3d* batch : batches) {
        if (batch != nullptr) totalInstances += batch->getInstanceCount();
    }

    frame.sorted.reserve(totalInstances);
    for (const Batch3d* batch : batches) {
        if (batch == nullptr) continue;

        const auto& instances = detail::Batch3dAccess::Instances(*batch);
        const auto found = device.batchLayouts.find(batch);

        const bool reusable = found != device.batchLayouts.end() &&
                              found->second.batchId == batch->getId() &&
                              found->second.revision == batch->getRevision() &&
                              found->second.instanceCount == instances.size();

        if (reusable) {
            ++device.batchLayoutCacheHits;
            frame.sorted.insert(frame.sorted.end(), found->second.instances.begin(),
                                found->second.instances.end());
            continue;
        }

        BatchLayout3d layout;
        layout.batchId = batch->getId();
        layout.revision = batch->getRevision();
        layout.instanceCount = instances.size();
        layout.instances.reserve(instances.size());
        for (const Batch3d::Instance& instance : instances) {
            if (instance.mesh != nullptr && !instance.mesh->getVertices().empty() &&
                !instance.mesh->getIndices().empty()) {
                layout.instances.push_back(&instance);
            }
        }

        ++device.batchLayoutRebuilds;
        const BatchLayout3d& stored =
            device.batchLayouts.insert_or_assign(batch, std::move(layout)).first->second;
        frame.sorted.insert(frame.sorted.end(), stored.instances.begin(),
                            stored.instances.end());
    }

    // Batches, die in diesem Frame nicht eingereicht wurden, brauchen kein Layout
    // mehr. Das haelt den Cache an die lebenden Batches angepasst.
    for (auto entry = device.batchLayouts.begin(); entry != device.batchLayouts.end();) {
        const bool live = std::find(batches.begin(), batches.end(), entry->first) != batches.end();
        if (live) {
            ++entry;
        } else {
            entry = device.batchLayouts.erase(entry);
        }
    }

    // Mesh- und Materialliste in kanonischer Reihenfolge: sie ist die Basis
    // fuer den Geometrie-Pool und fuer den Schluessel des Frame-Layouts.
    std::unordered_map<const Mesh*, AssetId> meshAssetIds;
    for (const Batch3d::Instance* instance : frame.sorted) {
        if (frame.meshSet.insert(instance->mesh).second) {
            frame.uniqueMeshes.push_back(instance->mesh);
        }
        if (instance->meshId.isValid()) meshAssetIds.try_emplace(instance->mesh, instance->meshId);
    }
    std::ranges::sort(frame.uniqueMeshes, [](const Mesh* a, const Mesh* b) {
        return std::less<const Mesh*>{}(a, b);
    });

    std::vector<AssetId> meshIds;
    meshIds.reserve(frame.uniqueMeshes.size());
    for (const Mesh* mesh : frame.uniqueMeshes) {
        const auto found = meshAssetIds.find(mesh);
        meshIds.push_back(found != meshAssetIds.end() ? found->second : AssetId{});
    }

    std::vector<const Material*> uniqueMaterials;
    std::unordered_set<const Material*> materialSet;
    for (const Batch3d::Instance* instance : frame.sorted) {
        if (instance->material != nullptr && materialSet.insert(instance->material).second) {
            uniqueMaterials.push_back(instance->material);
        }
    }
    std::ranges::sort(uniqueMaterials, [](const Material* a, const Material* b) {
        return std::less<const Material*>{}(a, b);
    });

    const u64 contentKey = ComputeFrameContentKey(device, batches, frame.uniqueMeshes, meshIds,
                                                  uniqueMaterials);
    FrameLayout3d& frameLayout = device.frameLayout;
    frame.contentKey = contentKey;

    // Unveraenderte Szene: Sortierung, Gruppen, Kommandos und Instanzmatrizen
    // sind bereits gebaut und duerfen unveraendert uebernommen werden.
    if (frameLayout.valid && frameLayout.contentKey == contentKey &&
        frameLayout.poolRevision == device.pool.revision) {
        ++device.frameLayoutCacheHits;

        // Auch ohne Neuaufbau altert der Pool: Eintraege, deren Mesh nicht mehr
        // im Frame liegt, verlieren ihre Karenzzeit.
        PrunePool(device, frame.uniqueMeshes, meshIds);

        frame.sorted           = frameLayout.sorted;
        frame.uniqueMeshes     = frameLayout.uniqueMeshes;
        frame.groups           = frameLayout.groups;
        frame.materials        = frameLayout.materials;
        frame.commands         = frameLayout.commands;
        frame.boundsMin        = frameLayout.boundsMin;
        frame.boundsMax        = frameLayout.boundsMax;
        frame.commandMaterial  = frameLayout.commandMaterial;
        frame.commandInfo      = frameLayout.commandInfo;
        frame.instanceMatrices = frameLayout.instanceMatrices;
        frame.instanceCommands = frameLayout.instanceCommands;
        frame.lineCommandStart = frameLayout.lineCommandStart;
        frame.visible.assign(frame.instanceMatrices.size(), 0u);
        RecordDrawRanges(device, frame);
        return;
    }

    EnsureMeshes(device, frame.uniqueMeshes, meshIds);

    // Die Extraktion reicht ihre Draw-Gruppen als Hinweis ein. Haben alle Instanzen
    // einen Hinweis, ist die Hinweisreihenfolge die Draw-Reihenfolge: der Renderer
    // sortiert dann nicht mehr nach Objektadresse. Instanzen ohne Hinweis (direkt
    // eingereichte Batches, Text) folgen in kanonischer Zeigerreihenfolge.
    bool grouped = true;
    for (const Batch3d::Instance* instance : frame.sorted) {
        if (instance->group == kNoDrawGroup3d) {
            grouped = false;
            break;
        }
    }

    // Sortieren: entweder nach Gruppenhinweis der Extraktion, oder nach Mesh und
    // Material, damit gleiche Meshes zusammenliegen und als ein Instanz-Draw
    // zusammengefasst werden koennen.
    std::ranges::stable_sort(
        frame.sorted,
        [grouped](const Batch3d::Instance* a, const Batch3d::Instance* b) {
            // Linien-Instanzen stehen am Ende der Liste: sie werden mit GL_LINES
            // gezeichnet und brauchen einen zusammenhaengenden Block Kommandos.
            const bool aLine = a->kind == RenderContentKind::Line;
            const bool bLine = b->kind == RenderContentKind::Line;
            if (aLine != bLine) return !aLine;

            const bool aGrouped = a->group != kNoDrawGroup3d;
            const bool bGrouped = b->group != kNoDrawGroup3d;
            if (aGrouped != bGrouped) return aGrouped;
            if (aGrouped && bGrouped) return a->group < b->group;

            if (a->mesh != b->mesh) {
                return std::less<const Mesh*>{}(a->mesh, b->mesh);
            }
            if (a->material != b->material) {
                return std::less<const Material*>{}(a->material, b->material);
            }
            if (a->material == nullptr) {
                return OverrideHash(a->overrideMaterial) <
                       OverrideHash(b->overrideMaterial);
            }
            return false;
        });

    std::size_t instanceIndex = 0;
    std::size_t current = 0;

    while (current < frame.sorted.size()) {
        const Batch3d::Instance* first = frame.sorted[current];
        std::size_t end = current + 1;

        const auto sameGroup = [first](const Batch3d::Instance* other) {
            if (first->mesh != other->mesh) return false;
            if (first->material != other->material) return false;
            // Ein Mesh kann als Flaeche und als Linienzug eingereicht werden: die
            // Draw-Gruppe endet an der Inhaltart, weil sie den Draw-Modus bestimmt.
            if (first->kind != other->kind) return false;
            if (first->material == nullptr) {
                return OverrideHash(first->overrideMaterial) == OverrideHash(other->overrideMaterial);
            }
            return true;
        };

        // Eine Draw-Gruppe endet an jeder Gruppen- und an jeder Mesh-/Materialgrenze.
        while (end < frame.sorted.size() && frame.sorted[end]->group == first->group &&
               sameGroup(frame.sorted[end])) {
            ++end;
        }

        const auto meshEntry = device.pool.meshes.find(first->mesh);
        if (meshEntry == device.pool.meshes.end()) {
            current = end;
            continue;
        }

        const u32 commandIndex = static_cast<u32>(frame.commands.size());
        const u32 instanceCount = static_cast<u32>(end - current);
        const u32 visibleBase = static_cast<u32>(frame.instanceMatrices.size());

        CommandGroup group;
        group.mesh = first->mesh;
        group.material = first->material;
        group.group = first->group;
        group.kind = first->kind;
        group.castsShadow = first->material == nullptr || first->material->castsShadow();
        if (first->material == nullptr) group.overrideMaterial = first->overrideMaterial;
        group.firstCommand = commandIndex;
        group.commandCount = 1;
        group.binding = MakeBinding(device, *first);

        frame.groups.push_back(group);

        const std::size_t materialIndex = frame.materials.size();
        frame.materials.push_back(group.binding.record);

        const GpuMesh3d& entry = meshEntry->second;

        DrawElementsIndirectCommand command;
        command.indexCount = entry.indexCount;
        command.instanceCount = instanceCount;
        command.firstIndex = entry.firstIndex;
        command.baseVertex = entry.baseVertex;
        command.baseInstance = commandIndex;
        frame.commands.push_back(command);

        frame.boundsMin.emplace_back(entry.bounds.min, 0.0f);
        frame.boundsMax.emplace_back(entry.bounds.max, 0.0f);
        frame.commandInfo.emplace_back(
            static_cast<u32>(instanceIndex), instanceCount, visibleBase,
            static_cast<u32>(materialIndex));
        frame.commandMaterial.push_back(static_cast<u32>(materialIndex));

        for (std::size_t i = current; i < end; ++i) {
            frame.instanceMatrices.push_back(frame.sorted[i]->transform);
            frame.instanceCommands.push_back(commandIndex);
            ++instanceIndex;
        }

        current = end;
    }

    frame.visible.resize(frame.instanceMatrices.size(), 0);
    frame.commandMaterial.resize(frame.commands.size(), 0);

    // Linien-Gruppen bilden den Abschluss der Kommandoliste: ab hier zeichnet der
    // Renderer mit GL_LINES statt GL_TRIANGLES.
    frame.lineCommandStart = static_cast<u32>(frame.commands.size());
    for (std::size_t i = frame.groups.size(); i > 0; --i) {
        if (frame.groups[i - 1].kind != RenderContentKind::Line) break;
        frame.lineCommandStart = frame.groups[i - 1].firstCommand;
    }

    // Gleiche Batches, Mesh-Daten und Materialien ergeben dasselbe Layout. Der
    // Pool-Revision wird mitgespeichert, damit ein Pool-Rebuild das Layout verwirft.
    ++device.frameLayoutRebuilds;
    frameLayout.contentKey = contentKey;
    frameLayout.poolRevision = device.pool.revision;
    frameLayout.valid = true;
    frameLayout.sorted = frame.sorted;
    frameLayout.uniqueMeshes = frame.uniqueMeshes;
    frameLayout.groups = frame.groups;
    frameLayout.materials = frame.materials;
    frameLayout.commands = frame.commands;
    frameLayout.boundsMin = frame.boundsMin;
    frameLayout.boundsMax = frame.boundsMax;
    frameLayout.commandMaterial = frame.commandMaterial;
    frameLayout.commandInfo = frame.commandInfo;
    frameLayout.instanceMatrices = frame.instanceMatrices;
    frameLayout.instanceCommands = frame.instanceCommands;
    frameLayout.lineCommandStart = frame.lineCommandStart;

    RecordDrawRanges(device, frame);
}

// ─── Culling ────────────────────────────────────────────────────────────────

// Begrenzt die Elemente eines persistenten Instanz-Puffers an der Bytegrenze. Die
// Grenze gilt fuer beide persistenten Puffer zusammen, deshalb geht der Bedarf des
// anderen Puffers in die Rechnung ein. Die Kapazitaet bleibt nie unter der
// tatsaechlich bentigten Anzahl: braucht ein Frame mehr, ueberschreiten die Puffer
// die Grenze voruebergehend.
std::size_t ClampInstanceCapacity(const std::size_t desired, const std::size_t needed,
                                  const std::size_t elementBytes, const std::size_t otherBytes,
                                  const std::size_t maxBytes) {
    if (maxBytes == 0u) return desired;

    const std::size_t budget = maxBytes > otherBytes ? maxBytes - otherBytes : 0u;
    const std::size_t maxCount = budget / elementBytes;
    if (maxCount == 0u) return std::max(desired, needed);

    return std::max(needed, std::min(desired, maxCount));
}

std::size_t PersistentInstanceBytes(const Render3dDevice& device) {
    return device.instanceMatrixCapacity * sizeof(mat4) +
           device.instanceCommandCapacity * sizeof(u32);
}

// Haelt die Instanzdaten ausserhalb des Per-Frame-Rings. Ein Frame mit gleichem
// Layout kann sie unveraendert weiterverwenden.
void EnsurePersistentInstanceBuffers(Render3dDevice& device, const FrameData& frame) {
    if (device.persistentInstanceMatrices == 0) {
        glCreateBuffers(1, &device.persistentInstanceMatrices);
        glCreateBuffers(1, &device.persistentInstanceCommands);

        // Unmittelbar Speicher anlegen: ein SSBO ohne Data Store darf nicht gebunden
        // werden.
        device.instanceMatrixCapacity = ClampInstanceCapacity(
            256u, frame.instanceMatrices.size(), sizeof(mat4),
            device.instanceCommandCapacity * sizeof(u32), device.maxInstanceBytes);
        device.instanceCommandCapacity = ClampInstanceCapacity(
            64u, frame.instanceCommands.size(), sizeof(u32),
            device.instanceMatrixCapacity * sizeof(mat4), device.maxInstanceBytes);
        glNamedBufferData(device.persistentInstanceMatrices,
                          static_cast<GLsizeiptr>(device.instanceMatrixCapacity * sizeof(mat4)),
                          nullptr, GL_DYNAMIC_DRAW);
        glNamedBufferData(device.persistentInstanceCommands,
                          static_cast<GLsizeiptr>(device.instanceCommandCapacity * sizeof(u32)),
                          nullptr, GL_DYNAMIC_DRAW);
    }

    const std::size_t matrixCount = frame.instanceMatrices.size();
    const std::size_t commandCount = frame.instanceCommands.size();

    if (matrixCount > device.instanceMatrixCapacity) {
        device.instanceMatrixCapacity = ClampInstanceCapacity(
            std::max(matrixCount, std::max<std::size_t>(device.instanceMatrixCapacity * 2u, 256u)),
            matrixCount, sizeof(mat4), device.instanceCommandCapacity * sizeof(u32),
            device.maxInstanceBytes);
        glNamedBufferData(device.persistentInstanceMatrices,
                          static_cast<GLsizeiptr>(device.instanceMatrixCapacity * sizeof(mat4)),
                          nullptr, GL_DYNAMIC_DRAW);
    }
    if (commandCount > device.instanceCommandCapacity) {
        device.instanceCommandCapacity = ClampInstanceCapacity(
            std::max(commandCount, std::max<std::size_t>(device.instanceCommandCapacity * 2u, 64u)),
            commandCount, sizeof(u32), device.instanceMatrixCapacity * sizeof(mat4),
            device.maxInstanceBytes);
        glNamedBufferData(device.persistentInstanceCommands,
                          static_cast<GLsizeiptr>(device.instanceCommandCapacity * sizeof(u32)),
                          nullptr, GL_DYNAMIC_DRAW);
    }

    // Ueberschuessige Kapazitaet der Bytegrenze zurueckgeben, sobald der Frame sie
    // nicht mehr braucht.
    if (device.maxInstanceBytes != 0u) {
        if (device.instanceMatrixCapacity > matrixCount &&
            PersistentInstanceBytes(device) > device.maxInstanceBytes) {
            const std::size_t shrunk = ClampInstanceCapacity(
                device.instanceMatrixCapacity, matrixCount, sizeof(mat4),
                device.instanceCommandCapacity * sizeof(u32), device.maxInstanceBytes);
            if (shrunk < device.instanceMatrixCapacity) {
                device.instanceMatrixCapacity = shrunk;
                glNamedBufferData(device.persistentInstanceMatrices,
                                  static_cast<GLsizeiptr>(shrunk * sizeof(mat4)), nullptr,
                                  GL_DYNAMIC_DRAW);
            }
        }
        if (device.instanceCommandCapacity > commandCount &&
            PersistentInstanceBytes(device) > device.maxInstanceBytes) {
            const std::size_t shrunk = ClampInstanceCapacity(
                device.instanceCommandCapacity, commandCount, sizeof(u32),
                device.instanceMatrixCapacity * sizeof(mat4), device.maxInstanceBytes);
            if (shrunk < device.instanceCommandCapacity) {
                device.instanceCommandCapacity = shrunk;
                glNamedBufferData(device.persistentInstanceCommands,
                                  static_cast<GLsizeiptr>(shrunk * sizeof(u32)), nullptr,
                                  GL_DYNAMIC_DRAW);
            }
        }
    }

    if (matrixCount != 0u) {
        glNamedBufferSubData(device.persistentInstanceMatrices, 0,
                             static_cast<GLsizeiptr>(matrixCount * sizeof(mat4)),
                             frame.instanceMatrices.data());
    }
    if (commandCount != 0u) {
        glNamedBufferSubData(device.persistentInstanceCommands, 0,
                             static_cast<GLsizeiptr>(commandCount * sizeof(u32)),
                             frame.instanceCommands.data());
    }

    device.persistentInstanceKey = frame.contentKey;
    device.persistentInstanceRevision = device.pool.revision;
    device.persistentInstanceValid = true;

    // Der CPU-Spiegel beschreibt, was jetzt in den persistenten Puffern steht.
    device.persistentMatrixData = frame.instanceMatrices;
    device.persistentCommandData = frame.instanceCommands;
}

// Laedt gezielt die Instanzmatrizen nach, deren Inhalt sich geaendert hat.
// Voraussetzung ist, dass die Zuordnung der Instanzen zu den Draw-Kommandos
// unveraendert ist: dann bleiben Gruppen, Kommandos und Pufferpositionen gleich
// und nur die betroffenen Matrizen muessen in den bestehenden Puffer geschrieben
// werden. Aendert sich die Zuordnung, hilft nur ein kompletter Upload.
bool UploadInstanceDelta(Render3dDevice& device, const FrameData& frame) {
    if (!device.persistentInstanceValid || device.persistentInstanceMatrices == 0u) return false;

    const std::size_t matrixCount  = frame.instanceMatrices.size();
    const std::size_t commandCount = frame.instanceCommands.size();

    if (matrixCount == 0u) return false;
    if (matrixCount != device.persistentMatrixData.size()) return false;
    if (commandCount != device.persistentCommandData.size()) return false;
    if (frame.instanceCommands != device.persistentCommandData) return false;
    if (matrixCount > device.instanceMatrixCapacity) return false;
    if (commandCount > device.instanceCommandCapacity) return false;

    std::size_t changed = 0u;
    std::size_t runStart = matrixCount;  // kein offener Block geaenderter Instanzen

    // zusammenhaengende Blocks geaenderter Instanzen in einem Upload schreiben
    const auto flushRun = [&](std::size_t end) {
        glNamedBufferSubData(device.persistentInstanceMatrices,
                             static_cast<GLintptr>(runStart * sizeof(mat4)),
                             static_cast<GLsizeiptr>((end - runStart) * sizeof(mat4)),
                             frame.instanceMatrices.data() + runStart);
        for (std::size_t i = runStart; i < end; ++i) {
            device.persistentMatrixData[i] = frame.instanceMatrices[i];
        }
        runStart = matrixCount;
    };

    for (std::size_t i = 0; i < matrixCount; ++i) {
        const bool differs =
            std::memcmp(&frame.instanceMatrices[i], &device.persistentMatrixData[i], sizeof(mat4)) != 0;
        if (differs) {
            if (runStart == matrixCount) runStart = i;
            ++changed;
        } else if (runStart != matrixCount) {
            flushRun(i);
        }
    }
    if (runStart != matrixCount) flushRun(matrixCount);

    if (changed == 0u) {
        // Layout-Schluessel anders, Instanzdaten gleich (z. B. nur Material
        // geaendert): es ist kein Instanz-Upload noetig.
        ++device.instanceUploadSkips;
    } else {
        device.instanceSlotUploads += static_cast<u64>(changed);
    }

    device.persistentInstanceKey = frame.contentKey;
    device.persistentInstanceRevision = device.pool.revision;
    return true;
}

void UploadFrameBuffers(Render3dDevice& device, const FrameData& frame) {
    FrameBuffers3d& buffers = device.buffers;

    const auto upload = [&](glbuffer::RingBuffer& ring, const std::size_t size,
                            const void* data, const bool zero, u32& id,
                            const std::size_t slotIndex) {
        auto& slot = ring.acquire(size);
        if (zero) {
            glbuffer::RingBuffer::zero(slot, size);
        } else {
            glbuffer::RingBuffer::write(slot, data, size);
        }
        id = slot.buffer;
        buffers.frameSlots[slotIndex] = &slot;
    };

    // Gleiches Layout und unveraenderte Pool-Revision: die Instanzdaten liegen
    // bereits auf der GPU. Culling und Shader lesen sie unveraendert.
    const bool reuseInstances = device.persistentInstanceValid &&
                                device.persistentInstanceMatrices != 0u &&
                                device.persistentInstanceCommands != 0u &&
                                device.persistentInstanceKey == frame.contentKey &&
                                device.persistentInstanceRevision == device.pool.revision &&
                                frame.instanceMatrices.size() <= device.instanceMatrixCapacity &&
                                frame.instanceCommands.size() <= device.instanceCommandCapacity;

    if (reuseInstances) {
        ++device.instanceUploadSkips;
        buffers.instanceMatrices = device.persistentInstanceMatrices;
        buffers.instanceCommands = device.persistentInstanceCommands;
    } else if (UploadInstanceDelta(device, frame)) {
        // Nur geaenderte Instanzen sind nachgeladen worden; der Puffer bleibt der
        // gleiche und wird weiter verwendet.
        buffers.instanceMatrices = device.persistentInstanceMatrices;
        buffers.instanceCommands = device.persistentInstanceCommands;
    } else {
        upload(buffers.instanceMatricesRing, frame.instanceMatrices.size() * sizeof(mat4),
               frame.instanceMatrices.data(), false, buffers.instanceMatrices, 0);
        device.instanceUploads += static_cast<u64>(frame.instanceMatrices.size());
        upload(buffers.instanceCommandsRing, frame.instanceCommands.size() * sizeof(u32),
               frame.instanceCommands.data(), false, buffers.instanceCommands, 1);
        EnsurePersistentInstanceBuffers(device, frame);
    }

    upload(buffers.boundsMinRing, frame.boundsMin.size() * sizeof(vec4),
           frame.boundsMin.data(), false, buffers.boundsMin, 2);
    upload(buffers.boundsMaxRing, frame.boundsMax.size() * sizeof(vec4),
           frame.boundsMax.data(), false, buffers.boundsMax, 3);
    upload(buffers.commandInfoRing, frame.commandInfo.size() * sizeof(uvec4),
           frame.commandInfo.data(), false, buffers.commandInfo, 4);
    upload(buffers.commandsRing, frame.commands.size() * sizeof(DrawElementsIndirectCommand),
           frame.commands.data(), false, buffers.commands, 5);
    upload(buffers.visibleIndicesRing, frame.visible.size() * sizeof(u32),
           frame.visible.data(), false, buffers.visibleIndices, 6);
    upload(buffers.materialsRing, frame.materials.size() * sizeof(MaterialRecord),
           frame.materials.data(), false, buffers.materials, 7);
    upload(buffers.countersRing, frame.commands.size() * sizeof(u32), nullptr, true,
           buffers.counters, 8);

    buffers.visibleIndicesSlot = buffers.frameSlots[6];
    buffers.commandsSlot = buffers.frameSlots[5];
    buffers.countersSlot = buffers.frameSlots[8];
}

void ReleaseFrameBuffers(FrameBuffers3d& buffers) {
    const auto release = [&buffers](glbuffer::RingBuffer& ring, const std::size_t index) {
        if (buffers.frameSlots[index] != nullptr) {
            ring.release(*buffers.frameSlots[index]);
        }
    };

    release(buffers.instanceMatricesRing, 0);
    release(buffers.instanceCommandsRing, 1);
    release(buffers.boundsMinRing, 2);
    release(buffers.boundsMaxRing, 3);
    release(buffers.commandInfoRing, 4);
    release(buffers.commandsRing, 5);
    release(buffers.visibleIndicesRing, 6);
    release(buffers.materialsRing, 7);
    release(buffers.countersRing, 8);

    buffers.frameSlots.fill(nullptr);
    buffers.visibleIndicesSlot = nullptr;
    buffers.commandsSlot = nullptr;
    buffers.countersSlot = nullptr;
}

void CullCpu(FrameData& frame, const Frustum& frustum, Render3dStats& stats) {
    std::vector<u32> counts(frame.commands.size(), 0);

    for (std::size_t i = 0; i < frame.instanceMatrices.size(); ++i) {
        const u32 command = frame.instanceCommands[i];
        const Aabb world = Aabb::Transform(
            Aabb{vec3(frame.boundsMin[command]), vec3(frame.boundsMax[command])},
            frame.instanceMatrices[i]);

        if (frustum.intersects(world)) {
            const u32 slot = counts[command]++;
            frame.visible[frame.commandInfo[command].z + slot] = static_cast<u32>(i);
        }
    }

    u64 visible = 0;
    for (std::size_t i = 0; i < frame.commands.size(); ++i) {
        frame.commands[i].instanceCount = counts[i];
        visible += counts[i];
    }

    stats.instances = frame.instanceMatrices.size();
    stats.visible = visible;
    stats.culled = stats.instances - visible;
}

void CullGpu(Render3dDevice& device, FrameData& frame, const Frustum& frustum,
             Render3dStats& stats, const bool collectCpuStats) {
    FrameBuffers3d& buffers = device.buffers;

    if (buffers.countersSlot != nullptr) {
        glbuffer::RingBuffer::zero(*buffers.countersSlot, frame.commands.size() * sizeof(u32));
    }

    struct FrustumBlock {
        vec4 planes[6];
    } block{};
    for (std::size_t i = 0; i < 6; ++i) block.planes[i] = frustum.planes[i];

    glNamedBufferData(buffers.frustumUbo, sizeof(FrustumBlock), &block, GL_DYNAMIC_DRAW);

    GetGLState().useProgram(device.cull.getId());

    glBindBufferBase(GL_UNIFORM_BUFFER, 10, buffers.frustumUbo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, buffers.instanceMatrices);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, buffers.instanceCommands);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, buffers.boundsMin);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, buffers.boundsMax);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 8, buffers.commandInfo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, buffers.visibleIndices);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, buffers.counters);

    device.cull.setUniform("uInstanceCount", static_cast<u32>(frame.instanceMatrices.size()));
    glDispatchCompute(static_cast<GLuint>((frame.instanceMatrices.size() + 63) / 64), 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT |
                    GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);

    GetGLState().useProgram(device.finalize.getId());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, buffers.commands);
    device.finalize.setUniform("uCommandCount", static_cast<u32>(frame.commands.size()));
    glDispatchCompute(static_cast<GLuint>((frame.commands.size() + 63) / 64), 1, 1);
    glMemoryBarrier(GL_SHADER_STORAGE_BARRIER_BIT | GL_COMMAND_BARRIER_BIT |
                    GL_VERTEX_ATTRIB_ARRAY_BARRIER_BIT);

    // Der Command-Buffer darf nicht gleichzeitig als SSBO gebunden bleiben,
    // waehrend er als GL_DRAW_INDIRECT_BUFFER verwendet wird.
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 5, 0);

    // Statistik auf der CPU, damit kein Readback nötig ist. In Schatten-Pässen
    // wird sie übersprungen, weil sie pro Face doppelt cullen würde.
    if (collectCpuStats) CullCpu(frame, frustum, stats);
    stats.gpuCulling = true;
}

void CullAll(const Render3dDevice& device, FrameData& frame, Render3dStats& stats) {
    for (std::size_t i = 0; i < frame.visible.size(); ++i) {
        frame.visible[i] = static_cast<u32>(i);
    }
    for (std::size_t i = 0; i < frame.commands.size(); ++i) {
        frame.commands[i].instanceCount = frame.commandInfo[i].y;
    }

    stats.instances = frame.instanceMatrices.size();
    stats.visible = stats.instances;
    stats.culled = 0;
    stats.gpuCulling = false;

    if (device.buffers.visibleIndicesSlot != nullptr) {
        glbuffer::RingBuffer::write(*device.buffers.visibleIndicesSlot, frame.visible.data(),
                                    frame.visible.size() * sizeof(u32));
    }
    if (device.buffers.commandsSlot != nullptr) {
        glbuffer::RingBuffer::write(*device.buffers.commandsSlot, frame.commands.data(),
                                    frame.commands.size() *
                                        sizeof(DrawElementsIndirectCommand));
    }
}

void Cull(Render3dDevice& device, FrameData& frame, const Frustum& frustum,
          const bool culling, const bool useGpu, Render3dStats& stats,
          const bool collectCpuStats = true) {
    if (!culling) {
        CullAll(device, frame, stats);
        return;
    }

    if (useGpu && device.cull.isValid() && device.finalize.isValid()) {
        CullGpu(device, frame, frustum, stats, collectCpuStats);
    } else {
        CullCpu(frame, frustum, stats);
        stats.gpuCulling = false;
        if (device.buffers.visibleIndicesSlot != nullptr) {
            glbuffer::RingBuffer::write(*device.buffers.visibleIndicesSlot, frame.visible.data(),
                                        frame.visible.size() * sizeof(u32));
        }
        if (device.buffers.commandsSlot != nullptr) {
            glbuffer::RingBuffer::write(*device.buffers.commandsSlot, frame.commands.data(),
                                        frame.commands.size() *
                                            sizeof(DrawElementsIndirectCommand));
        }
    }
}

struct LightBlock {
    vec4 positionType[17];
    vec4 directionRange[17];
    vec4 colorIntensity[17];
    vec4 spot[17];
    i32  lightCount{0};
    i32  shadowLightIndex{0};
    i32  pad0{0};
    i32  pad1{0};
};

struct ShadowUniforms {
    std::array<mat4, kMaxShadowCascades> matrices{};
    vec4 splits{0.0f};
    vec4 params{0.0f};
    vec4 depthBias{0.0f};  // normiert je Kaskade
    f32  strength{1.0f};
    u32  count{0};
};

// Texturunits 9-13 sind im Deferred-Pfad fuer den G-Buffer und HDR reserviert.
constexpr std::array<u32, kMaxShadowCascades> kShadowTextureUnits{6, 7, 8, 22};

void EnsureShaders(Render3dDevice& device) {
    if (!device.forwardClassic.isValid()) {
        device.forwardClassic = Shader::FromSource(BuildSurfaceShader(false, false));
        device.gbufferClassic = Shader::FromSource(BuildSurfaceShader(false, true));
    }

    if (device.bindlessActive && !device.forwardBindless.isValid()) {
        ShaderSourceOptions bindlessOptions;
        bindlessOptions.defines.push_back({"MULTIDRAW", "1"});
        device.forwardBindless =
            Shader::FromSource(BuildSurfaceShader(true, false), bindlessOptions);
        device.gbufferBindless =
            Shader::FromSource(BuildSurfaceShader(true, true), bindlessOptions);
        if (!device.forwardBindless.isValid() || !device.gbufferBindless.isValid()) {
            SLOGW << "Render3d: Bindless-Shader nicht verfuegbar, Fallback auf Texturgruppen";
            device.bindlessActive = false;
        }
    }

    if (!device.lighting.isValid()) {
        std::string source;
        source += "#pragma stage vertex\n";
        source += kLightingVertex;
        source += "\n#pragma stage fragment\n";
        source += kLightCommon;
        source += kShadowSampling;
        source += kLightingFragment;
        device.lighting = Shader::FromSource(source);

        ShaderSourceOptions msaaOptions;
        msaaOptions.defines.push_back({"MSAA", "1"});
        device.lightingMsaa = Shader::FromSource(source, msaaOptions);
        if (!device.lightingMsaa.isValid()) {
            SLOGW << "Render3d: MSAA-Lighting-Shader nicht verfuegbar";
        }
    }

    if (!device.shadow.isValid()) {
        std::string source;
        source += "#pragma stage vertex\n";
        source += kShadowVertex;
        source += "\n#pragma stage fragment\n";
        source += kShadowFragment;
        device.shadow = Shader::FromSource(source);
    }

    if (!device.pointShadow.isValid()) {
        std::string source;
        source += "#pragma stage vertex\n";
        source += kPointShadowVertex;
        source += "\n#pragma stage fragment\n";
        source += kPointShadowFragment;
        device.pointShadow = Shader::FromSource(source);
    }

    if (!device.tonemap.isValid()) {
        std::string source;
        source += "#pragma stage vertex\n";
        source += kTonemapVertex;
        source += "\n#pragma stage fragment\n";
        source += kTonemapFragment;
        device.tonemap = Shader::FromSource(source);
    }

    if (!device.cull.isValid()) {
        device.cull = Shader::FromSource(ShaderStage::Compute, kCullCompute);
    }
    if (!device.finalize.isValid()) {
        device.finalize = Shader::FromSource(ShaderStage::Compute, kFinalizeCompute);
    }
}

void UploadLights(Render3dDevice& device, const Render3dSettings& settings,
                  const std::array<u32, kMaxPointShadowLights>& pointShadowLights,
                  const u32 pointShadowCount) {
    FrameBuffers3d& buffers = device.buffers;

    LightBlock block{};
    block.shadowLightIndex = 0;

    const vec3 shadowDirection = glm::length(settings.shadowLight.direction) > kEpsilon
                                     ? glm::normalize(settings.shadowLight.direction)
                                     : vec3(0.0f, -1.0f, 0.0f);
    block.positionType[0] = vec4(0.0f);
    block.directionRange[0] = vec4(shadowDirection, 0.0f);
    block.colorIntensity[0] = vec4(settings.shadowLight.color, settings.shadowLight.intensity);
    block.spot[0] = vec4(0.0f, 0.0f, -1.0f, 0.0f);  // kein Cube-Schatten

    const u32 extra = std::min<u32>(settings.lightCount, 16);
    for (u32 i = 0; i < extra; ++i) {
        const Light3d& light = settings.lights[i];
        const u32 index = i + 1;
        const vec3 direction = glm::length(light.direction) > kEpsilon
                                   ? glm::normalize(light.direction)
                                   : vec3(0.0f, -1.0f, 0.0f);

        f32 shadowSlot = -1.0f;
        for (u32 slot = 0; slot < pointShadowCount; ++slot) {
            if (pointShadowLights[slot] == i) {
                shadowSlot = static_cast<f32>(slot);
                break;
            }
        }

        block.positionType[index] = vec4(light.position, static_cast<f32>(light.type));
        block.directionRange[index] = vec4(direction, light.range);
        block.colorIntensity[index] = vec4(light.color, light.intensity);
        block.spot[index] = vec4(std::cos(glm::radians(light.innerConeDegrees)),
                                 std::cos(glm::radians(light.outerConeDegrees)), shadowSlot, 0.0f);
    }

    block.lightCount = static_cast<i32>(1 + extra);
    glNamedBufferData(buffers.lightUbo, sizeof(LightBlock), &block, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, buffers.lightUbo);
}

void BindFrameBuffers(const FrameBuffers3d& buffers) {
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, buffers.instanceMatrices);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, buffers.instanceCommands);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 3, buffers.visibleIndices);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 4, buffers.counters);
    // Binding 5 (Commands) wird nur vom Compute-Culling verwendet.
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 6, buffers.boundsMin);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 7, buffers.boundsMax);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 8, buffers.commandInfo);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 9, buffers.materials);
}

void DrawIndirect(const FrameBuffers3d& buffers, const u32 first, const u32 count,
                  const GLenum mode = GL_TRIANGLES) {
    if (count == 0) return;

    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, buffers.commands);
    const auto offset = reinterpret_cast<const void*>(
        static_cast<std::uintptr_t>(first) * sizeof(DrawElementsIndirectCommand));

    glMultiDrawElementsIndirect(mode, GL_UNSIGNED_INT, offset,
                                static_cast<GLsizei>(count),
                                sizeof(DrawElementsIndirectCommand));
}

GLenum DrawModeOf(const CommandGroup& group) {
    return group.kind == RenderContentKind::Line ? GL_LINES : GL_TRIANGLES;
}

// Bindless-Zeichenpfad: ein Aufruf fuer die Dreiecke, ein zweiter fuer den
// Linienblock am Ende der Kommandoliste.
void DrawIndirectGroups(const FrameBuffers3d& buffers, const FrameData& frame,
                        Render3dStats& stats) {
    const u32 total = static_cast<u32>(frame.commands.size());
    const u32 lineStart = std::min(frame.lineCommandStart, total);

    if (lineStart > 0u) {
        DrawIndirect(buffers, 0u, lineStart, GL_TRIANGLES);
        ++stats.drawCalls;
    }
    if (total > lineStart) {
        DrawIndirect(buffers, lineStart, total - lineStart, GL_LINES);
        ++stats.drawCalls;
    }
}

bool HasBackdrop(const Render3dSettings& settings) {
    if (settings.skyDome != nullptr && settings.skyDome->isValid()) return true;
    if (settings.skybox != nullptr && settings.skybox->isValid()) return true;
    return settings.shaderBackground != nullptr && settings.shaderBackground->isValid();
}

void DrawBackdrop(const Render3dSettings& settings, const mat4& inverseViewProjection,
                  const vec3& cameraPosition, const i32 width, const i32 height) {
    if (settings.skyDome != nullptr && settings.skyDome->isValid()) {
        settings.skyDome->draw(inverseViewProjection, cameraPosition);
    } else if (settings.skybox != nullptr && settings.skybox->isValid()) {
        settings.skybox->draw(inverseViewProjection, cameraPosition);
    } else if (settings.shaderBackground != nullptr && settings.shaderBackground->isValid()) {
        settings.shaderBackground->draw(width, height);
    }
}

void ApplyShadowUniforms(const Shader& shader, const ShadowUniforms& shadow) {
    shader.setUniform("uShadowMatrices", shadow.matrices.data(),
                      static_cast<GLsizei>(kMaxShadowCascades));
    shader.setUniform("uShadowSplits", shadow.splits);
    shader.setUniform("uShadowParams", shadow.params);
    shader.setUniform("uShadowBias", shadow.depthBias);
    shader.setUniform("uShadowStrength", shadow.strength);
    shader.setUniform("uShadowMap0", static_cast<i32>(kShadowTextureUnits[0]));
    shader.setUniform("uShadowMap1", static_cast<i32>(kShadowTextureUnits[1]));
    shader.setUniform("uShadowMap2", static_cast<i32>(kShadowTextureUnits[2]));
    shader.setUniform("uShadowMap3", static_cast<i32>(kShadowTextureUnits[3]));
}

void BindShadowMaps(Render3dDevice& device, const ShadowUniforms& shadow) {
    for (u32 i = 0; i < kMaxShadowCascades; ++i) {
        const u32 depth = i < shadow.count ? device.shadows[i].depth : 0;
        // Nie Textur 0 binden: sampler2DShadow erwartet eine Tiefentextur mit
        // aktivem Vergleich, sonst ist das Sampling undefiniert.
        glBindTextureUnit(kShadowTextureUnits[i], depth != 0 ? depth : device.shadowFallback);
        ++device.textureBinds;
    }
}

void ApplyPointShadowUniforms(const Shader& shader, const Render3dSettings& settings) {
    const f32 radius =
        settings.pointShadows.pcfKernel >= 3
            ? 2.0f / static_cast<f32>(std::max<u32>(settings.pointShadows.resolution, 1))
            : 0.0f;
    shader.setUniform("uPointShadowParams",
                      vec4(settings.pointShadows.depthBias, settings.pointShadows.normalBias,
                           radius, 0.0f));
    shader.setUniform("uPointShadowStrength",
                      std::clamp(settings.pointShadows.strength, 0.0f, 1.0f));
}

void BindPointShadowMaps(Render3dDevice& device) {
    for (u32 i = 0; i < kMaxPointShadowLights; ++i) {
        const u32 cube = i < device.pointShadowActive ? device.pointShadows[i].cube : 0;
        glBindTextureUnit(14 + i, cube != 0 ? cube : device.pointShadowFallback);
        ++device.textureBinds;
    }
}

// Groesste Tiefe entlang der Blickrichtung, in der noch Geometrie liegt.
// Damit fittet der Schatten nur den sichtbaren Szenenausschnitt statt des
// kompletten maxDistance-Kegels: Eine 20-Einheiten-Szene bekommt so rund
// fuenfmal feinere Shadow-Map-Texel als mit dem 100-Einheiten-Default.
f32 ShadowSceneDepth(const FrameData& frame, const mat4& view) {
    f32 depth = 0.0f;
    for (std::size_t i = 0; i < frame.instanceMatrices.size(); ++i) {
        const u32 command = frame.instanceCommands[i];
        if (command >= frame.boundsMin.size() || command >= frame.boundsMax.size()) continue;

        const Aabb bounds = Aabb::Transform(
            Aabb{vec3(frame.boundsMin[command]), vec3(frame.boundsMax[command])},
            frame.instanceMatrices[i]);
        for (const vec3& corner : bounds.corners()) {
            depth = std::max(depth, -(view * vec4(corner, 1.0f)).z);
        }
    }
    return depth;
}

void ComputeShadowMatrices(const Render3dSettings& settings, const mat4& view,
                           const mat4& projection, const f32 aspect, const f32 sceneDepth,
                           ShadowUniforms& shadow) {
    (void)projection;
    const u32 count = settings.shadows.mode == ShadowMode::Cascaded ? kMaxShadowCascades : 1u;
    shadow.count = count;

    const f32 nearPlane = std::max(settings.camera.nearPlane, 0.01f);
    const f32 requestedFar =
        std::max(nearPlane + 1.0f,
                 std::min(settings.camera.farPlane,
                          nearPlane + std::max(settings.shadows.maxDistance, 1.0f)));
    // Nur so weit fitten, wie tatsaechlich Geometrie liegt. Der Rand deckt
    // Caster knapp hinter dem letzten Empfaenger ab.
    const f32 farPlane =
        std::clamp(sceneDepth * 1.05f + 0.25f, nearPlane + 1.0f, requestedFar);

    std::array<f32, kMaxShadowCascades> splits{};
    splits.fill(farPlane);
    if (count > 1u) {
        const f32 lambda = std::clamp(settings.shadows.splitLambda, 0.0f, 1.0f);
        for (u32 i = 0; i + 1u < count; ++i) {
            const f32 p = static_cast<f32>(i + 1u) / static_cast<f32>(count);
            const f32 logarithmic = nearPlane * std::pow(farPlane / nearPlane, p);
            const f32 uniform = nearPlane + (farPlane - nearPlane) * p;
            splits[i] = lambda * logarithmic + (1.0f - lambda) * uniform;
        }
    }

    const vec3 lightDirection = glm::length(settings.shadowLight.direction) > kEpsilon
                                    ? glm::normalize(settings.shadowLight.direction)
                                    : vec3(0.0f, -1.0f, 0.0f);

    vec3 up(0.0f, 1.0f, 0.0f);
    if (std::abs(glm::dot(lightDirection, up)) > 0.99f) up = vec3(1.0f, 0.0f, 0.0f);

    // Reine Lichtrotation ohne Translation: Die Shadow-Map-Texel bleiben damit
    // weltfest. Wuerde die Lichtkamera dem Kamerazentrum folgen, wandert das
    // Texelraster bei jeder Drehung unter der Szene und der Schatten flimmert.
    const mat4 lightRotation = glm::lookAt(vec3(0.0f), lightDirection, up);

    f32 previousSplit = nearPlane;
    for (u32 cascade = 0; cascade < count; ++cascade) {
        const f32 subNear = std::max(previousSplit, 0.01f);
        const f32 subFar = std::max(splits[cascade], subNear + 0.01f);

        const mat4 subProjection = glm::perspective(
            glm::radians(settings.camera.fovYDegrees), aspect > 0.0f ? aspect : 1.0f, subNear,
            subFar);
        const mat4 inverse = glm::inverse(subProjection * view);

        std::array<vec3, 8> corners{};
        u32 index = 0;
        for (const f32 x : {-1.0f, 1.0f}) {
            for (const f32 y : {-1.0f, 1.0f}) {
                for (const f32 z : {-1.0f, 1.0f}) {
                    const vec4 point = inverse * vec4(x, y, z, 1.0f);
                    corners[index++] = vec3(point) / point.w;
                }
            }
        }

        vec3 center(0.0f);
        for (const vec3& corner : corners) center += corner;
        center /= 8.0f;

        // Kugelradius um den Frustum-Mittelpunkt fuer den Tiefenbereich. Er
        // deckt auch Caster ab, die oben aus dem Kamera-Frustum ragen.
        f32 radius = 0.0f;
        for (const vec3& corner : corners) radius = std::max(radius, glm::length(corner - center));

        // Lichtraum-AABB der Frustum-Ecken: seitlich deutlich enger als die
        // Kugel und damit mehr effektive Aufloesung bei gleicher Map-Groesse.
        vec3 lightMin = vec3(lightRotation * vec4(corners[0], 1.0f));
        vec3 lightMax = lightMin;
        for (const vec3& corner : corners) {
            const vec3 point(lightRotation * vec4(corner, 1.0f));
            lightMin = glm::min(lightMin, point);
            lightMax = glm::max(lightMax, point);
        }

        const i32 resolution = static_cast<i32>(
            count == 1u ? settings.shadows.simpleResolution
                        : settings.shadows.cascadeResolutions[cascade]);
        const f32 resolutionScale = static_cast<f32>(std::max(resolution, 1));

        // Quadratische Box mit etwas Rand (Off-Screen-Caster) und auf ein
        // festes Raster gerundeter Kantenlaenge, damit die Texelgroesse nur in
        // diskreten Schritten wechselt (z. B. beim Zoom).
        f32 halfExtent = std::max(lightMax.x - lightMin.x, lightMax.y - lightMin.y) * 0.5f;
        halfExtent = std::max(halfExtent * 1.05f, 0.5f);
        halfExtent = std::ceil(halfExtent * 4.0f) / 4.0f;
        const f32 texel = (2.0f * halfExtent) / resolutionScale;

        // Ortho-Zentrum in Lichtkoordinaten auf ganze Texel snappen.
        vec2 centerLight = (vec2(lightMin) + vec2(lightMax)) * 0.5f;
        centerLight.x = std::floor(centerLight.x / texel) * texel;
        centerLight.y = std::floor(centerLight.y / texel) * texel;

        // Kugelbasierter Tiefenbereich: rotationsinvariant und damit frei von
        // springender Tiefenquantisierung.
        const vec3 centerLight3d(lightRotation * vec4(center, 1.0f));
        const f32 depthMargin = radius * 0.1f + 0.5f;
        const f32 zNear = -(centerLight3d.z + radius + depthMargin);
        const f32 zFar = -(centerLight3d.z - radius - depthMargin);

        const mat4 lightProjection =
            glm::ortho(centerLight.x - halfExtent, centerLight.x + halfExtent,
                       centerLight.y - halfExtent, centerLight.y + halfExtent, zNear, zFar);

        shadow.matrices[cascade] = lightProjection * lightRotation;

        // Der Bias ist in Welt-Einheiten angegeben und muss pro Kaskade auf
        // den jeweiligen normierten Tiefenbereich umgerechnet werden.
        const f32 depthRange = std::max(zFar - zNear, 1e-4f);
        shadow.depthBias[cascade] =
            std::max(settings.shadows.depthBias, 0.0f) / depthRange;

        previousSplit = splits[cascade];
    }

    for (u32 i = count; i < kMaxShadowCascades; ++i) shadow.matrices[i] = mat4(1.0f);

    shadow.splits = vec4(splits[0], splits[1], splits[2], static_cast<f32>(count));
    const f32 pcfRadius =
        settings.shadows.pcf
            ? static_cast<f32>(std::max<u32>(settings.shadows.pcfKernel / 2u, 1u))
            : 0.0f;
    shadow.params = vec4(0.0f, settings.shadows.normalBias,
                         settings.shadows.pcf ? 1.0f : 0.0f, pcfRadius);
    shadow.strength = std::clamp(settings.shadows.strength, 0.0f, 1.0f);
}

void RenderShadowPass(Render3dDevice& device, FrameData& frame,
                      const Render3dSettings& settings, const ShadowUniforms& shadow,
                      const u32 cascade, const bool useGpu, Render3dStats& stats) {
    if (shadow.count == 0) return;

    ShadowTarget3d& target = device.shadows[cascade];
    if (target.fbo == 0) return;

    GpuDebugScope debugScope("Shadow-Pass");
    GLState& state = GetGLState();

    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    state.setViewport(0, 0, target.width, target.height);
    glClear(GL_DEPTH_BUFFER_BIT);

    state.setCapability(GL_DEPTH_TEST, true);
    state.setDepthFunc(GL_LEQUAL);
    state.setDepthMask(true);
    state.setCapability(GL_BLEND, false);
    state.setCapability(GL_CULL_FACE, false);
    state.setCapability(GL_POLYGON_OFFSET_FILL, true);
    glPolygonOffset(2.0f, 4.0f);

    // VAO vor dem ersten Programmgebrauch binden, damit die Attributbelegung
    // beim ersten Draw bereits dem spaeteren Zustand entspricht.
    state.bindVertexArray(device.pool.vao);

    Shader& shader = device.shadow;
    shader.use();
    shader.setUniform("uViewProjection", shadow.matrices[cascade]);

    BindFrameBuffers(device.buffers);

    Render3dStats shadowStats;
    Cull(device, frame, Frustum::FromViewProjection(shadow.matrices[cascade]),
         settings.frustumCulling, useGpu, shadowStats, false);
    shader.use();

    for (const CommandGroup& group : frame.groups) {
        if (!group.castsShadow) continue;
        const DrawElementsIndirectCommand& command = frame.commands[group.firstCommand];
        if (command.instanceCount == 0 || command.indexCount == 0) continue;

        shader.setUniform("uCommandIndex", group.firstCommand);
        DrawIndirect(device.buffers, group.firstCommand, 1, DrawModeOf(group));
        ++stats.drawCalls;
    }

    // Erst das Programm loesen, dann die VAO: Bindet man die VAO bei noch
    // aktivem Programm auf 0, kompiliert NVIDIA den Vertex-Shader erneut
    // ("Vertex shader in program ... is being recompiled based on GL state").
    Shader::Unbind();
    state.bindVertexArray(0);
    state.setCapability(GL_POLYGON_OFFSET_FILL, false);
    stats.shadowCascades = shadow.count;
}

void RenderPointShadowPass(
    Render3dDevice& device, FrameData& frame, const Render3dSettings& settings,
    const std::array<u32, kMaxPointShadowLights>& lights, const u32 count,
    const bool useGpu, Render3dStats& stats) {
    if (count == 0) return;

    Shader& shader = device.pointShadow;
    if (!shader.isValid()) return;

    const i32 size =
        static_cast<i32>(std::clamp<u32>(settings.pointShadows.resolution, 64u, 2048u));

    GpuDebugScope debugScope("Point-Shadow-Pass");
    GLState& state = GetGLState();

    state.setCapability(GL_DEPTH_TEST, true);
    state.setDepthFunc(GL_LEQUAL);
    state.setDepthMask(true);
    state.setCapability(GL_BLEND, false);
    state.setCapability(GL_CULL_FACE, false);
    state.setCapability(GL_POLYGON_OFFSET_FILL, false);

    // VAO einmal fuer alle Wuerfelflaechen binden. Ein Unbind zwischen den
    // Faces wuerde den Vertex-Shader-Zustand erneut invalidieren.
    state.bindVertexArray(device.pool.vao);
    shader.use();
    BindFrameBuffers(device.buffers);

    constexpr std::array<vec3, 6> faceDirections = {
        vec3(1.0f, 0.0f, 0.0f),  vec3(-1.0f, 0.0f, 0.0f), vec3(0.0f, 1.0f, 0.0f),
        vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f),  vec3(0.0f, 0.0f, -1.0f)};
    constexpr std::array<vec3, 6> faceUps = {
        vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, 0.0f, 1.0f),
        vec3(0.0f, 0.0f, -1.0f), vec3(0.0f, -1.0f, 0.0f), vec3(0.0f, -1.0f, 0.0f)};

    for (u32 slot = 0; slot < count; ++slot) {
        constexpr auto nearPlane = 0.05f;
        EnsurePointShadowTarget(device.pointShadows[slot], size);
        const PointShadowTarget3d& target = device.pointShadows[slot];
        if (target.cube == 0) continue;

        const Light3d& light = settings.lights[lights[slot]];
        const f32 farPlane = std::max(light.range, nearPlane + 0.1f);
        const mat4 projection =
            glm::perspective(glm::radians(90.0f), 1.0f, nearPlane, farPlane);

        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
        state.setViewport(0, 0, size, size);

        shader.use();
        shader.setUniform("uLightPosition", light.position);
        shader.setUniform("uRange", farPlane);

        for (u32 face = 0; face < 6; ++face) {
            glNamedFramebufferTextureLayer(target.fbo, GL_DEPTH_ATTACHMENT, target.cube, 0,
                                           static_cast<GLint>(face));
            // Clear nie bei aktivem Programm: das kann ebenfalls eine
            // Shader-Neukompilierung ausloesen.
            Shader::Unbind();
            glClear(GL_DEPTH_BUFFER_BIT);

            const mat4 view = glm::lookAt(light.position,
                                          light.position + faceDirections[face],
                                          faceUps[face]);
            const mat4 viewProjection = projection * view;
            shader.setUniform("uViewProjection", viewProjection);

            Cull(device, frame, Frustum::FromViewProjection(viewProjection),
                 settings.frustumCulling, useGpu, stats, false);
            shader.use();

            for (const CommandGroup& group : frame.groups) {
                if (!group.castsShadow) continue;
                const DrawElementsIndirectCommand& command = frame.commands[group.firstCommand];
                if (command.instanceCount == 0 || command.indexCount == 0) continue;
                shader.setUniform("uCommandIndex", group.firstCommand);
                DrawIndirect(device.buffers, group.firstCommand, 1, DrawModeOf(group));
                ++stats.drawCalls;
            }
        }
    }

    // Siehe RenderShadowPass: Programm vor der VAO loesen.
    Shader::Unbind();
    state.bindVertexArray(0);
}

void BindClassicMaterial(const Shader& shader, Render3dDevice& device,
                         const MaterialBinding& binding) {
    const auto use = [&device](const Texture2d& texture, const Texture2d& fallback,
                               const i32 unit) {
        if (texture.isValid()) texture.use(unit);
        else fallback.use(unit);
        ++device.textureBinds;
    };

    if (binding.gpu != nullptr) {
        use(binding.gpu->albedo, device.white, 0);
        use(binding.gpu->metallic, device.white, 1);
        use(binding.gpu->roughness, device.white, 2);
        use(binding.gpu->ao, device.white, 3);
        use(binding.gpu->normal, device.flatNormal, 4);
        use(binding.gpu->emissive, device.white, 5);
    } else {
        device.white.use(0);
        device.white.use(1);
        device.white.use(2);
        device.white.use(3);
        device.flatNormal.use(4);
        device.white.use(5);
    }

    shader.setUniform("uAlbedo", 0);
    shader.setUniform("uMetallic", 1);
    shader.setUniform("uRoughness", 2);
    shader.setUniform("uAo", 3);
    shader.setUniform("uNormal", 4);
    shader.setUniform("uEmissive", 5);
    shader.setUniform("uAlbedoFactor", binding.record.albedoFactor);
    shader.setUniform("uEmissiveFactor", binding.record.emissiveFactor);
    shader.setUniform("uParams0", binding.record.params0);
    shader.setUniform("uParams1", binding.record.params1);
    shader.setUniform("uParams2", binding.record.params2);
}

void RenderForward(Render3dDevice& device, FrameData& frame, const Render3dSettings& settings,
                   const mat4& viewProjection, const vec3& cameraPosition,
                   const ShadowUniforms& shadow, const bool useGpu, Render3dStats& stats) {
    RenderTarget3d& target = device.hdr;
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    GpuDebugScope debugScope("Forward-Pass");
    GLState& state = GetGLState();
    state.setViewport(0, 0, target.width, target.height);

    Shader& shader = device.bindlessActive ? device.forwardBindless : device.forwardClassic;
    if (!shader.isValid()) return;

    // Zustand und VAO vor dem ersten glUseProgram setzen: die Vertex-Fetch-
    // Konfiguration ist Teil des Zustands, den der Treiber in den Shader
    // einbackt. Ein spaeteres Umschalten wuerde eine Neukompilierung ausloesen.
    state.setCapability(GL_DEPTH_TEST, true);
    state.setDepthFunc(GL_LEQUAL);
    state.setDepthMask(true);
    state.setCapability(GL_CULL_FACE, false);
    state.setCapability(GL_BLEND, true);
    state.setBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    state.bindVertexArray(device.pool.vao);

    shader.use();
    shader.setUniform("uViewProjection", viewProjection);
    shader.setUniform("uCameraPosition", cameraPosition);
    shader.setUniform("uShading", static_cast<i32>(settings.shading));
    ApplyShadowUniforms(shader, shadow);
    ApplyPointShadowUniforms(shader, settings);

    glBindBufferBase(GL_UNIFORM_BUFFER, 0, device.buffers.lightUbo);
    BindFrameBuffers(device.buffers);
    BindShadowMaps(device, shadow);
    BindPointShadowMaps(device);

    Cull(device, frame, Frustum::FromViewProjection(viewProjection),
         settings.frustumCulling, useGpu, stats);
    shader.use();

    if (device.bindlessActive) {
        DrawIndirectGroups(device.buffers, frame, stats);
    } else {
        for (const CommandGroup& group : frame.groups) {
            const DrawElementsIndirectCommand& command = frame.commands[group.firstCommand];
            if (command.instanceCount == 0 || command.indexCount == 0) continue;

            BindClassicMaterial(shader, device, group.binding);
            shader.setUniform("uCommandIndex", group.firstCommand);
            DrawIndirect(device.buffers, group.firstCommand, 1, DrawModeOf(group));
        }
        stats.drawCalls += frame.groups.size();
    }
    stats.bindless = device.bindlessActive;

    Shader::Unbind();
    state.bindVertexArray(0);
    state.setCapability(GL_BLEND, false);
}

void DrawGeometryPass(Render3dDevice& device, FrameData& frame,
                      const mat4& viewProjection, const bool culling, const bool useGpu,
                      Render3dStats& stats) {
    const GBuffer3d& target = device.gbuffer;
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    GpuDebugScope debugScope("Geometry-Pass");
    GLState& state = GetGLState();
    state.setViewport(0, 0, target.width, target.height);
    Shader::Unbind();
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    const Shader& shader = device.bindlessActive ? device.gbufferBindless : device.gbufferClassic;
    if (!shader.isValid()) return;

    state.setCapability(GL_DEPTH_TEST, true);
    state.setDepthFunc(GL_LEQUAL);
    state.setDepthMask(true);
    state.setCapability(GL_CULL_FACE, false);
    state.setCapability(GL_BLEND, false);

    state.bindVertexArray(device.pool.vao);

    shader.use();
    shader.setUniform("uViewProjection", viewProjection);

    BindFrameBuffers(device.buffers);

    Cull(device, frame, Frustum::FromViewProjection(viewProjection), culling, useGpu,
         stats);
    shader.use();

    if (device.bindlessActive) {
        DrawIndirectGroups(device.buffers, frame, stats);
    } else {
        for (const CommandGroup& group : frame.groups) {
            const DrawElementsIndirectCommand& command = frame.commands[group.firstCommand];
            if (command.instanceCount == 0 || command.indexCount == 0) continue;

            BindClassicMaterial(shader, device, group.binding);
            shader.setUniform("uCommandIndex", group.firstCommand);
            DrawIndirect(device.buffers, group.firstCommand, 1, DrawModeOf(group));
        }
        stats.drawCalls += frame.groups.size();
    }

    stats.bindless = device.bindlessActive;
    Shader::Unbind();
    state.bindVertexArray(0);
}

void RenderDeferred(Render3dDevice& device, FrameData& frame, const Render3dSettings& settings,
                    const mat4& viewProjection, const vec3& cameraPosition,
                    const ShadowUniforms& shadow, const bool useGpu, Render3dStats& stats) {
    DrawGeometryPass(device, frame, viewProjection, settings.frustumCulling, useGpu, stats);

    const RenderTarget3d& target = device.hdr;
    glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
    GpuDebugScope debugScope("Deferred-Lighting");
    GLState& state = GetGLState();
    state.setViewport(0, 0, target.width, target.height);

    const Shader& shader = device.hdr.samples > 1 ? device.lightingMsaa : device.lighting;
    if (!shader.isValid()) return;

    state.setCapability(GL_DEPTH_TEST, false);
    state.setCapability(GL_BLEND, false);
    state.bindVertexArray(device.emptyVao);
    if (device.hdr.samples > 1) {
        // Ein Fragment-Durchlauf pro Sample, damit jede Abtastung ihre eigenen
        // G-Buffer-Werte (Tiefe, Normale, Albedo) bekommt.
        state.setCapability(GL_SAMPLE_SHADING, true);
        glMinSampleShading(1.0f);
    }

    shader.use();
    shader.setUniform("uCameraPosition", cameraPosition);
    shader.setUniform("uShading", static_cast<i32>(settings.shading));
    shader.setUniform("uInverseViewProjection", glm::inverse(viewProjection));
    shader.setUniform("uNearFar", vec2(settings.camera.nearPlane, settings.camera.farPlane));
    shader.setUniform("uClearColor",
                      vec4(settings.clearColor.r / 255.0f, settings.clearColor.g / 255.0f,
                           settings.clearColor.b / 255.0f, settings.clearColor.a / 255.0f));
    shader.setUniform("uSkyActive", HasBackdrop(settings) ? 1 : 0);
    ApplyShadowUniforms(shader, shadow);
    ApplyPointShadowUniforms(shader, settings);

    glBindBufferBase(GL_UNIFORM_BUFFER, 0, device.buffers.lightUbo);

    glBindTextureUnit(9, device.gbuffer.albedo);
    glBindTextureUnit(10, device.gbuffer.normal);
    glBindTextureUnit(11, device.gbuffer.emissive);
    glBindTextureUnit(12, device.gbuffer.depth);
    shader.setUniform("uGAlbedo", 9);
    shader.setUniform("uGNormal", 10);
    shader.setUniform("uGEmissive", 11);
    shader.setUniform("uDepth", 12);

    BindShadowMaps(device, shadow);
    BindPointShadowMaps(device);

    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (device.hdr.samples > 1) state.setCapability(GL_SAMPLE_SHADING, false);

    Shader::Unbind();
    state.bindVertexArray(0);

    stats.drawCalls += 1;
}

void RenderTonemap(Render3dDevice& device, const Render3dSettings& settings, const GLint drawFbo,
                   const std::array<GLint, 4>& viewport, const u32 hdrColor) {
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, drawFbo);
    GpuDebugScope debugScope("Tonemap");
    GLState& state = GetGLState();
    state.setViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

    const Shader& shader = device.tonemap;
    if (!shader.isValid()) return;

    state.setCapability(GL_DEPTH_TEST, false);
    state.setCapability(GL_BLEND, false);
    state.bindVertexArray(device.emptyVao);

    shader.use();
    glBindTextureUnit(13, hdrColor);
    shader.setUniform("uHdr", 13);
    shader.setUniform("uExposure", settings.exposure);

    glDrawArrays(GL_TRIANGLES, 0, 3);

    Shader::Unbind();
    state.bindVertexArray(0);

    if (settings.clearDepthAfter) {
        state.setDepthMask(true);
        glClear(GL_DEPTH_BUFFER_BIT);
    }
}

Render3dStats RenderFrame(std::span<const Batch3d*> batches,
                          const Render3dSettings& settings) {
    Render3dStats stats;
    stats.path = settings.path;
    stats.shading = settings.shading;

    Render3dDevice* device = DeviceForCurrentContext();
    if (device == nullptr) return stats;

    device->meshGraceFrames = settings.meshGraceFrames;
    device->maxPoolMeshes = settings.maxPoolMeshes;
    device->pool.maxBytes = settings.maxPoolBytes;
    device->poolCompactionFrames = settings.poolCompactionFrames;
    device->maxInstanceBytes = settings.maxInstanceBytes;

    // Letztes GPU-Ergebnis übernehmen (1–3 Frames Verzögerung, kein Stall).
    f32 resolvedGpuMs = 0.0f;
    device->frameTimer.resolve(resolvedGpuMs);
    stats.gpuTimeMs = device->frameTimer.getLastMilliseconds();
    device->textureBinds = 0;
    stats.geometryPoolRebuilds = device->pool.rebuilds;
    stats.geometryPoolCacheHits = device->pool.cacheHits;
    stats.geometryPoolMeshes = static_cast<u64>(device->pool.meshes.size());
    stats.geometryPoolRevision = device->pool.revision;
    stats.geometryPoolAppends = device->pool.appends;
    stats.geometryPoolUpdates = device->pool.updates;
    stats.geometryPoolRebinds = device->pool.rebinds;
    stats.geometryPoolEvictions = device->pool.evictions;
    stats.geometryPoolCompactions = device->pool.compactions;
    stats.geometryPoolBytes = static_cast<u64>(PoolCapacityBytes(device->pool));
    stats.instanceBytes = static_cast<u64>(PersistentInstanceBytes(*device));
    stats.materialUploads = device->materialUploads;
    stats.materialRebinds = device->materialRebinds;
    stats.materialCacheSize = static_cast<u64>(device->materials.size());
    stats.instanceUploads = device->instanceUploads;
    stats.instanceUploadSkips = device->instanceUploadSkips;
    stats.instanceSlotUploads = device->instanceSlotUploads;
    stats.batchLayoutRebuilds = device->batchLayoutRebuilds;
    stats.batchLayoutCacheHits = device->batchLayoutCacheHits;
    stats.frameLayoutRebuilds = device->frameLayoutRebuilds;
    stats.frameLayoutCacheHits = device->frameLayoutCacheHits;
    const GLStateStats stateBefore = GetGLState().getStats();

    EnsureFrameBuffers(*device);
    device->bindlessActive = device->bindless.available && settings.bindlessTextures;
    EnsureShaders(*device);

    GLint viewport[4] = {};
    glGetIntegerv(GL_VIEWPORT, viewport);
    const i32 width = viewport[2];
    const i32 height = viewport[3];
    if (width <= 0 || height <= 0) return stats;

    auto savedDraw = 0;
    auto savedRead = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &savedDraw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedRead);

    if (device->frame == nullptr) device->frame = std::make_unique<FrameData>();
    FrameData& frame = *device->frame;
    BuildFrameData(*device, batches, frame);
    if (frame.commands.empty() && !HasBackdrop(settings)) return stats;

    const bool useGpuCulling =
        settings.gpuCulling && settings.frustumCulling &&
        (settings.gpuCullingThreshold == 0 ||
         frame.sorted.size() >= settings.gpuCullingThreshold);

    const bool timed = settings.gpuTiming && device->frameTimer.begin();

    UploadFrameBuffers(*device, frame);
    stats.geometryPoolRebuilds = device->pool.rebuilds;
    stats.geometryPoolCacheHits = device->pool.cacheHits;
    stats.geometryPoolMeshes = static_cast<u64>(device->pool.meshes.size());
    stats.geometryPoolRevision = device->pool.revision;
    stats.geometryPoolAppends = device->pool.appends;
    stats.geometryPoolUpdates = device->pool.updates;
    stats.geometryPoolRebinds = device->pool.rebinds;
    stats.geometryPoolEvictions = device->pool.evictions;
    stats.geometryPoolCompactions = device->pool.compactions;
    stats.geometryPoolBytes = static_cast<u64>(PoolCapacityBytes(device->pool));
    stats.instanceBytes = static_cast<u64>(PersistentInstanceBytes(*device));
    stats.materialUploads = device->materialUploads;
    stats.materialRebinds = device->materialRebinds;
    stats.materialCacheSize = static_cast<u64>(device->materials.size());
    stats.instanceUploads = device->instanceUploads;
    stats.instanceUploadSkips = device->instanceUploadSkips;
    stats.instanceSlotUploads = device->instanceSlotUploads;
    stats.batchLayoutRebuilds = device->batchLayoutRebuilds;
    stats.batchLayoutCacheHits = device->batchLayoutCacheHits;
    stats.frameLayoutRebuilds = device->frameLayoutRebuilds;
    stats.frameLayoutCacheHits = device->frameLayoutCacheHits;

    const f32 aspect = static_cast<f32>(width) / static_cast<f32>(height);
    mat4 view;
    mat4 projection;
    vec3 cameraPosition;

    if (settings.useExplicitMatrices) {
        view = settings.view;
        projection = settings.projection;
        cameraPosition = vec3(glm::inverse(view)[3]);
    } else {
        view = settings.camera.viewMatrix();
        projection = settings.camera.projectionMatrix(aspect);
        cameraPosition = settings.camera.position;
    }

    const mat4 viewProjection = projection * view;

    i32 samples = ClampTextureSamples(settings.msaaSamples);
    if (samples > 1 && settings.path == RenderPath::Deferred &&
        !device->lightingMsaa.isValid()) {
        if (!device->warnedMsaaFallback) {
            SLOGW << "Render3d: MSAA im Deferred-Pfad nicht verfuegbar, Fallback auf 1x";
            device->warnedMsaaFallback = true;
        }
        samples = 1;
    }

    EnsureHdrTarget(*device, width, height, samples);
    if (settings.path == RenderPath::Deferred) {
        EnsureGBuffer(*device, width, height, samples);
        // Beide Ziele muessen dieselbe Samplezahl haben: der MSAA-Lighting-
        // Shader liest den G-Buffer per Sample und schreibt in das HDR-Ziel.
        const i32 effective = std::min(device->hdr.samples, device->gbuffer.samples);
        if (effective != device->hdr.samples) {
            EnsureHdrTarget(*device, width, height, effective);
        }
        if (effective != device->gbuffer.samples) {
            EnsureGBuffer(*device, width, height, effective);
        }
    }

    std::array<u32, kMaxPointShadowLights> pointShadowLights{};
    u32 pointShadowCount = 0;
    if (settings.pointShadows.enabled) {
        const u32 candidates = std::min<u32>(settings.lightCount, 16);
        for (u32 i = 0; i < candidates && pointShadowCount < kMaxPointShadowLights; ++i) {
            const Light3d& light = settings.lights[i];
            if (!light.castsShadow || light.type == LightType::Directional) continue;
            pointShadowLights[pointShadowCount++] = i;
        }
    }
    device->pointShadowActive = pointShadowCount;

    UploadLights(*device, settings, pointShadowLights, pointShadowCount);

    ShadowUniforms shadow;
    if (settings.shadows.mode != ShadowMode::None) {
        const f32 sceneDepth = ShadowSceneDepth(frame, view);
        ComputeShadowMatrices(settings, view, projection, aspect, sceneDepth, shadow);
        for (u32 i = 0; i < shadow.count; ++i) {
            const i32 resolution = shadow.count == 1
                                       ? static_cast<i32>(settings.shadows.simpleResolution)
                                       : static_cast<i32>(settings.shadows.cascadeResolutions[i]);
            EnsureShadowTarget(device->shadows[i], std::max(resolution, 1));
        }

        for (u32 i = 0; i < shadow.count; ++i) {
            RenderShadowPass(*device, frame, settings, shadow, i, useGpuCulling, stats);
        }
    }

    RenderPointShadowPass(*device, frame, settings, pointShadowLights, pointShadowCount,
                          useGpuCulling, stats);

    // HDR-Ziel einmal vorbereiten: Clear, dann optional den Himmel.
    {
        RenderTarget3d& target = device->hdr;
        glBindFramebuffer(GL_FRAMEBUFFER, target.fbo);
        GetGLState().setViewport(0, 0, target.width, target.height);
        // Clear mit gebundenem Programm vermeiden (Treiber-Neukompilierung).
        Shader::Unbind();
        glClearColor(settings.clearColor.r / 255.0f, settings.clearColor.g / 255.0f,
                     settings.clearColor.b / 255.0f, settings.clearColor.a / 255.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        if (HasBackdrop(settings)) {
            GpuDebugScope backdropScope("Backdrop");
            DrawBackdrop(settings, glm::inverse(viewProjection), cameraPosition, target.width,
                         target.height);
        }
    }

    if (settings.path == RenderPath::Deferred) {
        RenderDeferred(*device, frame, settings, viewProjection, cameraPosition, shadow,
                       useGpuCulling, stats);
    } else {
        RenderForward(*device, frame, settings, viewProjection, cameraPosition, shadow,
                      useGpuCulling, stats);
    }

    stats.instances = frame.instanceMatrices.size();
    u32 activeLights = settings.shadowLight.intensity > 0.0f ? 1u : 0u;
    for (u32 i = 0; i < std::min<u32>(settings.lightCount, 16); ++i) {
        if (settings.lights[i].intensity > 0.0f) ++activeLights;
    }
    stats.lights = activeLights;
    stats.pointShadows = pointShadowCount;
    stats.samples = static_cast<u32>(device->hdr.samples);

    ResolveHdrTarget(*device);
    const u32 hdrColor =
        device->hdr.samples > 1 ? device->hdr.resolve : device->hdr.color;
    if (settings.usePostProcess) {
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(savedDraw));
        GetGLState().setViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
        device->postPipeline.apply(hdrColor, device->hdr.width, device->hdr.height,
                                   settings.postProcess);
    } else {
        RenderTonemap(*device, settings, savedDraw,
                      {viewport[0], viewport[1], viewport[2], viewport[3]}, hdrColor);
    }

    if (timed) {
        device->frameTimer.end();
    }
    f32 frameGpuMs = 0.0f;
    if (device->frameTimer.resolve(frameGpuMs)) {
        stats.gpuTimeMs = frameGpuMs;
    } else {
        stats.gpuTimeMs = device->frameTimer.getLastMilliseconds();
    }

    const GLStateStats stateAfter = GetGLState().getStats();
    stats.stateChanges = stateAfter.stateChanges - stateBefore.stateChanges;
    stats.textureSwitches = device->textureBinds;
    stats.batches = static_cast<u64>(frame.groups.size());
    for (const DrawElementsIndirectCommand& command : frame.commands) {
        if (command.indexCount == 0) continue;
        stats.vertices +=
            static_cast<u64>(command.indexCount) * static_cast<u64>(command.instanceCount);
        stats.triangles += static_cast<u64>(command.indexCount / 3u) *
                           static_cast<u64>(command.instanceCount);
    }

    glBindFramebuffer(GL_READ_FRAMEBUFFER, savedRead);
    ReleaseFrameBuffers(device->buffers);
    return stats;
}

}  // namespace

namespace {

template <typename Fn>
void Collect3d(Fn&& function) {
    if (g_collectingBatch == nullptr) {
        if (!g_warnedNoCollection) {
            SLOGW << "Render3d: draw ohne aktiven Batch3d (BeginBatch3d fehlt)";
            g_warnedNoCollection = true;
        }
        return;
    }
    function();
}

const Mesh& Primitive(const detail::PrimitiveKey& key) {
    return detail::GetPrimitiveMesh(key);
}

void DrawColoredPrimitive(const detail::PrimitiveKey& key, const mat4& transform,
                          const Color color) {
    Collect3d([&] {
        detail::Batch3dAccess::AddColored(*g_collectingBatch, Primitive(key), transform, color,
                                          0.0f, 0.6f);
    });
}

void DrawMaterialPrimitive(const detail::PrimitiveKey& key, const mat4& transform,
                           const Material& material) {
    Collect3d([&] {
        detail::Batch3dAccess::AddMaterial(*g_collectingBatch, Primitive(key), transform,
                                           material);
    });
}

mat4 BoxTransform(const vec3 center, const vec3 size) {
    mat4 transform(1.0f);
    transform = glm::translate(transform, center);
    transform = glm::scale(transform, size);
    return transform;
}

}  // namespace

// ─── Batch3d ────────────────────────────────────────────────────────────────

Batch3d::Batch3d() {
    static u64 nextId = 0u;
    m_id = ++nextId;
}

Batch3d::~Batch3d() = default;

void Batch3d::clear() {
    m_instances.clear();
    m_textMeshes.clear();
    ++m_revision;
}

void Batch3d::addInstance(const Mesh& mesh, const mat4& transform, const Material* material,
                          const AssetId meshId, const AssetId materialId, const u32 group,
                          const RenderContentKind kind) {
    if (material != nullptr) {
        detail::Batch3dAccess::AddMaterial(*this, mesh, transform, *material, meshId, materialId,
                                           group, kind);
        return;
    }
    detail::Batch3dAccess::AddMesh(*this, mesh, transform, meshId, materialId, group, kind);
}

bool Batch3d::setInstanceTransform(const std::size_t index, const mat4& transform) {
    return detail::Batch3dAccess::SetTransform(*this, index, transform);
}

Batch3d& GetDefaultBatch3d() {
    static Batch3d batch;
    return batch;
}

Render3d& GetDefaultRender3d() {
    static Render3d renderer;
    return renderer;
}

Render3d::Render3d(Batch3d* batch) : m_batch(batch) {}

void Render3d::beginFrame(const Render3dSettings& settings) {
    if (m_frameActive) {
        SLOGW << "Render3d::beginFrame: Frame laeuft bereits";
        return;
    }
    if (g_collectingBatch != nullptr) {
        SLOGW << "Render3d::beginFrame: Batch wird noch gesammelt (EndBatch3d fehlt)";
        return;
    }

    m_frameBatches.clear();
    m_frameSettings = settings;
    m_frameActive = true;
}

void Render3d::submitBatch(const Batch3d& batch) {
    if (!m_frameActive) {
        SLOGW << "Render3d::submitBatch: kein aktiver Frame";
        return;
    }
    m_frameBatches.push_back(&batch);
}

void Render3d::endFrame() {
    if (!m_frameActive) {
        SLOGW << "Render3d::endFrame: kein aktiver Frame";
        return;
    }

    if (!m_frameBatches.empty() || HasBackdrop(m_frameSettings)) {
        m_stats = RenderFrame(m_frameBatches, m_frameSettings);
    } else {
        // Ein Frame ohne Batches und ohne Hintergrund zeichnet nichts. Statistik
        // und Draw-Bereiche des vorherigen Frames duerfen nicht als Ergebnis
        // dieses Frames weitergegeben werden.
        m_stats = {};
        if (Render3dDevice* device = DeviceForCurrentContext(); device != nullptr) {
            device->lastDrawRanges.clear();
        }
    }

    m_frameBatches.clear();
    m_frameActive = false;
}

void Render3d::begin(Batch3d* batch, const Render3dSettings& settings) {
    if (m_active || m_frameActive) {
        SLOGW << "Render3d::begin: Rendering laeuft bereits";
        return;
    }
    if (g_collectingBatch != nullptr) {
        SLOGW << "Render3d::begin: Batch wird noch gesammelt (EndBatch3d fehlt)";
        return;
    }

    Batch3d* target = batch;
    if (target == nullptr && m_batch != nullptr) target = m_batch;
    if (target == nullptr) target = &GetDefaultBatch3d();

    beginFrame(settings);
    if (!m_frameActive) return;

    m_activeBatch = target;
    m_active = true;
    submitBatch(*target);
}

void Render3d::end() {
    if (!m_active) {
        SLOGW << "Render3d::end: kein aktives Rendering";
        return;
    }

    endFrame();

    m_activeBatch = nullptr;
    m_active = false;
}

void BeginBatch3d(Batch3d* batch) {
    if (g_collectingBatch != nullptr) EndBatch3d();

    Batch3d* target = batch != nullptr ? batch : &GetDefaultBatch3d();
    target->clear();
    g_collectingBatch = target;
    g_warnedNoCollection = false;
}

void EndBatch3d() {
    if (g_collectingBatch == nullptr) {
        SLOGW << "EndBatch3d: kein aktiver Batch";
        return;
    }
    g_collectingBatch = nullptr;
}

void BeginRender3d(Batch3d* batch, const Render3dSettings& settings) {
    GetDefaultRender3d().begin(batch, settings);
}

void EndRender3d() { GetDefaultRender3d().end(); }

void BeginFrame3d(const Render3dSettings& settings) {
    GetDefaultRender3d().beginFrame(settings);
}

void SubmitBatch3d(const Batch3d& batch) {
    GetDefaultRender3d().submitBatch(batch);
}

void EndFrame3d() { GetDefaultRender3d().endFrame(); }

const Render3dStats& GetLastRender3dStats() { return GetDefaultRender3d().getStats(); }

std::string FormatRender3dStats(const Render3dStats& stats) {
    std::string out;
    out.reserve(160);
    out += "draw=" + std::to_string(stats.drawCalls);
    out += " inst=" + std::to_string(stats.instances);
    out += " vis=" + std::to_string(stats.visible);
    out += " culled=" + std::to_string(stats.culled);
    out += " tex=" + std::to_string(stats.textureSwitches);
    out += " state=" + std::to_string(stats.stateChanges);
    out += " pool=" + std::to_string(stats.geometryPoolRebuilds);
    out += " cache=" + std::to_string(stats.geometryPoolCacheHits);
    out += " meshes=" + std::to_string(stats.geometryPoolMeshes);
    out += " rev=" + std::to_string(stats.geometryPoolRevision);
    out += " append=" + std::to_string(stats.geometryPoolAppends);
    out += " update=" + std::to_string(stats.geometryPoolUpdates);
    out += " rebind=" + std::to_string(stats.geometryPoolRebinds);
    out += " evict=" + std::to_string(stats.geometryPoolEvictions);
    out += " compact=" + std::to_string(stats.geometryPoolCompactions);
    out += " poolBytes=" + std::to_string(stats.geometryPoolBytes);
    out += " instBytes=" + std::to_string(stats.instanceBytes);
    out += " mat=" + std::to_string(stats.materialUploads);
    out += " matRebind=" + std::to_string(stats.materialRebinds);
    out += " mats=" + std::to_string(stats.materialCacheSize);
    out += " upload=" + std::to_string(stats.instanceUploads);
    out += " uploadSkip=" + std::to_string(stats.instanceUploadSkips);
    out += " slotUpload=" + std::to_string(stats.instanceSlotUploads);
    out += " layout=" + std::to_string(stats.batchLayoutRebuilds);
    out += " layoutHit=" + std::to_string(stats.batchLayoutCacheHits);
    out += " frame=" + std::to_string(stats.frameLayoutRebuilds);
    out += " frameHit=" + std::to_string(stats.frameLayoutCacheHits);
    out += " gpu=" + std::to_string(static_cast<i32>(stats.gpuTimeMs)) + "ms";
    return out;
}

std::vector<DrawRangeInfo3d> GetRender3dDrawRanges() {
    Render3dDevice* device = DeviceForCurrentContext();
    if (device == nullptr) return {};
    return device->lastDrawRanges;
}

std::vector<MeshCacheInfo3d> GetRender3dMeshCacheInfo() {
    std::vector<MeshCacheInfo3d> info;

    Render3dDevice* device = DeviceForCurrentContext();
    if (device == nullptr) return info;

    info.reserve(device->pool.meshes.size());
    for (const auto& [mesh, entry] : device->pool.meshes) {
        info.push_back(MeshCacheInfo3d{mesh, static_cast<u32>(entry.vertexCount), entry.indexCount,
                                       entry.baseVertex, entry.revision, entry.bounds,
                                       entry.assetId, entry.lastUse});
    }

    std::ranges::sort(info, [](const MeshCacheInfo3d& a, const MeshCacheInfo3d& b) {
        return std::less<const Mesh*>{}(a.mesh, b.mesh);
    });
    return info;
}

std::vector<MaterialCacheInfo3d> GetRender3dMaterialCacheInfo() {
    std::vector<MaterialCacheInfo3d> info;

    Render3dDevice* device = DeviceForCurrentContext();
    if (device == nullptr) return info;

    info.reserve(device->materials.size());
    for (const auto& [material, gpuPointer] : device->materials) {
        const GpuMaterial3d& gpu = *gpuPointer;

        u32 textureCount = 0;
        const std::array<const Texture2d*, 6> maps{&gpu.albedo, &gpu.metallic, &gpu.roughness,
                                                   &gpu.ao, &gpu.normal, &gpu.emissive};
        for (const Texture2d* map : maps) {
            if (map->isValid()) ++textureCount;
        }

        info.push_back(
            MaterialCacheInfo3d{material, gpu.id, textureCount, device->bindlessActive, gpu.assetId});
    }

    std::ranges::sort(info, [](const MaterialCacheInfo3d& a, const MaterialCacheInfo3d& b) {
        return std::less<const Material*>{}(a.material, b.material);
    });
    return info;
}

// ─── Freie Zeichenfunktionen ────────────────────────────────────────────────

void DrawMesh(const Mesh& mesh, const mat4& transform) {
    Collect3d([&] { detail::Batch3dAccess::AddMesh(*g_collectingBatch, mesh, transform); });
}

void DrawMesh(const Mesh& mesh, const mat4& transform, const Material& material) {
    Collect3d([&] {
        detail::Batch3dAccess::AddMaterial(*g_collectingBatch, mesh, transform, material);
    });
}

namespace {

// Liefert eine deterministische, zur Normalen senkrechte Tangente. Damit ist
// das Font3d-Mesh auch dann korrekt fuer Normal Maps aufgestellt, wenn die
// Normale parallel zur Default-Tangente (1,0,0) liegt.
vec3 OrthogonalTangent(const vec3& normal) noexcept {
    const vec3 up = std::abs(normal.y) < 0.99f ? vec3(0.0f, 1.0f, 0.0f)
                                               : vec3(1.0f, 0.0f, 0.0f);
    const vec3 tangent = glm::cross(normal, up);
    const f32 length = glm::length(tangent);
    return length > 1e-6f ? tangent / length : vec3(1.0f, 0.0f, 0.0f);
}

}  // namespace

Mesh BuildTextMesh(const Font3d& font, const std::string_view text, const f32 size,
                   const f32 depth, const MeshQuality quality) {
    Mesh mesh;
    mesh.setName("Font3d text");

    // Erst zählen, dann exakt reservieren. Ohne das wächst der Puffer beim
    // Zusammensetzen großer Texte mehrfach und kopiert dabei zig Megabyte.
    std::size_t vertexCount = 0;
    std::size_t indexCount = 0;
    for (const u32 codepoint : DecodeUtf8(text)) {
        if (codepoint == '\n' || codepoint == '\r' || codepoint == '\t') continue;
        const GlyphMesh3d& glyph = font.cachedGlyphMesh3d(codepoint, depth, quality);
        vertexCount += glyph.positions.size();
        indexCount += glyph.indices.size();
    }
    mesh.getVertices().reserve(vertexCount);
    mesh.getIndices().reserve(indexCount);

    auto penX = 0.0f;
    auto baseline = 0.0f;
    std::optional<u32> previous;

    const f32 spaceAdvance = font.advance(' ') * size;

    for (const u32 codepoint : DecodeUtf8(text)) {
        if (codepoint == '\n') {
            penX = 0.0f;
            baseline -= font.getLineHeight() * size;
            previous.reset();
            continue;
        }
        if (codepoint == '\r') continue;
        if (codepoint == '\t') {
            penX += spaceAdvance * 4.0f;
            previous.reset();
            continue;
        }

        if (previous.has_value()) penX += font.kerning(*previous, codepoint) * size;

        const GlyphMesh3d& glyph = font.cachedGlyphMesh3d(codepoint, depth, quality);
        if (!glyph.isEmpty()) {
            const u32 base = static_cast<u32>(mesh.getVertices().size());

            for (std::size_t i = 0; i < glyph.positions.size(); ++i) {
                MeshVertex vertex;
                const vec3& position = glyph.positions[i];
                const vec3 normal = i < glyph.normals.size() ? glyph.normals[i]
                                                             : vec3(0.0f, 0.0f, 1.0f);
                vertex.setPosition(vec3(penX + position.x * size, baseline + position.y * size,
                                        position.z * size));
                vertex.setNormal(normal);
                vertex.setTangent(vec4(OrthogonalTangent(normal), 1.0f));
                vertex.setUv(vec2(0.0f));
                mesh.getVertices().push_back(vertex);
            }

            for (const u32 index : glyph.indices) mesh.getIndices().push_back(base + index);
        }

        penX += font.advance(codepoint) * size;
        previous = codepoint;
    }

    return mesh;
}

TextMeshCache3d::~TextMeshCache3d() = default;

TextMeshCache3d::TextMeshCache3d(TextMeshCache3d&&) noexcept = default;
TextMeshCache3d& TextMeshCache3d::operator=(TextMeshCache3d&&) noexcept = default;

const Mesh& TextMeshCache3d::getOrCreate(const Font3d& font, const std::string_view text,
                                         const f32 size, const f32 depth,
                                         const MeshQuality quality) {
    Key key{&font, std::string(text), size, depth, quality};

    auto it = m_meshes.find(key);
    if (it != m_meshes.end()) return *it->second;

    auto mesh = std::make_shared<Mesh>(BuildTextMesh(font, text, size, depth, quality));
    const Mesh* stored = mesh.get();
    m_meshes.emplace(std::move(key), std::move(mesh));
    return *stored;
}

std::shared_ptr<Mesh> TextMeshCache3d::getShared(const Font3d& font, const std::string_view text,
                                                 const f32 size, const f32 depth,
                                                 const MeshQuality quality) {
    Key key{&font, std::string(text), size, depth, quality};

    auto it = m_meshes.find(key);
    if (it != m_meshes.end()) return it->second;

    auto mesh = std::make_shared<Mesh>(BuildTextMesh(font, text, size, depth, quality));
    const std::shared_ptr<Mesh> stored = mesh;
    m_meshes.emplace(std::move(key), std::move(mesh));
    return stored;
}

void TextMeshCache3d::clear() noexcept { m_meshes.clear(); }

std::size_t TextMeshCache3d::size() const noexcept { return m_meshes.size(); }

std::size_t TextMeshCache3d::KeyHash::operator()(const Key& key) const noexcept {
    auto mix = [](std::size_t seed, std::size_t value) {
        seed ^= value + 0x9e3779b9u + (seed << 6u) + (seed >> 2u);
        return seed;
    };

    std::size_t hash = std::hash<const void*>{}(key.font);
    hash = mix(hash, std::hash<std::string>{}(key.text));
    hash = mix(hash, std::hash<f32>{}(key.size));
    hash = mix(hash, std::hash<f32>{}(key.depth));
    hash = mix(hash, static_cast<std::size_t>(key.quality));
    return hash;
}

ShapeMeshCache3d::~ShapeMeshCache3d() = default;

ShapeMeshCache3d::ShapeMeshCache3d(ShapeMeshCache3d&&) noexcept = default;
ShapeMeshCache3d& ShapeMeshCache3d::operator=(ShapeMeshCache3d&&) noexcept = default;

std::shared_ptr<Mesh> ShapeMeshCache3d::getShared(const ShapeDescription& description) {
    const auto it = m_meshes.find(description);
    if (it != m_meshes.end()) return it->second;

    auto mesh = std::make_shared<Mesh>(BuildShapeMesh3d(description));
    const std::shared_ptr<Mesh> stored = mesh;
    m_meshes.emplace(description, std::move(mesh));
    return stored;
}

void ShapeMeshCache3d::clear() noexcept { m_meshes.clear(); }

std::size_t ShapeMeshCache3d::size() const noexcept { return m_meshes.size(); }

std::size_t ShapeMeshCache3d::KeyHash::operator()(const ShapeDescription& description) const noexcept {
    auto mix = [](std::size_t seed, std::size_t value) {
        seed ^= value + 0x9e3779b9u + (seed << 6u) + (seed >> 2u);
        return seed;
    };

    // Die Felder werden einzeln gemischt: Filling-Bytes der Structs haben
    // undefinierten Inhalt.
    const auto bits = [](f32 value) {
        return static_cast<std::size_t>(std::bit_cast<u32>(value));
    };
    const auto mixPoint = [&mix, &bits](std::size_t seed, const vec2& point) {
        seed = mix(seed, bits(point.x));
        return mix(seed, bits(point.y));
    };

    std::size_t hash = static_cast<std::size_t>(description.kind);
    hash = mix(hash, bits(description.rectangle.x));
    hash = mix(hash, bits(description.rectangle.y));
    hash = mix(hash, bits(description.rectangle.width));
    hash = mix(hash, bits(description.rectangle.height));
    hash = mix(hash, bits(description.center.x));
    hash = mix(hash, bits(description.center.y));
    hash = mix(hash, bits(description.radius));
    hash = mix(hash, bits(description.radiusX));
    hash = mix(hash, bits(description.radiusY));
    hash = mix(hash, bits(description.rotationDegrees));
    hash = mix(hash, bits(description.style.width));
    hash = mix(hash, bits(description.style.miterLimit));
    hash = mix(hash, bits(description.style.dashLength));
    hash = mix(hash, bits(description.style.gapLength));
    hash = mix(hash, static_cast<std::size_t>(description.style.cap));
    hash = mix(hash, static_cast<std::size_t>(description.style.join));
    hash = mix(hash, static_cast<std::size_t>(description.style.dashed ? 1u : 0u));
    hash = mix(hash, static_cast<std::size_t>(description.style.antialias ? 1u : 0u));
    hash = mix(hash, static_cast<std::size_t>(description.segments));
    hash = mix(hash, static_cast<std::size_t>(description.catmullRom ? 1u : 0u));
    hash = mix(hash, static_cast<std::size_t>(description.closed ? 1u : 0u));
    hash = mix(hash, static_cast<std::size_t>(description.stroked ? 1u : 0u));

    hash = mix(hash, description.outline.size());
    for (const vec2& point : description.outline) hash = mixPoint(hash, point);

    hash = mix(hash, description.holes.size());
    for (const std::vector<vec2>& hole : description.holes) {
        hash = mix(hash, hole.size());
        for (const vec2& point : hole) hash = mixPoint(hash, point);
    }

    hash = mix(hash, description.tiles.size());
    for (const ShapeTile& tile : description.tiles) {
        hash = mixPoint(hash, vec2(tile.destination.x, tile.destination.y));
        hash = mixPoint(hash, vec2(tile.destination.width, tile.destination.height));
        hash = mixPoint(hash, tile.uvMin);
        hash = mixPoint(hash, tile.uvMax);
        hash = mix(hash, (static_cast<std::size_t>(tile.tint.r) << 24u) |
                             (static_cast<std::size_t>(tile.tint.g) << 16u) |
                             (static_cast<std::size_t>(tile.tint.b) << 8u) |
                             static_cast<std::size_t>(tile.tint.a));
    }

    hash = mix(hash, static_cast<std::size_t>(description.rasterWidth));
    hash = mix(hash, static_cast<std::size_t>(description.rasterHeight));
    hash = mixPoint(hash, description.rasterOrigin);
    hash = mix(hash, bits(description.rasterCellSize));
    hash = mix(hash, description.pixels.size());
    for (const Color& color : description.pixels) {
        hash = mix(hash, (static_cast<std::size_t>(color.r) << 24u) |
                             (static_cast<std::size_t>(color.g) << 16u) |
                             (static_cast<std::size_t>(color.b) << 8u) |
                             static_cast<std::size_t>(color.a));
    }

    return hash;
}

namespace {

void DrawTextMesh(const Font3d& font, const std::string_view text, const mat4& transform,
                  const f32 size, const f32 depth, const Color color, const Material* material,
                  const MeshQuality quality) {
    if (!font.isValid() || size <= 0.0f || depth <= 0.0f) return;

    Collect3d([&] {
        Mesh mesh = BuildTextMesh(font, text, size, depth, quality);
        if (mesh.getIndices().empty()) return;

        const Mesh* stored =
            detail::Batch3dAccess::AddTextMesh(*g_collectingBatch, std::move(mesh));

        if (material != nullptr) {
            detail::Batch3dAccess::AddMaterial(*g_collectingBatch, *stored, transform, *material);
        } else {
            detail::Batch3dAccess::AddColored(*g_collectingBatch, *stored, transform, color, 0.0f,
                                              0.6f);
        }
    });
}

}  // namespace

const Mesh& GetPrimitiveMesh3d(const PrimitiveKind3d kind, const u32 arg0, const u32 arg1,
                               const u32 arg2, const u32 arg3) {
    detail::PrimitiveKey key;
    switch (kind) {
        case PrimitiveKind3d::Plane:
            key.type = detail::PrimitiveType::Plane;
            break;
        case PrimitiveKind3d::Cube:
            key.type = detail::PrimitiveType::Cube;
            break;
        case PrimitiveKind3d::Tetrahedron:
            key.type = detail::PrimitiveType::Tetrahedron;
            break;
        case PrimitiveKind3d::Pyramid:
            key.type = detail::PrimitiveType::Pyramid;
            break;
        case PrimitiveKind3d::Sphere:
            key.type = detail::PrimitiveType::Sphere;
            key.a = arg0 != 0u ? arg0 : 32u;
            key.b = arg1 != 0u ? arg1 : 16u;
            break;
        case PrimitiveKind3d::Cone:
            key.type = detail::PrimitiveType::Cone;
            key.a = arg0 != 0u ? arg0 : 32u;
            break;
        case PrimitiveKind3d::Cylinder:
            key.type = detail::PrimitiveType::Cylinder;
            key.a = arg0 != 0u ? arg0 : 32u;
            break;
        case PrimitiveKind3d::Torus:
            key.type = detail::PrimitiveType::Torus;
            key.a = arg0 != 0u ? arg0 : 32u;
            key.b = arg1 != 0u ? arg1 : 12u;
            break;
        case PrimitiveKind3d::Knot:
            key.type = detail::PrimitiveType::Knot;
            key.a = arg0 != 0u ? arg0 : 128u;
            key.b = arg1 != 0u ? arg1 : 16u;
            key.c = arg2 != 0u ? arg2 : 2u;
            key.d = arg3 != 0u ? arg3 : 3u;
            break;
    }

    return detail::GetPrimitiveMesh(key);
}

void DrawPlane(const mat4& transform, const Color color) {
    DrawColoredPrimitive({detail::PrimitiveType::Plane}, transform, color);
}

void DrawPlane(const mat4& transform, const Material& material) {
    DrawMaterialPrimitive({detail::PrimitiveType::Plane}, transform, material);
}

void DrawPlane(const vec3 center, const vec2 size, const Color color) {
    DrawColoredPrimitive({detail::PrimitiveType::Plane},
                         BoxTransform(center, vec3(size.x, 1.0f, size.y)), color);
}

void DrawPlane(const vec3 center, const vec2 size, const Material& material) {
    DrawMaterialPrimitive({detail::PrimitiveType::Plane},
                          BoxTransform(center, vec3(size.x, 1.0f, size.y)), material);
}

void DrawCube(const mat4& transform, const Color color) {
    DrawColoredPrimitive({detail::PrimitiveType::Cube}, transform, color);
}

void DrawCube(const mat4& transform, const Material& material) {
    DrawMaterialPrimitive({detail::PrimitiveType::Cube}, transform, material);
}

void DrawBox(const vec3 center, const vec3 size, const Color color) {
    DrawColoredPrimitive({detail::PrimitiveType::Cube}, BoxTransform(center, size), color);
}

void DrawBox(const vec3 center, const vec3 size, const Material& material) {
    DrawMaterialPrimitive({detail::PrimitiveType::Cube}, BoxTransform(center, size), material);
}

void DrawTetrahedron(const mat4& transform, const Color color) {
    DrawColoredPrimitive({detail::PrimitiveType::Tetrahedron}, transform, color);
}

void DrawTetrahedron(const mat4& transform, const Material& material) {
    DrawMaterialPrimitive({detail::PrimitiveType::Tetrahedron}, transform, material);
}

void DrawSphere(const mat4& transform, const Color color, const u32 segments, const u32 rings) {
    DrawColoredPrimitive({detail::PrimitiveType::Sphere, segments, rings}, transform, color);
}

void DrawSphere(const mat4& transform, const Material& material, const u32 segments,
                const u32 rings) {
    DrawMaterialPrimitive({detail::PrimitiveType::Sphere, segments, rings}, transform, material);
}

void DrawCone(const mat4& transform, const Color color, const u32 segments) {
    DrawColoredPrimitive({detail::PrimitiveType::Cone, segments}, transform, color);
}

void DrawCone(const mat4& transform, const Material& material, const u32 segments) {
    DrawMaterialPrimitive({detail::PrimitiveType::Cone, segments}, transform, material);
}

void DrawCylinder(const mat4& transform, const Color color, const u32 segments) {
    DrawColoredPrimitive({detail::PrimitiveType::Cylinder, segments}, transform, color);
}

void DrawCylinder(const mat4& transform, const Material& material, const u32 segments) {
    DrawMaterialPrimitive({detail::PrimitiveType::Cylinder, segments}, transform, material);
}

void DrawPyramid(const mat4& transform, const Color color) {
    DrawColoredPrimitive({detail::PrimitiveType::Pyramid}, transform, color);
}

void DrawPyramid(const mat4& transform, const Material& material) {
    DrawMaterialPrimitive({detail::PrimitiveType::Pyramid}, transform, material);
}

void DrawTorus(const mat4& transform, const Color color, const u32 majorSegments,
               const u32 minorSegments) {
    DrawColoredPrimitive({detail::PrimitiveType::Torus, majorSegments, minorSegments}, transform,
                         color);
}

void DrawTorus(const mat4& transform, const Material& material, const u32 majorSegments,
               const u32 minorSegments) {
    DrawMaterialPrimitive({detail::PrimitiveType::Torus, majorSegments, minorSegments}, transform,
                          material);
}

void DrawKnot(const mat4& transform, const Color color, const u32 segments,
              const u32 tubeSegments, const u32 p, const u32 q) {
    DrawColoredPrimitive({detail::PrimitiveType::Knot, segments, tubeSegments, p, q}, transform,
                         color);
}

void DrawKnot(const mat4& transform, const Material& material, const u32 segments,
              const u32 tubeSegments, const u32 p, const u32 q) {
    DrawMaterialPrimitive({detail::PrimitiveType::Knot, segments, tubeSegments, p, q}, transform,
                          material);
}

void DrawText(const Font3d& font, const std::string_view text, const vec3 position,
              const f32 size, const f32 depth, const Color color, const MeshQuality quality) {
    DrawText(font, text, glm::translate(mat4(1.0f), position), size, depth, color, quality);
}

void DrawText(const Font3d& font, const std::string_view text, const mat4& transform,
              const f32 size, const f32 depth, const Color color, const MeshQuality quality) {
    DrawTextMesh(font, text, transform, size, depth, color, nullptr, quality);
}

void DrawText(const Font3d& font, const std::string_view text, const vec3 position,
              const f32 size, const f32 depth, const Material& material,
              const MeshQuality quality) {
    DrawText(font, text, glm::translate(mat4(1.0f), position), size, depth, material, quality);
}

void DrawText(const Font3d& font, const std::string_view text, const mat4& transform,
              const f32 size, const f32 depth, const Material& material,
              const MeshQuality quality) {
    DrawTextMesh(font, text, transform, size, depth, WHITE, &material, quality);
}

}  // namespace sgl
