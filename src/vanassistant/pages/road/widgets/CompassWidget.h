#pragma once

#include <DrzGraphics.h>
#include <string>

#include <Widget.h>

#include "../sprites/compassbar.h"
#include "../sprites/compassarrow.h"
#include "../sprites/compassdir.h"

//https://pgetinker.com/s/xShtLdEVCjH

using namespace drz;

class CompassWidget : public Widget {
  public:

    CompassWidget(int screenX, int screenY, int width, int heigth) : Widget(screenX, screenY, width, heigth) {    
      compassBarSprite = new Sprite(COMPASSBAR_SPRITE_WIDTH, COMPASSBAR_SPRITE_HEIGHT, COMPASSBAR_SPRITE_DATA);
      compassArrowSpriteSheet = new Sprite( COMPASSARROW_SPRITE_WIDTH, COMPASSARROW_SPRITE_HEIGHT, COMPASSARROW_SPRITE_DATA);
      compassDirSpriteSheet = new Sprite(COMPASSDIR_SPRITE_WIDTH, COMPASSDIR_SPRITE_HEIGHT, COMPASSDIR_SPRITE_DATA);
    }

    float GetHeading() {
      return trueHeading;
    }

    void SetHeading(float heading) {
      this->trueHeading = heading;
      this->heading = trueHeading + 360.0f;
    }

    void Load() override {
      this->SetHeading(0);
    }

    void Update(float elapsedTime) override {
      //heading+=elapsedTime*15.0f;
      if(heading>720.0f) heading-=360.0f;
      if(heading<360.0f) heading+=360.0f;
    }

    void Render() override {
      
      //gfx->FillRect(screenX, screenY, width, height, Color(0,255,255));
      
      //compass bar background
      gfx->FillRect(screenX+compassBarWidgetX, screenY+compassBarWidgetY, compassBarWidth, compassBarHeight, BLACK);
      //compass bar
      DrawCompassBar();
      //compass arrow
      DrawArrow();
      //compass direction text
      DrawDirection();
      //compass heading
      DrawHeadingText();
      //Rect around compass
      gfx->DrawRect(screenX+compassBarWidgetX-3, screenY+compassBarWidgetY-2, compassBarWidth+3, compassBarHeight+2, BLACK);
      gfx->DrawRect(screenX+compassBarWidgetX-2, screenY+compassBarWidgetY-1, compassBarWidth+1, compassBarHeight, WHITE);
    }

  private:

    Sprite* compassBarSprite;
    Sprite* compassArrowSpriteSheet;
    Sprite* compassDirSpriteSheet;

    float heading = 360.0f;
    float trueHeading = 0.0f;

    //compass bar position relative to the widget
    const int compassBarWidgetX = 45;
    const int compassBarWidgetY = 4;
    const int compassBarWidth = 71;
    const int compassBarHeight = 24;
    //compass arrow 
    const int compassArrowWidgetX = 0;
    const int compassArrowWidgetY = 16;
    const vi2d compassArrowSize = {24,18};
    //compass direction
    const int compassDirWidgetX = 22;
    const int compassDirWidgetY = 16;
    const vi2d compassDirSize = {20,14};
    //compass heading text
    const int compassHeadingWidgetX = 20;
    const int compassHeadingWidgetY = 2;

    // The arrow and direction sheets have transparent pixels (alpha 0, some
    // of them white): MASK skips them. NORMAL would copy them into the draw
    // target, where the framebuffer backend shows their RGB -- only the GL
    // backends hide alpha-0 pixels by compositing the layer over black.
    void DrawArrow() {
      int spriteIndex = (int)(((heading-360.0f)/360.0f)*16);
      vi2d spriteSheetPos = {spriteIndex*compassArrowSize.x,0};
      gfx->SetPaintMode(Mode::MASK);
      gfx->DrawPartialSprite({screenX+compassArrowWidgetX, screenY+compassArrowWidgetY}, compassArrowSpriteSheet, spriteSheetPos, compassArrowSize);
      gfx->SetPaintMode(Mode::NORMAL);
    }

    void DrawCompassBar() {
      // The bar wraps around: rather than PERIODIC sampling, which costs two
      // integer modulos per pixel, wrap the offset once and draw the window
      // as two plain partial sprites when it straddles the end of the strip.
      int nCompassOffset = (heading/360.0f)*(float)compassBarSprite->width - (((float)compassBarWidth)/2.0f);
      nCompassOffset %= compassBarSprite->width;
      if (nCompassOffset < 0) nCompassOffset += compassBarSprite->width;
      const int x = compassBarWidgetX+screenX-2;
      const int y = compassBarWidgetY+screenY + ((compassBarHeight-compassBarSprite->height)/2);
      const int w = compassBarWidth+2;
      const int h = compassBarSprite->height;
      const int first = std::min(w, compassBarSprite->width - nCompassOffset);
      gfx->DrawPartialSprite(x, y, compassBarSprite, nCompassOffset, 0, first, h);
      if (first < w) {
        gfx->DrawPartialSprite(x + first, y, compassBarSprite, 0, 0, w - first, h);
      }
    }

    void DrawDirection() {
      int dirIndex = (int)(((heading-360.0f)/360.0f)*8);
      vi2d spriteSheetPos = {dirIndex*compassDirSize.x,0};
      gfx->SetPaintMode(Mode::MASK);
      gfx->DrawPartialSprite({screenX+compassDirWidgetX, screenY+compassDirWidgetY}, compassDirSpriteSheet, spriteSheetPos, compassDirSize);
      gfx->SetPaintMode(Mode::NORMAL);
    }

    std::string headingText;
    rect headingTextBounds = {0, 0, 0, 0};
    int headingTextValue = -1;

    void DrawHeadingText() {
      gfx->SetFont("solidmono8");
      int value = (int)(heading-360.0f);
      if(value != headingTextValue) {
        headingTextValue = value;
        headingText = std::to_string(value);
        headingTextBounds = gfx->GetTextBounds(headingText, 0, 0);
      }
      gfx->DrawText(headingText, screenX + compassHeadingWidgetX - (headingTextBounds.w/2) , screenY + compassHeadingWidgetY - headingTextBounds.y, WHITE);

      //draw "degree" symbol as 3x3 outline square
      gfx->DrawRect(screenX + compassHeadingWidgetX + headingTextBounds.w/2 + 3, screenY + compassHeadingWidgetY - 1, 3, 3, WHITE);
    }
};