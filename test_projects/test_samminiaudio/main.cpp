// SAM + miniaudio + PGE — est-ce que Say() bloque la boucle de rendu ?
//
// Une balle qui rebondit et un spinner tournent en continu ; le graphe en bas
// trace le temps de chaque frame (1 colonne = 1 frame, 2 px = 1 ms, ligne
// rouge = 33 ms). Un appel bloquant apparaît comme un pic dans le graphe et
// un saut de la balle. La durée de l'appel Say() lui-même est chronométrée
// (la synthèse TextToPhonemes + SAMMain est synchrone, seule la lecture
// audio part dans un thread).
//
//   ESPACE / 1 / 2 / 3 : parler (phrase moyenne / courte / longue / très longue)
//   --auto [s]         : parle toutes les 4 s, quitte après s secondes (15 par
//                        défaut) et imprime un bilan sur stdout
//   --dump f.ppm       : enregistre une frame (PPM P6) 20 frames après le
//                        premier Say(), pendant la lecture

#define OLC_PGE_APPLICATION
#include "olcPixelGameEngine.h"

#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "Drz_Miniaudio_Sam.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <string>

static const char* PHRASES[] = {
  "Hello, I am your assistant.",
  "Hello.",
  "Hello, I am your assistant. I am here to help you. Shall we play a game?",
  "The quick brown fox jumps over the lazy dog. The quick brown fox jumps over the lazy dog again.",
};

drz::IDrzSam* sam = nullptr;

// Lecture en cours ? pos (thread audio) et GetBufferLength() sont des globaux
// du header ; lecture non synchronisée, suffisante pour un affichage.
static bool IsSpeaking() { return GetBufferLength() > 0 && pos < GetBufferLength() / 50; }

class SAMDemo : public olc::PixelGameEngine {
public:
  SAMDemo(bool autoMode, float autoDuration, std::string dumpPath)
    : autoMode(autoMode), autoDuration(autoDuration), dumpPath(std::move(dumpPath)) {
    sAppName = "SAM + miniaudio + PGE — Say() bloque-t-il le rendu ?";
  }

  bool OnUserCreate() override {
    sam = new Drz_Miniaudio_Sam();
    return true;
  }

  bool OnUserUpdate(float dt) override {
    const float W = (float)ScreenWidth(), H = (float)ScreenHeight();
    frame++;
    elapsed += dt;
    const float dtMs = dt * 1000.0f;

    // --- statistiques de frame (les premières frames — création de la
    // fenêtre — ne comptent pas) ---
    if (frame > WARMUP_FRAMES) {
      history.push_back(dtMs);
      while ((int)history.size() > ScreenWidth()) history.pop_front();
      if (dtMs > maxDtMs) maxDtMs = dtMs;
      if (dtMs > STALL_MS) stalls++;
      fps = fps <= 0.0f ? 1.0f / dt : fps * 0.95f + (1.0f / dt) * 0.05f;
    }

    // --- déclenchement de la parole ---
    int say = -1;
    if (GetKey(olc::Key::SPACE).bPressed) say = 0;
    if (GetKey(olc::Key::K1).bPressed) say = 1;
    if (GetKey(olc::Key::K2).bPressed) say = 2;
    if (GetKey(olc::Key::K3).bPressed) say = 3;
    if (autoMode && elapsed >= nextAutoSay) {
      say = autoIndex++ % 4;
      nextAutoSay = elapsed + 4.0f;
    }
    if (say >= 0) Speak(say);

    // --- animation : balle qui rebondit + spinner ---
    ballX += ballVX * dt;
    ballY += ballVY * dt;
    if (ballX < BALL_R || ballX > W - BALL_R) { ballVX = -ballVX; ballX = std::fmax(BALL_R, std::fmin(W - BALL_R, ballX)); }
    if (ballY < BALL_R || ballY > GRAPH_TOP - BALL_R) { ballVY = -ballVY; ballY = std::fmax(BALL_R, std::fmin(GRAPH_TOP - BALL_R, ballY)); }
    angle += 4.0f * dt;  // rad/s

    // --- tête / mâchoire pilotées par la lecture réelle ---
    const bool speaking = IsSpeaking();
    if (speaking) jaw = 12.0f + 6.0f * std::sin(elapsed * 25.0f);
    else if (jaw > 0.0f) jaw = std::fmax(0.0f, jaw - 60.0f * dt);

    // --- rendu ---
    Clear(olc::BLACK);

    FillCircle((int)ballX, (int)ballY, (int)BALL_R, speaking ? olc::YELLOW : olc::CYAN);

    const float cx = W - 40, cy = 60;
    DrawCircle((int)cx, (int)cy, 30, olc::DARK_GREY);
    DrawLine((int)cx, (int)cy, (int)(cx + 30 * std::cos(angle)), (int)(cy + 30 * std::sin(angle)), olc::WHITE);

    FillRect(20, 40, 40, 40, olc::GREY);                    // tête
    FillRect(30, 80, 20, (int)jaw, speaking ? olc::RED : olc::DARK_GREY);  // mâchoire

    DrawString(2, 2, "SPACE/1/2/3: speak", olc::WHITE);
    char buf[128];
    std::snprintf(buf, sizeof buf, "frame %6d  fps %4.0f  dt %5.1f ms", frame, fps, dtMs);
    DrawString(2, 12, buf, olc::WHITE);
    std::snprintf(buf, sizeof buf, "max dt %6.1f ms  stalls(>%.0f ms) %d", maxDtMs, STALL_MS, stalls);
    DrawString(2, 22, buf, stalls ? olc::RED : olc::GREEN);
    if (lastSayMs >= 0) {
      std::snprintf(buf, sizeof buf, "last Say(): %.1f ms (%d chars)", lastSayMs, lastSayChars);
      DrawString(2, 100, buf, olc::YELLOW);
    }
    DrawString(2, 110, speaking ? "SPEAKING" : "silent", speaking ? olc::RED : olc::DARK_GREY);

    // graphe du temps de frame
    DrawLine(0, GRAPH_TOP, ScreenWidth(), GRAPH_TOP, olc::DARK_GREY);
    const int redY = ScreenHeight() - (int)(33.0f * PX_PER_MS);
    DrawLine(0, redY, ScreenWidth(), redY, olc::VERY_DARK_RED);
    int x = ScreenWidth() - (int)history.size();
    for (float ms : history) {
      const int h = std::min((int)(ms * PX_PER_MS), ScreenHeight() - GRAPH_TOP - 1);
      DrawLine(x, ScreenHeight() - 1, x, ScreenHeight() - 1 - h, ms > STALL_MS ? olc::RED : olc::GREEN);
      x++;
    }

    if (!dumpPath.empty() && sayFrame > 0 && frame == sayFrame + 20) DumpFrame();

    if (autoMode && elapsed >= autoDuration) {
      Report();
      return false;
    }
    return true;
  }

private:
  void Speak(int index) {
    const std::string text = PHRASES[index];
    const auto t0 = std::chrono::steady_clock::now();
    sam->Say(text);
    const auto t1 = std::chrono::steady_clock::now();
    lastSayMs = std::chrono::duration<float, std::milli>(t1 - t0).count();
    lastSayChars = (int)text.size();
    if (sayFrame == 0) sayFrame = frame;
    std::printf("Say(%2d chars) a bloque le thread de rendu %.2f ms  (frame %d)\n", lastSayChars, lastSayMs, frame);
    std::fflush(stdout);
  }

