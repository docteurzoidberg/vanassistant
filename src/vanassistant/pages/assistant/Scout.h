#pragma once

#include <IDrzEngine.h>

#include "models/ScoutModel.h"

#include <random>

class Scout {
public:
  Scout() {

    rotationDistribution = std::uniform_real_distribution<float>(
        -1.0f, 1.0f); // Small random rotations in degrees
    translationDistribution = std::uniform_real_distribution<float>(
        -0.1f, 0.1f); // Small random translations
    InitializeRandomGenerator();
    _startAnimation();

    head = new ScoutHeadModel();
    jaw = new ScoutJawModel();
    mic = new ScoutMicModel();

    leftEye = new ScoutEyeModel({-0.32f, -0.3f, -0.9f});
    rightEye = new ScoutEyeModel({0.32f, -0.3f, -0.9f});

    models.push_back(head);
    models.push_back(jaw);
    models.push_back(mic);
    models.push_back(leftEye);
    models.push_back(rightEye);
  }

  // get models
  std::vector<Model *> GetModels() { return models; }
  /*
     void AddToScene(Scene* scene) {
       scene->AddModel(head);
       scene->AddModel(jaw);
       scene->AddModel(mic);
       scene->AddModel(leftEye);
       scene->AddModel(rightEye);
     }
 */
  // Level of the voice being played, 0..1 (IDrzSam::GetLevel()). The jaw
  // snaps open with it and closes more slowly, so syllables read as separate
  // flaps instead of a jitter.
  void SetVoiceLevel(float level) {
    if (level < 0.0f) {
      level = 0.0f;
    } else if (level > 1.0f) {
      level = 1.0f;
    }
    voiceLevel = level;
  }

  void Update(float elapsedTime) {

    _updateAnimation(elapsedTime);
    _updateIdleJaw(elapsedTime);

    if (voiceLevel >= jawOpening) {
      jawOpening = voiceLevel;
    } else {
      jawOpening -= JAW_RELEASE_PER_S * elapsedTime;
      if (jawOpening < voiceLevel) jawOpening = voiceLevel;
    }
    // The voice takes over whenever it opens the mouth wider than the idle
    // wander does; between syllables it falls back to the wander, never shut.
    jaw->SetOpening(jawOpening > idleJawOpening ? jawOpening : idleJawOpening);

    // Set models matrices

    head->rotationMatrix = rotationMatrix;
    head->translationMatrix = translationMatrix;

    jaw->rotationMatrix = rotationMatrix;
    jaw->translationMatrix = translationMatrix;

    mic->rotationMatrix = rotationMatrix;
    mic->translationMatrix = translationMatrix;

    leftEye->rotationMatrix = rotationMatrix;
    leftEye->translationMatrix = translationMatrix;

    rightEye->rotationMatrix = rotationMatrix;
    rightEye->translationMatrix = translationMatrix;
  }

private:
  std::default_random_engine generator;
  std::uniform_real_distribution<float> rotationDistribution;
  std::uniform_real_distribution<float> translationDistribution;

  ScoutHeadModel *head;
  ScoutJawModel *jaw;
  ScoutMicModel *mic;
  ScoutEyeModel *leftEye;
  ScoutEyeModel *rightEye;

  std::vector<Model *> models;

  Matrix4x4 rotationMatrix =
      Matrix4x4::Identity(); // Initialize with your current rotation matrix
  Matrix4x4 translationMatrix =
      Matrix4x4::Identity(); // Initialize with an identity matrix for no
                             // initial translation

  static constexpr float JAW_RELEASE_PER_S = 6.0f; // full close in ~170 ms
  float voiceLevel = 0.0f;
  float jawOpening = 0.0f; // 0.0f closed, 1.0f open

  // Idle: the mouth stays slightly open and wanders a little, at random,
  // between IDLE_JAW_MIN and IDLE_JAW_MAX (the voice goes up to 1).
  static constexpr float IDLE_JAW_MIN = 0.05f;
  static constexpr float IDLE_JAW_MAX = 0.20f;
  float idleJawOpening = 0.12f;
  float idleJawFrom = 0.12f;
  float idleJawTo = 0.12f;
  float idleJawT = 1.0f;        // 0..1 along the current move
  float idleJawDuration = 1.0f; // seconds for the current move
  float t = 0.0f;
  float currentAnimationDuration = 0.0f;

