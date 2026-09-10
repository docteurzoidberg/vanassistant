#pragma once 

#include <DrzGraphics.h>
#include "gfx3d.h"
#include <Widget.h>

using namespace drz;

class SceneWidget : public Widget {
public:
  SceneWidget(int x, int y, int width, int height);

  void AddModel(GFX3D::Model* model);
  void Update(float fElapsedTime) override; 
  void Render() override;
  void Load() override;
  void Clear();
private:
  drz::GFX3D::PipeLine renderer;
  drz::GFX3D::vec3d vUp = { 0, 1, 0 };
  drz::GFX3D::vec3d vCamera = { 0, 0, -3 };
  drz::GFX3D::vec3d vLookDir = { 0, 0,-1 };
  drz::GFX3D::vec3d vSun = {0, 0, -1};
  float fYaw = 0.0f;		// FPS Camera rotation in XZ plane
  float fTheta = 0.0f;	// Spins World transform
  drz::GFX3D::mat4x4 matTrans = drz::GFX3D::Math::Mat_MakeTranslation(0.0f, 0.0f, 0.0f); //no need translating for now
  drz::GFX3D::mat4x4 matWorld = drz::GFX3D::Math::Mat_MakeIdentity();	// Form World Matrix

  std::vector<GFX3D::Model*> models;
  std::vector<GFX3D::triangle> triangles;
  int iSceneTriangleCount = 0;
};