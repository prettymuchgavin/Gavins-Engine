#include "ps1_renderer.hpp"
#include "motion.hpp"
#include "raymath.h"
#include "rlgl.h"
#include <algorithm>
#include <cmath>
#include <vector>

static const char* PS1_VERT_SHADER = R"(
#version 330
in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
uniform float uJitter;

out vec2 fragTexCoord;
out vec4 fragColor;
out float vLight;
out float vDist;

void main() {
    vec4 clipPos = mvp * vec4(vertexPosition, 1.0);
    if (uJitter > 0.001 && clipPos.w > 0.0001) {
        vec2 grid = vec2(160.0, 120.0) / max(uJitter, 0.25);
        vec2 snapped = floor((clipPos.xy / clipPos.w) * grid + 0.5) / grid;
        clipPos.xy = snapped * clipPos.w;
    }

    vec3 worldNormal = normalize((matNormal * vec4(vertexNormal, 0.0)).xyz);
    vec3 sunDir = normalize(vec3(0.45, 0.85, 0.35));
    float diff = max(dot(worldNormal, sunDir), 0.0);
    vLight = 0.42 + 0.58 * diff;
    vDist = clipPos.w;

    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    gl_Position = clipPos;
}
)";

static const char* PS1_FRAG_SHADER = R"(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
in float vLight;
in float vDist;

uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec3 uFogColor;
uniform float uFogStart;
uniform float uFogEnd;

out vec4 finalColor;

void main() {
    vec4 texel = texture(texture0, fragTexCoord);
    vec3 lit = texel.rgb * colDiffuse.rgb * fragColor.rgb * vLight;
    float fogFactor = clamp((vDist - uFogStart) / max(uFogEnd - uFogStart, 0.001), 0.0, 1.0);
    vec3 col = mix(lit, uFogColor, fogFactor);
    finalColor = vec4(col, texel.a * colDiffuse.a * fragColor.a);
}
)";

static void AddTri(std::vector<float>& pos, std::vector<float>& uvs, std::vector<float>& nrm,
                   Vector3 a, Vector3 b, Vector3 c,
                   Vector2 ua, Vector2 ub, Vector2 uc) {
    Vector3 ab = Vector3Subtract(b, a);
    Vector3 ac = Vector3Subtract(c, a);
    Vector3 n = Vector3Normalize(Vector3CrossProduct(ab, ac));
    Vector3 verts[3] = {a, b, c};
    Vector2 coords[3] = {ua, ub, uc};
    for (int i = 0; i < 3; ++i) {
        pos.push_back(verts[i].x);
        pos.push_back(verts[i].y);
        pos.push_back(verts[i].z);
        uvs.push_back(coords[i].x);
        uvs.push_back(coords[i].y);
        nrm.push_back(n.x);
        nrm.push_back(n.y);
        nrm.push_back(n.z);
    }
}

static Mesh FinalizeMesh(const std::vector<float>& pos, const std::vector<float>& uvs, const std::vector<float>& nrm) {
    Mesh m{};
    m.vertexCount = static_cast<int>(pos.size() / 3);
    m.triangleCount = m.vertexCount / 3;
    m.vertices = static_cast<float*>(MemAlloc(pos.size() * sizeof(float)));
    m.texcoords = static_cast<float*>(MemAlloc(uvs.size() * sizeof(float)));
    m.normals = static_cast<float*>(MemAlloc(nrm.size() * sizeof(float)));
    std::copy(pos.begin(), pos.end(), m.vertices);
    std::copy(uvs.begin(), uvs.end(), m.texcoords);
    std::copy(nrm.begin(), nrm.end(), m.normals);
    UploadMesh(&m, false);
    return m;
}

Mesh PS1Renderer::BuildBoxMesh() {
    return GenMeshCube(1.0f, 1.0f, 1.0f);
}