  animframe animTarget = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  animframe animCurrent = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  animframe animInitial = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  animframe animTargetDeltaMax = {0.01f,   0.01f,   0.01f,
                                  0.0005f, 0.0005f, 0.0005f};

  void InitializeRandomGenerator() {
    std::random_device rd;
    generator.seed(rd());
  }

  // Eases towards a random opening in [IDLE_JAW_MIN, IDLE_JAW_MAX], then
  // picks another one; each move takes 0.4 to 1.2 s.
  void _updateIdleJaw(float elapsedTime) {
    if (idleJawT >= 1.0f) {
      idleJawFrom = idleJawTo;
      idleJawTo = std::uniform_real_distribution<float>(IDLE_JAW_MIN, IDLE_JAW_MAX)(generator);
      idleJawDuration = std::uniform_real_distribution<float>(0.4f, 1.2f)(generator);
      idleJawT = 0.0f;
    }
    idleJawT += elapsedTime / idleJawDuration;
    if (idleJawT > 1.0f) idleJawT = 1.0f;
    const float smooth = idleJawT * idleJawT * (3.0f - 2.0f * idleJawT);
    idleJawOpening = idleJawFrom + (idleJawTo - idleJawFrom) * smooth;
  }

  void _clamp(float &target, float deltaMax) {
    if (target > deltaMax) {
      target = deltaMax;
    } else if (target < -deltaMax) {
      target = -deltaMax;
    }
  }

  void _clampTarget(animframe &target, animframe &deltaMax) {
    _clamp(target.tX, deltaMax.tX);
    _clamp(target.tY, deltaMax.tY);
    _clamp(target.tZ, deltaMax.tZ);
    _clamp(target.rX, deltaMax.rX);
    _clamp(target.rY, deltaMax.rY);
    _clamp(target.rZ, deltaMax.rZ);
  }

  void _calcNextTarget() {

    animInitial = animCurrent;
    animTarget = animCurrent;

    // Generate small random angles for rotation
    float deltaPitch = rotationDistribution(generator);
    float deltaYaw = rotationDistribution(generator);
    float deltaRoll = rotationDistribution(generator);

    // Convert angles to radians
    float pitchRad = deltaPitch * (M_PI / 180.0f);
    float yawRad = deltaYaw * (M_PI / 180.0f);
    float rollRad = deltaRoll * (M_PI / 180.0f);

    // Generate small random translations
    float deltaX = translationDistribution(generator);
    float deltaY = translationDistribution(generator);
    float deltaZ = translationDistribution(generator);

    // update target
    animTarget.tX += deltaX;
    animTarget.tY += deltaY;
    animTarget.tZ += deltaZ;
    animTarget.rX += pitchRad;
    animTarget.rY += yawRad;
    animTarget.rZ += rollRad;

    // Clamp target values
    _clampTarget(animTarget, animTargetDeltaMax);
  }

  void _startAnimation() {
    t = 0.0f;
    currentAnimationDuration = 0.5f;
    _calcNextTarget();
  }

  void _updateAnimation(float elapsedTime) {

    // not sure !
    t += elapsedTime / currentAnimationDuration;

    // interpolate
    animCurrent.tX = animInitial.tX * (1.0f - t) + animTarget.tX * t;
    animCurrent.tY = animInitial.tY * (1.0f - t) + animTarget.tY * t;
    animCurrent.tZ = animInitial.tZ * (1.0f - t) + animTarget.tZ * t;
    animCurrent.rX = animInitial.rX * (1.0f - t) + animTarget.rX * t;
    animCurrent.rY = animInitial.rY * (1.0f - t) + animTarget.rY * t;
    animCurrent.rZ = animInitial.rZ * (1.0f - t) + animTarget.rZ * t;

    rotationMatrix = Matrix4x4::CreateRotationMatrix(
        animCurrent.rX, animCurrent.rY, animCurrent.rZ);
    translationMatrix = Matrix4x4::CreateTranslationMatrix(
        animCurrent.tX, animCurrent.tY, animCurrent.tZ);

    // check if anim is done
    if (t >= 1.0f) {
      animCurrent = animTarget;
      _calcNextTarget();
      t = 0.0f;
      return;
    }
  }
};