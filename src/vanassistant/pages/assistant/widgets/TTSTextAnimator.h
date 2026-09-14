#pragma once

#include <DrzEngine.h>
#include <DrzGraphics.h>
#include <IDrzSam.h>

#include <Widget.h>

#include <string>

using namespace drz;

// Subtitle for the voice: types out the sentence the TTS is playing, taken
// straight from the TTS queue (IDrzSam::GetCurrentText()), so there is no
// second queue to drift from the audio. The text is never wiped while its
// audio plays: the widget holds the TTS on the sentence until it has been
// fully typed and displayed for minReadTime, then lets it move on to the next
// one (which starts typing) or fall idle (the strip hides).
//
// Derived from TextAnimator, which keeps a queue of its own.
class TTSTextAnimator : public Widget {
public:
  TTSTextAnimator(IDrzSam* sam, std::string fontname, float typeSpeed, float minReadTime, float cursorBlinkRate, float cursorWidth, float cursorHeight, int x, int y, int width, int height, Color col = WHITE, bool fillBg = true)
    : Widget(x, y, width, height), engine(DrzEngine::Get()), gfx(DrzGraphics::Get()), sam(sam), fontname(fontname), typeSpeed(typeSpeed), minReadTime(minReadTime), cursorBlinkRate(cursorBlinkRate), cursorWidth(cursorWidth), cursorHeight(cursorHeight), col(col),
      fillBg(fillBg), xOffset(x), yOffset(y) {

    lastUpdate = engine->Now();
    lastCursorBlink = engine->Now();
    typedAt = engine->Now();
  }

  void Load() override {

  }

  void Update(float fElapsedTime) override {
    if (sam == nullptr) return;

    auto now = engine->Now();

    // A new sentence started playing: type it from the start. The id, not
    // the text, tells them apart (the same sentence can be said twice).
    const uint32_t id = sam->GetUtteranceId();
    if (id != shownId) {
      shownId = id;
      StartTyping(sam->GetCurrentText(), now);
    }

    if (isTyping) {
      UpdateTyping(now);
    } else if (displayText && sam->GetCurrentText().empty()) {
      // We let go and the TTS had nothing else to say.
      displayText = false;
    }

    // Keep the TTS on this sentence until it can be read; released, it moves
    // on as soon as the audio is over (or right away if it already is).
    const bool read = !isTyping && now - typedAt >= static_cast<uint32_t>(minReadTime * 1000);
    sam->Hold(displayText && !read);

    UpdateCursorBlink(now);
  }

  void Render() override {
    if (displayText) {
      //draw black rectangle behind text
      if(fillBg) {
        gfx->FillRect(0, yOffset-4, gfx->GetScreenWidth() , 24, BLACK);
      }
      std::string toDraw = currentText.substr(0, currentIndex);

      gfx->SetFont(fontname);
      gfx->DrawText(toDraw, xOffset, yOffset, WHITE);

      DrawCursor(xOffset, yOffset, toDraw, col);
    }
  }

private:
  IDrzEngine* engine;
  IDrzGraphics* gfx;
  IDrzSam* sam;
  std::string fontname;
  std::string currentText;
  size_t currentIndex = 0;
  uint32_t shownId = 0;
  float typeSpeed;
  float minReadTime;
  float cursorBlinkRate;
  float cursorWidth;
  float cursorHeight;
  uint32_t lastUpdate;
  uint32_t lastCursorBlink;
  uint32_t typedAt;
  bool isTyping = false;
  bool cursorVisible = true;
  bool displayText = false;
  bool fillBg = true;
  int xOffset;
  int yOffset;
  Color col;

  void StartTyping(const std::string& text, uint32_t now) {
    currentText = text;
    currentIndex = 0;
    isTyping = !text.empty();
    displayText = isTyping;
    lastUpdate = now;
  }

  void UpdateTyping(uint32_t now) {
    if (now - lastUpdate >= static_cast<uint32_t>(typeSpeed * 1000)) {
      currentIndex++;
      lastUpdate = now;
      if (currentIndex >= currentText.size()) {
        currentIndex = currentText.size();
        isTyping = false;
        typedAt = now;
      }
    }
  }

  void UpdateCursorBlink(uint32_t now) {
    if (now - lastCursorBlink >= static_cast<uint32_t>(cursorBlinkRate * 1000)) {
      cursorVisible = !cursorVisible;
      lastCursorBlink = now;
    }
  }

  void DrawCursor(int x, int y, const std::string& toDraw, Color color) {
    if (cursorVisible && displayText) {

      gfx->SetFont(fontname);
      auto textSize = gfx->GetTextBounds(toDraw,x,y);

      int cursorX = x + textSize.w+2;
      //bottom of the cursor on the baseline
      int cursorY = y + gfx->GetFontAscent() - cursorHeight;

      gfx->FillRect(cursorX, cursorY, cursorWidth, cursorHeight, color);
    }
  }
};
