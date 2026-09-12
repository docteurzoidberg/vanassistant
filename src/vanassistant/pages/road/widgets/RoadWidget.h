#pragma once

#include <IDrzEngine.h>

#include <DrzGraphics.h>
#include <cmath>
#include <cstdint>
#include <vector>

#include <Widget.h>

#include "../sprites/speedmask.h"
#include "../sprites/j7sprite.h"

//https://pgetinker.com/s/0n49K0w0p4c

using namespace drz;

class RoadWidget : public Widget {
  public:

    RoadWidget(int screenX, int screenY, int width, int heigth) : Widget(screenX, screenY, width, heigth), roadOffset(0.0), eyePos({0, 0, 400}) {
      speedValueBarHeight = ((float)speed/(float)speedMax) * speedValueBarMaxHeight;
      eyePos.x = width / 2.0f;
      eyePos.y = height / 2.0f;

      // calculate grid offset to center the grid in the widget
      gridOffsetX = (width - roadWidth * roadGridSize) / 2.0f;
    }

    void SetSpeed(int speed) {
      if(speed<0) speed=0;
      this->speed = speed;
    }

    void Load() override {
      speedMask = new Sprite(SPEEDMASK_SPRITE_WIDTH, SPEEDMASK_SPRITE_HEIGHT, SPEEDMASK_SPRITE_DATA);
      j7Sprite = new Sprite(J7SPRITE_SPRITE_WIDTH, J7SPRITE_SPRITE_HEIGHT, J7SPRITE_SPRITE_DATA);
    }

    void Update(float elapsedTime) override {
      speedValueBarHeight = ((float)speed/(float)speedMax) * speedValueBarMaxHeight;
      if(speed != speedBarSpeed) {
        buildSpeedBar();
      }

      //road
      auto roadSpeed = speed * 2.0f; 
      roadOffset += roadSpeed * elapsedTime;
      if (roadOffset >= roadGridSize) {
        roadOffset -= roadGridSize;
      }
    }

    void SetFOV(float fov) {
      this->fov = fov;
      eyePos.z = fov;
    }

    void SetPitch(float pitch) {
      this->pitch = pitch;
    }

    float GetSpeed() {
      return speed;
    }

    void Render() override {
      
      //background
      //gfx->FillRect(screenX, screenY, width, height, BLACK);

      //draw grid road

      gfx->SetPaintMode(Mode::ALPHA);

      // draw vertical lines, no speed offset
      for (int i = 0; i <= roadWidth; ++i) {
        float x = gridOffsetX + i * roadGridSize;
        drawLine3D(x, 0, 0, x, 0, roadHeight * roadGridSize, Color(255, 255, 255, 64));
      }

      // first and last columns filled proportionnally to the speed value
      for (const auto& span : speedBarSpans) {
        gfx->FillRect(span.xLeft, span.y, span.w, 1, span.c);
        gfx->FillRect(span.xRight, span.y, span.w, 1, span.c);
      }

      // draw horizontal lines with offset based on speed to achieve a scrolling road effect.
      // Towards the horizon several lines land on the same screen row; they
      // are merged into one span whose alpha is what that many blends of
      // alpha 64 would have produced, instead of blending the row n times.
      {
        int rowY = INT32_MIN, rowX1 = 0, rowW = 0, rowN = 0;
        auto flush = [&]() {
          if (rowN > 0) gfx->FillRect(rowX1, rowY, rowW, 1, Color(255, 255, 255, overdrawAlpha(rowN)));
        };
        for (int j = -1; j <= roadHeight; ++j) {
          float z = j * roadGridSize - roadOffset;
          if (z < -roadGridSize || z > roadHeight * roadGridSize) continue; // Only draw lines within the visible area
          vec2d p1 = get3DCoords(gridOffsetX, 0, z);
          vec2d p2 = get3DCoords(gridOffsetX + roadWidth * roadGridSize, 0, z);
          int y = (int)p1.y;
          if (y != rowY) {
            flush();
            // the nearest line of a group is the widest, keep its extent
            rowY = y; rowX1 = (int)p1.x; rowW = (int)p2.x - (int)p1.x + 1; rowN = 0;
          }
          rowN++;
        }
        flush();
      }

      //gfx->SetPaintMode(Mode::NORMAL);


      //clear speed value bar area
      //engine->FillRect(screenX+speedValueBarDrawStartX, screenY+speedValueBarDrawStartY, speedValueBarWidth, speedValueBarMaxHeight, BLACK);

      //draw speed bar
      //auto endValueDrawY = speedValueBarMaxHeight - speedValueBarHeight;
      //engine->FillRect(screenX + speedValueBarDrawStartX, screenY + speedValueBarDrawStartY + endValueDrawY, speedValueBarWidth, speedValueBarHeight, WHITE);
      

      //speed mask
      //engine->DrawMaskSprite(speedMask, screenX, screenY);

      //j7 sprite: its alpha is either 0 or 255, so MASK draws the same
      //pixels as ALPHA without the per-pixel blend
      gfx->SetPaintMode(Mode::MASK);
      gfx->DrawSprite(screenX + J7offsetX, screenY + J7offsetY, j7Sprite);
      gfx->SetPaintMode(Mode::NORMAL);
    }