  // Copie le draw target en PPM (P6) — pas de capture X11 nécessaire.
  void DumpFrame() {
    olc::Sprite* t = GetDrawTarget();
    FILE* f = std::fopen(dumpPath.c_str(), "wb");
    if (!f) { std::perror("dump"); return; }
    std::fprintf(f, "P6\n%d %d\n255\n", t->width, t->height);
    for (int y = 0; y < t->height; y++)
      for (int x = 0; x < t->width; x++) {
        const olc::Pixel p = t->GetPixel(x, y);
        std::fputc(p.r, f); std::fputc(p.g, f); std::fputc(p.b, f);
      }
    std::fclose(f);
    std::printf("frame %d enregistree dans %s\n", frame, dumpPath.c_str());
    std::fflush(stdout);
  }

  void Report() {
    std::printf("--- bilan: %d frames en %.1f s, max dt %.1f ms, %d frames > %.0f ms\n",
                frame, elapsed, maxDtMs, stalls, STALL_MS);
  }

  static constexpr int WARMUP_FRAMES = 10;
  static constexpr float STALL_MS = 40.0f;
  static constexpr float PX_PER_MS = 2.0f;
  static constexpr int GRAPH_TOP = 140;
  static constexpr float BALL_R = 6.0f;

  bool autoMode; float autoDuration; float nextAutoSay = 1.0f; int autoIndex = 0;
  std::string dumpPath; int sayFrame = 0;
  int frame = 0; float elapsed = 0.0f;
  std::deque<float> history; float maxDtMs = 0.0f; int stalls = 0; float fps = 0.0f;
  float lastSayMs = -1.0f; int lastSayChars = 0;
  float ballX = 100, ballY = 60, ballVX = 140, ballVY = 90;
  float angle = 0.0f, jaw = 0.0f;
};

int main(int argc, char** argv) {
  bool autoMode = false; float autoDuration = 15.0f; std::string dumpPath;
  for (int i = 1; i < argc; i++) {
    const std::string arg = argv[i];
    if (arg == "--auto") {
      autoMode = true;
      if (i + 1 < argc && argv[i + 1][0] != '-') autoDuration = (float)std::atof(argv[++i]);
    } else if (arg == "--dump" && i + 1 < argc) {
      dumpPath = argv[++i];
    }
  }
  SAMDemo demo(autoMode, autoDuration, dumpPath);
  if (demo.Construct(320, 240, 3, 3)) demo.Start();
  return 0;
}