Mesh PS1Renderer::BuildWedgeMesh() {
    std::vector<float> pos, uvs, nrm;
    // Unit wedge: [-0.5, 0.5]^3 sloping down from back (-Z) to front (+Z)
    Vector3 b0{-0.5f, -0.5f, -0.5f}, b1{0.5f, -0.5f, -0.5f}, b2{0.5f, -0.5f, 0.5f}, b3{-0.5f, -0.5f, 0.5f};
    Vector3 t0{-0.5f,  0.5f, -0.5f}, t1{0.5f,  0.5f, -0.5f};
    Vector2 u00{0,0}, u10{1,0}, u11{1,1}, u01{0,1};

    // Bottom
    AddTri(pos, uvs, nrm, b0, b1, b2, u00, u10, u11);
    AddTri(pos, uvs, nrm, b0, b2, b3, u00, u11, u01);
    // Back (-Z)
    AddTri(pos, uvs, nrm, b1, b0, t0, u00, u10, u11);
    AddTri(pos, uvs, nrm, b1, t0, t1, u00, u11, u01);
    // Slope (top-front)
    AddTri(pos, uvs, nrm, t0, b3, b2, u00, u01, u11);
    AddTri(pos, uvs, nrm, t0, b2, t1, u00, u11, u10);
    // Left (-X)
    AddTri(pos, uvs, nrm, b0, b3, t0, u00, u10, u01);
    // Right (+X)
    AddTri(pos, uvs, nrm, b2, b1, t1, u00, u10, u11);

    return FinalizeMesh(pos, uvs, nrm);
}

Mesh PS1Renderer::BuildCylinderMesh(int slices) {
    std::vector<float> pos, uvs, nrm;
    float r = 0.5f;
    float y0 = -0.5f, y1 = 0.5f;
    Vector3 topC{0, y1, 0}, botC{0, y0, 0};
    for (int i = 0; i < slices; ++i) {
        float a0 = (static_cast<float>(i) / slices) * 2.0f * PI;
        float a1 = (static_cast<float>(i + 1) / slices) * 2.0f * PI;
        float u0 = static_cast<float>(i) / slices;
        float u1 = static_cast<float>(i + 1) / slices;

        Vector3 p00{r * cosf(a0), y0, r * sinf(a0)};
        Vector3 p10{r * cosf(a1), y0, r * sinf(a1)};
        Vector3 p01{r * cosf(a0), y1, r * sinf(a0)};
        Vector3 p11{r * cosf(a1), y1, r * sinf(a1)};

        // Side
        AddTri(pos, uvs, nrm, p00, p01, p11, {u0, 1}, {u0, 0}, {u1, 0});
        AddTri(pos, uvs, nrm, p00, p11, p10, {u0, 1}, {u1, 0}, {u1, 1});
        // Top cap
        AddTri(pos, uvs, nrm, topC, p11, p01, {0.5f, 0.5f}, {1, 0}, {0, 0});
        // Bottom cap
        AddTri(pos, uvs, nrm, botC, p00, p10, {0.5f, 0.5f}, {0, 1}, {1, 1});
    }
    return FinalizeMesh(pos, uvs, nrm);
}

Mesh PS1Renderer::BuildPyramidMesh() {
    std::vector<float> pos, uvs, nrm;
    Vector3 apex{0.0f, 0.5f, 0.0f};
    Vector3 b0{-0.5f, -0.5f, -0.5f}, b1{0.5f, -0.5f, -0.5f}, b2{0.5f, -0.5f, 0.5f}, b3{-0.5f, -0.5f, 0.5f};
    Vector2 u00{0,0}, u10{1,0}, u11{1,1}, u01{0,1}, ut{0.5f, 0};

    // Base
    AddTri(pos, uvs, nrm, b0, b1, b2, u00, u10, u11);
    AddTri(pos, uvs, nrm, b0, b2, b3, u00, u11, u01);
    // 4 sides
    AddTri(pos, uvs, nrm, b1, b0, apex, u01, u11, ut);
    AddTri(pos, uvs, nrm, b2, b1, apex, u01, u11, ut);
    AddTri(pos, uvs, nrm, b3, b2, apex, u01, u11, ut);
    AddTri(pos, uvs, nrm, b0, b3, apex, u01, u11, ut);

    return FinalizeMesh(pos, uvs, nrm);
}