  private:
    Sprite* speedMask; 
    Sprite* j7Sprite;

    const int speedMax = 110;
    const int speedValueBarMaxHeight=159;
    const int speedValueBarWidth =151;
    const int speedValueBarDrawStartY=1;
    const int speedValueBarDrawStartX=4;

    const int J7offsetX = 52;
    const int J7offsetY = 71;

    const int roadWidth = 5; //in grid cell
    const int roadHeight = 100; //in grid cell
    const int roadGridSize = 50; //in pixel

    float gridOffsetX; //for centering the grid horizontally in the widget
  
    int speed = 0;
    int speedValueBarHeight; 
    float roadOffset   = 0.0f;

    vec3d eyePos;
    float fov;
    float pitch = -0.12f;

    vec2d get3DCoords(float x, float y, float z) {
      float perspective = eyePos.z / (eyePos.z + z);
      float screenXCoord = screenX + (width / 2.0f) + (x - eyePos.x) * perspective;
      
      // Apply pitch to the y-coordinate
      float adjustedY = (y - eyePos.y) * cos(pitch) - z * sin(pitch);
      float screenYCoord = screenY + (height / 2.0f) - adjustedY * perspective;

      return { screenXCoord, screenYCoord };
    }

    // alpha left on a pixel after n blends of white at alpha 64
    static uint8_t overdrawAlpha(int n) {
      static uint8_t table[64] = {0};
      if (n < 1) n = 1;
      if (n > 63) n = 63;
      if (table[n] == 0) table[n] = (uint8_t)((1.0f - powf(1.0f - 64.0f / 255.0f, (float)n)) * 255.0f);
      return table[n];
    }

    // The speed bars used to be 49 vertical 3D lines per column, one per unit
    // of x, each blended at alpha 64. Where perspective squeezes them into
    // fewer pixel columns they overdraw the same pixels several times, which
    // is what makes the bars brighten towards the horizon. They are now one
    // span per screen row, with the alpha that many overdraws would have
    // produced, so each pixel is touched once instead of up to ~11 times. The
    // spans only depend on the speed, so they are rebuilt when it changes.
    struct BarSpan { int y; int xLeft; int xRight; int w; Color c; };
    std::vector<BarSpan> speedBarSpans;
    int speedBarSpeed = -1;

    void buildSpeedBar() {
      speedBarSpeed = speed;
      speedBarSpans.clear();
      const float depth = ((float)speed/(float)speedMax) * roadHeight * roadGridSize;
      const float A = (0.0f - eyePos.y) * cos(pitch);   // adjustedY at z = 0
      const float B = -sin(pitch);                       // d(adjustedY)/dz
      // With p = eyePos.z / (eyePos.z + z), the screen row is linear in p:
      //   y = C - D * p
      const float C = screenY + height / 2.0f - eyePos.z * B;
      const float D = A - eyePos.z * B;
      const float cx = screenX + width / 2.0f;
      const float barLeft = gridOffsetX + 1;
      const float barRight = gridOffsetX + (roadWidth - 1) * roadGridSize + 1;
      const int lines = roadGridSize - 1;
      const int yTop = (int)(C - D * (eyePos.z / (eyePos.z + depth)));
      const int yBottom = (int)(C - D);
      for (int y = yTop; y <= yBottom; y++) {
        float p = (C - (float)y) / D;
        int w = (int)((lines - 1) * p) + 1;
        int n = (2 * lines + w) / (2 * w);  // overdraws per pixel on this row, rounded
        speedBarSpans.push_back({y,
                                 (int)(cx + (barLeft - eyePos.x) * p),
                                 (int)(cx + (barRight - eyePos.x) * p),
                                 w, Color(255, 255, 255, overdrawAlpha(n))});
      }
    }

    void drawLine3D(float x1, float y1, float z1, float x2, float y2, float z2, Color lineColor) {
      vec2d p1 = get3DCoords(x1, y1, z1);
      vec2d p2 = get3DCoords(x2, y2, z2);
      //if ((p1.x >= screenX && p1.x <= screenX + width && p1.y >= screenY && p1.y <= screenY + height) ||
      //    (p2.x >= screenX && p2.x <= screenX + width && p2.y >= screenY && p2.y <= screenY + height)) {
        gfx->DrawLine(p1.x, p1.y, p2.x, p2.y, lineColor);
      //}
    }
};