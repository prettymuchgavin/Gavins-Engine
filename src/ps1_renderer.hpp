#pragma once
#include "cartridge.hpp"
#include "raylib.h"
#include <string>
#include <unordered_map>

struct AABB {
    Vector3 min;
    Vector3 max;
};

class PS1Renderer {
public:
    static constexpr int RENDER_W = 320;
    static constexpr int RENDER_H = 240;

    void Init();
    void Shutdown();

    void BeginFrame(const float fogColor[3], float fogStart, float fogEnd, float jitterAmount);
    void DrawModelDef(const ModelDef& model, Vector3 pos, Vector3 rotDeg, Vector3 scale,
                      const MotionClip* clip=nullptr,float frame=0);
    void DrawBillboard(const Camera3D& cam, const ModelDef* model, Vector3 pos, float size, Color tint);
    void EndFrame();

    RenderTexture2D GetTarget() const { return target_; }

    // Texture cache management for 16x16 model textures
    void InvalidateModelTexture(const std::string& modelName);
    static AABB ComputeModelLocalAABB(const ModelDef& model);
    RayCollision PickModel(Ray ray, const ModelDef& model, const SceneObject& object) const;

private:
    RenderTexture2D target_{};
    Shader shader_{};
    int locJitter_ = -1;
    int locFogColor_ = -1;
    int locFogStart_ = -1;
    int locFogEnd_ = -1;

    Mesh meshBox_{};
    Mesh meshWedge_{};
    Mesh meshCylinder_{};
    Mesh meshPyramid_{};
    Mesh meshQuad_{};
    Material mat_{};
    Texture2D whiteTex_{};

    std::unordered_map<std::string, Texture2D> modelTextures_;

    Mesh BuildBoxMesh();
    Mesh BuildWedgeMesh();
    Mesh BuildCylinderMesh(int slices = 10);
    Mesh BuildPyramidMesh();
    const Mesh& GetPrimitiveMesh(PrimitiveType type) const;
    Texture2D GetOrCreateModelTexture(const ModelDef& model);
};
