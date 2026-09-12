#pragma once

#include <IDrzEngine.h>

#include <cmath>
#include <vector>

#include "models/J7Model.h"

using namespace drz;


// The van as a set of drz::Model: one body and four wheels, all placed from
// here. drz::Model only carries a rotation and a translation, and SceneWidget
// composes them as "rotate about the model origin, then translate", so the
// wheels are positioned by rotating their offset with the body rather than by
// a parent/child hierarchy.
class J7 {
  public:
    J7() {
      body = new J7BodyModel();
      wheelFL = new J7WheelModel();
      wheelFR = new J7WheelModel();
      wheelBL = new J7WheelModel();
      wheelBR = new J7WheelModel();
    }

    //get models
    std::vector<Model*> GetModels() {
      return {body, wheelFL, wheelFR, wheelBL, wheelBR};
    }

    void Update(float elapsedTime) {

      //update whole model rotation
      angle += elapsedTime * 0.5f;

      //wheels spin at a constant rate: this is a menu animation, not the
      //van's actual speed
      wheelPitch += elapsedTime * WHEEL_SPIN_RATE;

      //global model matrices
      auto rotationMatrix = Matrix4x4::CreateRotationMatrixY(angle);
      auto translationMatrix = Matrix4x4::CreateTranslationMatrix(0, 0, 0);

      body->rotationMatrix = rotationMatrix;
      body->translationMatrix = translationMatrix;

      //front wheels can rotate in two axis (pitch.yaw)
      //back wheels can rotate in one axis (pitch)
      PlaceWheel(wheelFL, -WHEEL_X, WHEEL_FRONT_Z, wheelYaw, rotationMatrix);
      PlaceWheel(wheelFR, +WHEEL_X, WHEEL_FRONT_Z, wheelYaw, rotationMatrix);
      PlaceWheel(wheelBL, -WHEEL_X, WHEEL_BACK_Z, 0.0f, rotationMatrix);
      PlaceWheel(wheelBR, +WHEEL_X, WHEEL_BACK_Z, 0.0f, rotationMatrix);
    }

  private:
    // Wheel centres in the body's frame, measured in the Blender scene the
    // body and wheels were exported from (see models/J7_wheel.obj). +y is
    // down: the floor of the body is at y = 0.654 and the wheels hang below.
    static constexpr float WHEEL_X = 0.539f;
    static constexpr float WHEEL_Y = 0.623f;
    static constexpr float WHEEL_FRONT_Z = -0.935f;
    static constexpr float WHEEL_BACK_Z = 0.703f;

    // rad/s
    static constexpr float WHEEL_SPIN_RATE = 2.0f;

    // Matrices multiply row vectors here (p' = p * M), so the leftmost factor
    // is applied first: spin about the wheel's own axle, turn it to face its
    // side of the van (the rim is on the +x face of the mesh) plus the
    // steering angle, then the body rotation. The offset gets the body
    // rotation too, otherwise the wheels would stay put while the van turns.
    void PlaceWheel(J7WheelModel* wheel, float x, float z, float yaw, Matrix4x4& bodyRotation) {
      bool left = x < 0;
      // Facing the wheel the other way flips its axle, so the left wheels
      // need the opposite spin to roll the same way as the right ones.
      // Negative pitch rolls forward (towards -z) with +y down.
      float pitch = left ? wheelPitch : -wheelPitch;
      float side = left ? (float)M_PI : 0.0f;

      auto spin = Matrix4x4::CreateRotationMatrixX(pitch);
      auto facing = Matrix4x4::CreateRotationMatrixY(side + yaw);
      wheel->rotationMatrix = spin * facing * bodyRotation;

      vec3d offset = {x, WHEEL_Y, z, 1.0f};
      vec3d rotated;
      Matrix4x4::MultiplyVector(bodyRotation, offset, rotated);
      wheel->translationMatrix = Matrix4x4::CreateTranslationMatrix(rotated.x, rotated.y, rotated.z);
    }

    float angle = 0.0f;
    float wheelPitch = 0.0f;
    float wheelYaw = 0.0f;  //steering angle, front wheels only; nothing drives it yet

    J7BodyModel* body;
    J7WheelModel* wheelFL;  //front left wheel
    J7WheelModel* wheelFR;  //front right wheel
    J7WheelModel* wheelBL;  //back left wheel
    J7WheelModel* wheelBR;  //back right wheel
};
