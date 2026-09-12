#pragma once

#include <DrzGraphics.h>
#include <string>

#include <Widget.h>

using namespace drz;

class SpeedometerWidget : public Widget {
  public:

  SpeedometerWidget(int screenX, int screenY, int width, int heigth) : Widget(screenX, screenY, width, heigth) {  
    gfx = DrzGraphics::Get();
  }

  void Load() override {
    // Seven-segment digits sit in fixed-width cells, so the ink's right edge
    // only depends on the digit count. Anchor it where a centred two-digit
    // speed ends: the units digit stays put when the speed reaches 100 and
    // the hundreds digit spills to the left.
    gfx->SetFont("sevenseg30");
    rect twoDigits = gfx->GetTextBounds("00", 0, 0);
    textRightEdge = (width + twoDigits.w) / 2;
  }

  void Update(float elapsedTime) override {
    int newSpeed = (int) speed;
    if(newSpeed<0) newSpeed = 0;
    if(newSpeed == speedInt && !speedStr.empty()) return;
    speedInt = newSpeed;
    speedStr = std::to_string(speedInt);
    if(speedInt<10) speedStr = "0" + speedStr;
    gfx->SetFont("sevenseg30");
    textBounds = gfx->GetTextBounds(speedStr, 0, 0);
  }

  void Render() override {
    //debug
    //gfx->FillRect(screenX, screenY, width, height, Color(0,255,255));

    //Draw speed, right-aligned, line box at the top of the widget
    gfx->SetFont("sevenseg30");
    gfx->DrawText(speedStr, screenX + textRightEdge - (textBounds.x + textBounds.w), screenY, WHITE);
  }

  void SetSpeed(float speed) {
    this->speed = speed;
  }

  private:
    IDrzGraphics* gfx;
    float speed = 0.0f;
    std::string speedStr = "";
    int speedInt = 0;
    rect textBounds = {0, 0, 0, 0};
    int textRightEdge = 0;

};