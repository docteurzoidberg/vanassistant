#include "SceneWidget.h"
#include "DrzGraphics.h"
#include "gfx3d.h"

#include <iostream>

SceneWidget::SceneWidget(int x, int y, int width, int height)
    : Widget(x, y, width, height) {}

void SceneWidget::Load() {

  drz::GFX3D::ConfigureDisplay(gfx);
  renderer.SetProjection(
      90.0f, (float)gfx->GetScreenHeight() / (float)gfx->GetScreenWidth(), 0.1f,
      1000.0f, 0.0f, 0.0f, gfx->GetScreenWidth(), gfx->GetScreenHeight());

  // count triangles
  iSceneTriangleCount = 0;
  for (auto &model : models) {
    iSceneTriangleCount += model->tris.size();
  }
  std::cout << "SceneWidget::Loaded - Total triangles: " << iSceneTriangleCount
            << std::endl;
}

void SceneWidget::Update(float fElapsedTime) {
  // Update logic for the scene widget
  for (auto &model : models) {
    model->Update(fElapsedTime);
  }

  // Start of 3D Stuff
  // drz::GFX3D::mat4x4 matRotateY =
  // drz::GFX3D::Math::Mat_MakeRotationY(fTheta);

  // matTrans = drz::GFX3D::Math::Mat_MakeTranslation(0.0f, 0.0f, 0.0f); //no
  // need translating for now

  matWorld = drz::GFX3D::Math::Mat_MakeIdentity(); // Form World Matrix
  // matWorld = drz::GFX3D::Math::Mat_MultiplyMatrix(matWorld, matRotateY); //
  // Transform by rotation matWorld =
  // drz::GFX3D::Math::Mat_MultiplyMatrix(matWorld, matTrans); // Transform by
  // translation

  // Create a "Point At"
  drz::GFX3D::vec3d vTarget = {0, 0, 1};
  drz::GFX3D::mat4x4 matCameraRot = drz::GFX3D::Math::Mat_MakeRotationY(fYaw);
  vLookDir = drz::GFX3D::Math::Mat_MultiplyVector(matCameraRot, vTarget);
  vTarget = drz::GFX3D::Math::Vec_Add(vCamera, vLookDir);
  drz::GFX3D::mat4x4 matCamera =
      drz::GFX3D::Math::Mat_PointAt(vCamera, vTarget, vUp);

  renderer.SetCamera(vCamera, vTarget, vUp);

  drz::GFX3D::vec3d vForward =
      drz::GFX3D::Math::Vec_Mul(vLookDir, 8.0f * fElapsedTime);
}

void SceneWidget::Render() {
  // gfx->Clear(drz::DARK_CYAN);

  drz::GFX3D::ClearDepth();

  renderer.SetLightSource(1, drz::GFX3D::LIGHTS::LIGHT_DIRECTIONAL, drz::WHITE,
                          vSun);

  // j7model->rotationMatrix = matRotateY;

  // convert triangleref to gfx3d::triangle
  for (auto model : models) {

    std::vector<GFX3D::triangle> triangles;
    for (auto &tri : model->tris) {
      GFX3D::triangle gfxTri;
      GFX3D::vec3d p0;
      GFX3D::vec3d p1;
      GFX3D::vec3d p2;

      p0.x = tri.p[0].x;
      p0.y = tri.p[0].y;
      p0.z = tri.p[0].z;

      p1.x = tri.p[1].x;
      p1.y = tri.p[1].y;
      p1.z = tri.p[1].z;

      p2.x = tri.p[2].x;
      p2.y = tri.p[2].y;
      p2.z = tri.p[2].z;

      gfxTri.p[0] = p2;
      gfxTri.p[1] = p1;
      gfxTri.p[2] = p0;

      gfxTri.t[0] = {0, 0, 0};
      gfxTri.t[1] = {0, 0, 0};
      gfxTri.t[2] = {0, 0, 0};

      gfxTri.col[0] = model->col;
      gfxTri.col[1] = model->col;
      gfxTri.col[2] = model->col;

      triangles.push_back(gfxTri);
    }

    // GFX3D::mat4x4 matModelRotation = drz::GFX3D::Math::Mat_MakeIdentity();
    // GFX3D::mat4x4 matModelTranslation = drz::GFX3D::Math::Mat_MakeIdentity();

    // copy model Mat4x4 matrix to GFX3D::mat4x4 matrix
    // for(int i = 0; i < 4; i++) {
    //     for(int j = 0; j < 4; j++) {
    //         matModelRotation.m[i][j] = model->rotationMatrix[i][j];
    //         matModelTranslation.m[i][j] = model->translationMatrix[i][j];
    //     }
    // }

    matWorld = drz::GFX3D::Math::Mat_MakeIdentity();
    matWorld = drz::GFX3D::Math::Mat_MultiplyMatrix(
        matWorld, model->rotationMatrix); // Transform by rotation
    matWorld = drz::GFX3D::Math::Mat_MultiplyMatrix(
        matWorld, model->translationMatrix); // Transform by translation

    renderer.SetTransform(matWorld);

    renderer.Render(triangles, drz::GFX3D::RENDERFLAGS::RENDER_FLAT |
                                   drz::GFX3D::RENDERFLAGS::RENDER_DEPTH |
                                   drz::GFX3D::RENDERFLAGS::RENDER_LIGHTS);
  }
}

void SceneWidget::AddModel(GFX3D::Model *model) { models.push_back(model); }