void PS1Renderer::Init() {
    target_ = LoadRenderTexture(RENDER_W, RENDER_H);
    SetTextureFilter(target_.texture, TEXTURE_FILTER_POINT);

    shader_ = LoadShaderFromMemory(PS1_VERT_SHADER, PS1_FRAG_SHADER);
    locJitter_ = GetShaderLocation(shader_, "uJitter");
    locFogColor_ = GetShaderLocation(shader_, "uFogColor");
    locFogStart_ = GetShaderLocation(shader_, "uFogStart");
    locFogEnd_ = GetShaderLocation(shader_, "uFogEnd");

    meshBox_ = BuildBoxMesh();
    meshWedge_ = BuildWedgeMesh();
    meshCylinder_ = BuildCylinderMesh(10);
    meshPyramid_ = BuildPyramidMesh();

    {
        std::vector<float> pos, uvs, nrm;
        Vector3 a{-0.5f, -0.5f, 0}, b{0.5f, -0.5f, 0}, c{0.5f, 0.5f, 0}, d{-0.5f, 0.5f, 0};
        AddTri(pos, uvs, nrm, a, b, c, {0, 1}, {1, 1}, {1, 0});
        AddTri(pos, uvs, nrm, a, c, d, {0, 1}, {1, 0}, {0, 0});
        meshQuad_ = FinalizeMesh(pos, uvs, nrm);
    }

    Image img = GenImageColor(1, 1, WHITE);
    whiteTex_ = LoadTextureFromImage(img);
    UnloadImage(img);
    SetTextureFilter(whiteTex_, TEXTURE_FILTER_POINT);

    mat_ = LoadMaterialDefault();
    mat_.shader = shader_;
    mat_.maps[MATERIAL_MAP_DIFFUSE].texture = whiteTex_;
}

void PS1Renderer::Shutdown() {
    for (auto& kv : modelTextures_) {
        UnloadTexture(kv.second);
    }
    modelTextures_.clear();
    UnloadTexture(whiteTex_);
    UnloadMesh(meshBox_);
    UnloadMesh(meshWedge_);
    UnloadMesh(meshCylinder_);
    UnloadMesh(meshPyramid_);
    UnloadMesh(meshQuad_);
    UnloadShader(shader_);
    UnloadRenderTexture(target_);
}

void PS1Renderer::BeginFrame(const float fogColor[3], float fogStart, float fogEnd, float jitterAmount) {
    SetShaderValue(shader_, locJitter_, &jitterAmount, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locFogColor_, fogColor, SHADER_UNIFORM_VEC3);
    SetShaderValue(shader_, locFogStart_, &fogStart, SHADER_UNIFORM_FLOAT);
    SetShaderValue(shader_, locFogEnd_, &fogEnd, SHADER_UNIFORM_FLOAT);

    BeginTextureMode(target_);
    ClearBackground(Color{
        static_cast<unsigned char>(fogColor[0] * 255.0f),
        static_cast<unsigned char>(fogColor[1] * 255.0f),
        static_cast<unsigned char>(fogColor[2] * 255.0f),
        255
    });
}

void PS1Renderer::EndFrame() {
    EndTextureMode();
}

const Mesh& PS1Renderer::GetPrimitiveMesh(PrimitiveType type) const {
    switch (type) {
        case PrimitiveType::Box: return meshBox_;
        case PrimitiveType::Wedge: return meshWedge_;
        case PrimitiveType::Cylinder: return meshCylinder_;
        case PrimitiveType::Pyramid: return meshPyramid_;
    }
    return meshBox_;
}

void PS1Renderer::InvalidateModelTexture(const std::string& modelName) {
    auto it = modelTextures_.find(modelName);
    if (it != modelTextures_.end()) {
        UnloadTexture(it->second);
        modelTextures_.erase(it);
    }
}

Texture2D PS1Renderer::GetOrCreateModelTexture(const ModelDef& model) {
    if (!model.useTexture || model.pixels.size() != 16 * 16 * 4) {
        return whiteTex_;
    }
    auto it = modelTextures_.find(model.name);
    if (it != modelTextures_.end()) {
        return it->second;
    }
    Image img{};
    img.data = const_cast<uint8_t*>(model.pixels.data());
    img.width = 16;
    img.height = 16;
    img.mipmaps = 1;
    img.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;
    Texture2D tex = LoadTextureFromImage(img);
    SetTextureFilter(tex, TEXTURE_FILTER_POINT);
    modelTextures_[model.name] = tex;
    return tex;
}

static Matrix MakeTransformMatrix(const float pos[3], const float rotDeg[3], const float scale[3]) {
    Matrix s = MatrixScale(scale[0], scale[1], scale[2]);
    Matrix r = MatrixRotateXYZ({
        rotDeg[0] * DEG2RAD,
        rotDeg[1] * DEG2RAD,
        rotDeg[2] * DEG2RAD
    });
    Matrix t = MatrixTranslate(pos[0], pos[1], pos[2]);
    return MatrixMultiply(MatrixMultiply(s, r), t);
}

