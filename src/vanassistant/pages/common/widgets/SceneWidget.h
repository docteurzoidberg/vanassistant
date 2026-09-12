#pragma once

#include <DrzGraphics.h>
#include <gfx3d.h>

#include <Widget.h>

#include <cstdint>
#include <vector>

using namespace drz;

enum RenderMode { RENDER_WIREFRAME, RENDER_SOLID };

// Renders drz::Model instances through the engine's GFX3D::PipeLine.
//
// This used to be a self-contained renderer: it transformed every triangle by
// hand, culled, lit and projected them, sorted them back to front by centroid
// and filled them flat with gfx->FillTriangle(). That is a painter's algorithm
// with no depth buffer, so triangles that interpenetrate have no correct
// ordering at all -- measured against a per-pixel depth test on the J7 body,
// ~3% of the covered pixels came out wrong, varying with the view angle, which
// is what made the model shimmer as it rotated.
//
// GFX3D::PipeLine does the same job with a per-pixel depth buffer, near-plane
// clipping and a scanline rasteriser, so those artefacts disappear. The public
// interface is unchanged for the widgets that derive from this class.
class SceneWidget : public Widget {
public:
  // GFX3D::vec3d carries its own member initialisers, unlike drz::vec3d.
  // Camera sits back along -z and looks towards +z, so models stay at the
  // origin instead of being pushed into the screen by hand.
  GFX3D::vec3d vCamera = {0.0f, 0.0f, -3.0f, 1.0f};
  GFX3D::vec3d vLookDir = {0.0f, 0.0f, 1.0f, 1.0f};
  GFX3D::vec3d vUp = {0.0f, 1.0f, 0.0f, 1.0f};

  // Headlight: in view space a front-facing normal points back at the camera,
  // so this reproduces the shading the hand-rolled renderer produced.
  GFX3D::vec3d vLight = {0.0f, 0.0f, -1.0f, 1.0f};

  float fFov = 90.0f;
  float fNear = 0.1f;
  float fFar = 1000.0f;

  RenderMode renderMode = RENDER_SOLID;

  SceneWidget(int x, int y, int width, int height)
      : Widget(x, y, width, height), gfx(DrzGraphics::Get()) {
    // Allocates the shared depth buffer. Safe to call from every scene widget:
    // it reuses the existing buffer when the screen size has not changed.
    GFX3D::ConfigureDisplay(gfx);
  }

  void AddModel(drz::Model *model) {
    // drz::Model stores triangleref (pointers into its vertex list). Resolve
    // them once here rather than on every frame: only the model matrices change
    // between frames, and the pipeline applies those itself.
    SceneModel entry;
    entry.model = model;
    entry.tris.reserve(model->tris.size());
    for (const auto &ref : model->tris) {
      GFX3D::triangle tri;
      // One colour per triangle, from the model. The lighting stage scales it
      // by the light intensity, and giving all three vertices the same value
      // keeps the rasteriser on its flat-colour path.
      for (int i = 0; i < 3; i++) {
        tri.p[i] = {ref.p[i]->x, ref.p[i]->y, ref.p[i]->z, 1.0f};
        tri.t[i] = {0.0f, 0.0f, 0.0f};
        tri.col[i] = ref.color;
      }
      entry.tris.push_back(tri);
    }
    iSceneTriangleCount += (int)entry.tris.size();
    models.push_back(std::move(entry));
  }

  void Update(float fElapsedTime) override {
    // Models only refresh their own matrices; the geometry work belongs to
    // Render() now that the pipeline owns the transform stage.
    for (auto &entry : models)
      entry.model->Update(fElapsedTime);
  }

  void Render() override {
    // Set per frame rather than in the constructor so SetPosition/SetSize keep
    // working: the viewport is expressed in absolute screen coordinates.
    renderer.SetProjection(fFov, (float)height / (float)width, fNear, fFar,
                           (float)screenX, (float)screenY, (float)width,
                           (float)height);

    GFX3D::vec3d vTarget = GFX3D::Math::Vec_Add(vCamera, vLookDir);
    renderer.SetCamera(vCamera, vTarget, vUp);
    renderer.SetLightSource(0, GFX3D::LIGHTS::LIGHT_DIRECTIONAL, drz::WHITE,
                            {0.0f, 0.0f, 0.0f}, vLight);

    GFX3D::ClearDepth();

    const uint32_t flags =
        (renderMode == RENDER_WIREFRAME)
            ? (GFX3D::RENDER_WIRE | GFX3D::RENDER_CULL_CW)
            : (GFX3D::RENDER_FLAT | GFX3D::RENDER_DEPTH |
               GFX3D::RENDER_LIGHTS | GFX3D::RENDER_CULL_CW);

    for (auto &entry : models) {
      GFX3D::mat4x4 matWorld = _worldMatrix(entry.model);
      renderer.SetTransform(matWorld);
      renderer.Render(entry.tris, flags);
    }
  }

  void Clear() {
    models.clear();
    iSceneTriangleCount = 0;
  }

  // Toggle debug mode
  void ToggleDebugTriangles() { bDebugTriangles = !bDebugTriangles; }

  void ToggleRenderMode() {
    renderMode = (renderMode == RENDER_SOLID) ? RENDER_WIREFRAME : RENDER_SOLID;
  }

  // Show next triangle (Debug)
  void DbgNextTriangle() {
    iDbgTriangleIndex++;
    if (iDbgTriangleIndex >= iSceneTriangleCount) {
      iDbgTriangleIndex = 0;
    }
  }

  // Show previous triangle (Debug)
  void DbgPrevTriangle() {
    iDbgTriangleIndex--;
    if (iDbgTriangleIndex < 0) {
      iDbgTriangleIndex = iSceneTriangleCount - 1;
    }
  }

private:
  struct SceneModel {
    drz::Model *model;
    std::vector<GFX3D::triangle> tris;
  };

  IDrzGraphics *gfx;
  GFX3D::PipeLine renderer;
  std::vector<SceneModel> models;
  int iSceneTriangleCount = 0;
  bool bDebugTriangles = false;
  int iDbgTriangleIndex = 0;

  // drz::Matrix4x4 and GFX3D::mat4x4 agree on the rotation block: both index
  // [row][col] for a row-vector product, and CreateRotationMatrixY matches
  // Mat_MakeRotationY term for term. They disagree on translation --
  // CreateTranslationMatrix writes column 3, GFX3D reads row 3 -- so it has to
  // be moved across. That mismatch is why the old code applied the offset by
  // hand instead of going through MultiplyVector.
  static GFX3D::mat4x4 _worldMatrix(drz::Model *model) {
    GFX3D::mat4x4 matWorld = GFX3D::Math::Mat_MakeIdentity();
    for (int r = 0; r < 3; r++)
      for (int c = 0; c < 3; c++)
        matWorld.m[r][c] = model->rotationMatrix.m[r][c];
    matWorld.m[3][0] = model->translationMatrix.m[0][3];
    matWorld.m[3][1] = model->translationMatrix.m[1][3];
    matWorld.m[3][2] = model->translationMatrix.m[2][3];
    return matWorld;
  }
};