RayCollision PS1Renderer::PickModel(Ray ray, const ModelDef& model, const SceneObject& object) const {
    Matrix parent = MakeTransformMatrix(object.pos, object.rot, object.scale);
    RayCollision nearest{};
    for (const auto& part : model.primitives) {
        Matrix local = MakeTransformMatrix(part.pos, part.rot, part.scale);
        auto hit = GetRayCollisionMesh(ray, GetPrimitiveMesh(part.type), MatrixMultiply(local, parent));
        if (hit.hit && (!nearest.hit || hit.distance < nearest.distance)) nearest = hit;
    }
    return nearest;
}

void PS1Renderer::DrawModelDef(const ModelDef& model, Vector3 pos, Vector3 rotDeg, Vector3 scale,
                               const MotionClip* clip,float frame) {
    float pArr[3] = {pos.x, pos.y, pos.z};
    float rArr[3] = {rotDeg.x, rotDeg.y, rotDeg.z};
    float sArr[3] = {scale.x, scale.y, scale.z};
    Matrix objMat = MakeTransformMatrix(pArr, rArr, sArr);

    mat_.maps[MATERIAL_MAP_DIFFUSE].texture = GetOrCreateModelTexture(model);

    for (size_t i=0;i<model.primitives.size();++i) {
        const auto& prim=model.primitives[i];
        Matrix primMat;
        if (clip) {
            auto posed=prim;
            motion::Apply(posed,motion::Sample(*clip,i,frame));
            primMat=MakeTransformMatrix(posed.pos,posed.rot,posed.scale);
        } else primMat = MakeTransformMatrix(prim.pos, prim.rot, prim.scale);
        Matrix worldMat = MatrixMultiply(primMat, objMat);
        mat_.maps[MATERIAL_MAP_DIFFUSE].color = Color{prim.color[0], prim.color[1], prim.color[2], prim.color[3]};
        DrawMesh(GetPrimitiveMesh(prim.type), mat_, worldMat);
    }
}

void PS1Renderer::DrawBillboard(const Camera3D& cam, const ModelDef* model, Vector3 pos, float size, Color tint) {
    Vector3 toCam = Vector3Subtract(cam.position, pos);
    float len = Vector3Length(toCam);
    if (len < 1e-4f) return;
    Vector3 fwd = Vector3Scale(toCam, 1.0f / len);
    Vector3 right = Vector3Normalize(Vector3CrossProduct(cam.up, fwd));
    if (Vector3Length(right) < 1e-4f) right = {1, 0, 0};
    Vector3 up = Vector3CrossProduct(fwd, right);

    Matrix m = MatrixIdentity();
    m.m0 = right.x * size; m.m1 = right.y * size; m.m2 = right.z * size;
    m.m4 = up.x * size;    m.m5 = up.y * size;    m.m6 = up.z * size;
    m.m8 = fwd.x * size;   m.m9 = fwd.y * size;   m.m10 = fwd.z * size;
    m.m12 = pos.x;         m.m13 = pos.y;         m.m14 = pos.z;

    mat_.maps[MATERIAL_MAP_DIFFUSE].texture = model ? GetOrCreateModelTexture(*model) : whiteTex_;
    mat_.maps[MATERIAL_MAP_DIFFUSE].color = tint;
    DrawMesh(meshQuad_, mat_, m);
}

AABB PS1Renderer::ComputeModelLocalAABB(const ModelDef& model) {
    if (model.primitives.empty()) {
        return {{-0.5f, -0.5f, -0.5f}, {0.5f, 0.5f, 0.5f}};
    }
    Vector3 mn{1e9f, 1e9f, 1e9f};
    Vector3 mx{-1e9f, -1e9f, -1e9f};
    for (const auto& prim : model.primitives) {
        Matrix m = MakeTransformMatrix(prim.pos, prim.rot, prim.scale);
        for (int ix = 0; ix < 2; ++ix) {
            for (int iy = 0; iy < 2; ++iy) {
                for (int iz = 0; iz < 2; ++iz) {
                    Vector3 corner{ix ? 0.5f : -0.5f, iy ? 0.5f : -0.5f, iz ? 0.5f : -0.5f};
                    Vector3 w = Vector3Transform(corner, m);
                    mn.x = std::min(mn.x, w.x); mn.y = std::min(mn.y, w.y); mn.z = std::min(mn.z, w.z);
                    mx.x = std::max(mx.x, w.x); mx.y = std::max(mx.y, w.y); mx.z = std::max(mx.z, w.z);
                }
            }
        }
    }
    return {mn, mx};
}
