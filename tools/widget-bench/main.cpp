// widget-bench -- headless benchmark for VanAssistant's widget system.
//
// This is a second main() over the application's own sources, not a
// reimplementation of it. It links src/vanassistant/*.cpp and calls
// VanAssistantApp::Setup(), so the pages, widgets and fonts it measures are
// the ones the app builds -- a separate harness that rebuilt them would drift
// and end up measuring something else.
//
// Headless without any platform shim: olc::PixelGameEngine creates its window
// in Start(), not in Construct(), and DrzEngine_PGE::Setup() only calls
// Construct(). Handing PGE a Sprite of our own as the draw target is enough
// for the whole 2D stack to render into memory. Driving DrzEngine::Loop()
// ourselves instead of DrzEngine::Start() means no window, no vsync and no
// presentation cost in the numbers, and a frame delta we choose.

#include <DrzEngine.h>
#include <DrzEngine_PGE.h>
#include <DrzGraphics.h>
#include <DrzInputs.h>
#include <DrzSerial.h>

#include <DisplayPageManager.h>

#include "VanAssistantApp.h"

#include "../common/bench_common.h"

#include <chrono>
#include <cstdlib>
#include <cxxabi.h>
#include <memory>
#include <string>
#include <typeinfo>
#include <vector>

using namespace drz;
using Clock = std::chrono::steady_clock;

// --------------------------------------------------------------- inputs ---

// Inert on purpose. PageRoad::ReadInputs() jumps to "menu" as soon as any of
// K1..K4 reads pressed, so a live keyboard would move the page out from under
// a measurement and silently invalidate it. ReadInputs() still runs -- the
// measured path stays the real one -- it just never sees a key.
class BenchInputs : public IDrzInputs {
public:
  HardwareButton GetKey(Key) override { return {false, false, false}; }
};

// ----------------------------------------------------------------- clock ---

// A virtual clock, substituted for the engine through DrzEngine::Set().
//
// TextAnimator and VerticalTextAnimator drive their state from
// IDrzEngine::Now(), which the real engine answers from the wall clock. That
// made the assistant page draw something different on every run -- 1000 of
// 4000 frames differed before this existed, which is exactly one page's worth
// -- and a benchmark whose output moves on its own cannot verify anything.
//
// Advancing it by the same delta the widgets are updated with ties the clock
// to the frame count instead. It is never reset between pages: the animators
// captured a starting Now() in their constructors, and winding the clock back
// past that would underflow their unsigned subtractions.
class BenchEngine : public IDrzEngine {
public:
  BenchEngine(IDrzEngine *real, double dtMs) : real(real), dtMs(dtMs) {}

  void Setup() override { real->Setup(); }
  void Start() override { real->Start(); }
  void SetTitle(const std::string &title) override { real->SetTitle(title); }
  uint32_t Now() override { return (uint32_t)(frame * dtMs); }
  float GetRandomFloat() override { return real->GetRandomFloat(); }

  void Tick() { frame++; }

private:
  IDrzEngine *real;
  double dtMs;
  uint64_t frame = 0;
};

// ---------------------------------------------------------------- naming ---

// Widget carries no name, so the breakdown is labelled by concrete type.
static std::string TypeName(const Widget *w) {
  int status = 0;
  const char *mangled = typeid(*w).name();
  char *demangled = abi::__cxa_demangle(mangled, nullptr, nullptr, &status);
  std::string name = (status == 0 && demangled) ? demangled : mangled;
  std::free(demangled);
  return name;
}

// ------------------------------------------------------------------ args ---

struct Options {
  std::string page; // empty: sweep every page
  int width = 320, height = 240;
  int frames = 1000, warmup = 100;
  double dtMs = 1000.0 / 60.0;
  unsigned seed = 1;
  bool list = false;
  bool breakdown = true;
  std::string jsonOut, compareWith, dumpPath, verifyPath, label;
};

static void Usage() {
  std::cout
      << "widget-bench [options]\n\n"
         "  --page NAME            bench one page (menu, road, park,\n"
         "                         assistant). Default: all of them\n"
         "  --list                 list the pages and their widgets, then\n"
         "                         exit\n"
         "  --width N --height N   screen size (default 320x240)\n"
         "  --frames N             measured frames per page (default 1000)\n"
         "  --warmup N             unmeasured frames per page (default 100)\n"
         "  --dt MS                fixed frame delta fed to Update\n"
         "                         (default 16.667, i.e. 60 FPS)\n"
         "  --seed N               seed for std::rand (default 1)\n"
         "  --no-breakdown         skip the per-widget pass\n"
         "  --json FILE            write results as JSON\n"
         "  --compare FILE         diff against a JSON produced by --json\n"
         "  --dump FILE            record the rendered frames\n"
         "  --verify FILE          re-render and diff against a recording\n"
         "  --label NAME           name this run in the output\n"
         "  --help\n\n"
      << "The frame delta is fixed and std::rand is reseeded per page, so two\n"
         "runs with the same arguments render the same frames and are directly\n"
         "comparable. Inputs are inert: a live keypress would otherwise change\n"
         "the page mid-measurement.\n\n"
         "Deltas under "
      << (int)bench::kNoiseFloorPct
      << "% are reported as noise, not as a result.\n";
}

int main(int argc, char *argv[]) {
  Options o;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      return (i + 1 < argc) ? argv[++i] : std::string();
    };
    if (a == "--help" || a == "-h") {
      Usage();
      return 0;
    } else if (a == "--page")
      o.page = next();
    else if (a == "--list")
      o.list = true;
    else if (a == "--width")
      o.width = std::atoi(next().c_str());
    else if (a == "--height")
      o.height = std::atoi(next().c_str());
    else if (a == "--frames")
      o.frames = std::atoi(next().c_str());
    else if (a == "--warmup")
      o.warmup = std::atoi(next().c_str());
    else if (a == "--dt")
      o.dtMs = std::atof(next().c_str());
    else if (a == "--seed")
      o.seed = (unsigned)std::atoi(next().c_str());
    else if (a == "--no-breakdown")
      o.breakdown = false;
    else if (a == "--json")
      o.jsonOut = next();
    else if (a == "--compare")
      o.compareWith = next();
    else if (a == "--dump")
      o.dumpPath = next();
    else if (a == "--verify")
      o.verifyPath = next();
    else if (a == "--label")
      o.label = next();
    else {
      std::cerr << "unknown option: " << a << "\n\n";
      Usage();
      return 1;
    }
  }
  if (o.frames < 1) {
    std::cerr << "--frames must be >= 1\n";
    return 1;
  }

  // Order matters. The engine registers itself as the graphics, inputs and
  // engine singleton in its constructor and spins up a real serial port, so
  // both overrides have to come after it, and the app after that -- its
  // constructor calls DrzGraphics::Get() and exits if it is null.
  auto engine = std::make_unique<DrzEngine_PGE>(o.width, o.height, 1);

  // Installed over the engine the constructor registered, before the app is
  // built: widgets capture DrzEngine::Get() in their own constructors.
  BenchEngine benchEngine(engine.get(), o.dtMs);
  DrzEngine::Set(&benchEngine);

  DrzSerial::Set(nullptr); // what main.cpp already does without --serial
  BenchInputs benchInputs;
  DrzInputs::Set(&benchInputs);

  // The draw target PGE would normally allocate in Start(). Ours is the same
  // size as the screen, which also makes it the buffer --dump reads back.
  olc::Sprite target(o.width, o.height);
  engine->pge->SetDrawTarget(&target);

  VanAssistantApp app;
  DrzEngine::UseApp(&app);
  DrzEngine::Setup(); // Construct(), then fonts, four pages, every widget

  const std::vector<std::string> allPages = {"menu", "road", "park",
                                             "assistant"};
  std::vector<std::string> pages;
  if (o.page.empty())
    pages = allPages;
  else if (DisplayPageManager::GetPage(o.page) != nullptr)
    pages.push_back(o.page);
  else {
    std::cerr << "no such page: " << o.page << "\n";
    return 1;
  }

  if (o.list) {
    std::cout << "\n";
    for (const auto &name : allPages) {
      DisplayPage *p = DisplayPageManager::GetPage(name);
      if (p == nullptr)
        continue;
      auto widgets = p->GetWidgets();
      std::cout << "  " << name << "  (" << widgets.size() << " widgets)\n";
      for (auto *w : widgets)
        std::cout << "      " << TypeName(w) << "   " << w->width << "x"
                  << w->height << " at " << w->screenX << "," << w->screenY
                  << (w->isVisible ? "" : "   [hidden]") << "\n";
    }
    std::cout << "\n";
    return 0;
  }

  const float dt = (float)(o.dtMs / 1000.0);
  const size_t pixels = (size_t)o.width * o.height;

  bench::ImageRecord rec;
  const bool recording = !o.dumpPath.empty() || !o.verifyPath.empty();
  rec.w = o.width;
  rec.h = o.height;
  rec.frames = o.frames * (int)pages.size();

  std::cout << std::fixed << std::setprecision(3);
  std::cout << "\n  target     " << o.width << "x" << o.height << "   dt "
            << o.dtMs << " ms   seed " << o.seed << "\n  frames     "
            << o.frames << " measured, " << o.warmup << " warmup, per page\n\n";

  // Scout::InitializeRandomGenerator() seeds a std::default_random_engine from
  // std::random_device, an entropy source that std::srand does not reach, and
  // the model jitters from it every frame. The assistant page therefore draws
  // something different on every launch and cannot be verified. Timing is
  // still meaningful, but --verify will report it as changed.
  if (recording &&
      std::find(pages.begin(), pages.end(), "assistant") != pages.end())
    std::cout << "  note       the assistant page is not reproducible: the "
                 "Scout model seeds\n             its animation from "
                 "std::random_device. Expect --verify to flag\n             "
                 "it. Use --page to record the other pages.\n\n";

  bench::Stats overall;
  std::vector<double> allFrames;
  std::vector<std::pair<std::string, bench::Stats>> perPage;
  int capturedFrame = 0;

  long nonOpaqueTotal = 0;
  for (const auto &name : pages) {
    DisplayPage *page = DisplayPageManager::GetPage(name);
    DisplayPageManager::GoToPage(name);
    // Starfield, TextAnimator and VerticalTextAnimator draw from std::rand.
    // Reseeding per page is what makes two runs comparable at all.
    std::srand(o.seed);

    for (int f = 0; f < o.warmup; f++) {
      DrzEngine::Loop(dt);
      benchEngine.Tick();
    }

    // One pass, timing the frame and each widget inside it. An earlier version
    // measured the frame with DrzEngine::Loop() and then ran a second pass for
    // the per-widget numbers; on the menu page the two disagreed by 20%,
    // because widgets animate and the second pass therefore covered a
    // different stretch of the animation -- the J7 model had rotated on. One
    // pass makes the breakdown sum to the frame it came from.
    //
    // The body mirrors VanAssistantApp::Update(): ReadInputs, every widget's
    // Update, the page's Update, then the same renders DisplayPageManager
    // performs in the same order. Only the serial read is left out, and that
    // is inert here since DrzSerial is null.
    auto widgets = page->GetWidgets();
    std::vector<double> acc(widgets.size(), 0.0);
    double pageRender = 0.0;

    std::vector<double> frameMs;
    frameMs.reserve(o.frames);
    for (int f = 0; f < o.frames; f++) {
      auto f0 = Clock::now();

      DisplayPageManager::ReadInputs();
      for (auto *w : widgets)
        w->Update(dt);
      page->Update(dt);

      for (size_t i = 0; i < widgets.size(); i++) {
        if (!widgets[i]->isVisible)
          continue;
        auto t0 = Clock::now();
        widgets[i]->Render();
        auto t1 = Clock::now();
        acc[i] += std::chrono::duration<double, std::milli>(t1 - t0).count();
      }
      auto p0 = Clock::now();
      page->Render();
      auto p1 = Clock::now();
      pageRender += std::chrono::duration<double, std::milli>(p1 - p0).count();

      auto f1 = Clock::now();
      benchEngine.Tick();
      const double ms =
          std::chrono::duration<double, std::milli>(f1 - f0).count();
      frameMs.push_back(ms);
      allFrames.push_back(ms);
      if (recording)
        rec.Capture(capturedFrame++, (const uint32_t *)target.GetData(),
                    pixels);
    }

    const bench::Stats s = bench::Summarise(frameMs);
    perPage.emplace_back(name, s);
    std::cout << "  " << std::setw(10) << std::left << name << std::right
              << "mean " << s.mean << " ms   median " << s.median << "   p95 "
              << s.p95 << "   sd " << s.stddev << "   "
              << std::setprecision(0) << (s.mean > 0 ? 1000.0 / s.mean : 0.0)
              << " FPS\n"
              << std::setprecision(3);

    // The framebuffer backend ignores alpha: a pixel left non-opaque in the
    // draw target -- a sprite with transparent pixels drawn in NORMAL mode --
    // shows its RGB on the Pi, while the GL backends composite the layer
    // over black and hide it. Caught here, on x86, rather than on the van.
    {
      const uint32_t *px = (const uint32_t *)target.GetData();
      long nonOpaque = 0;
      for (size_t i = 0; i < pixels; i++)
        if ((px[i] >> 24) != 0xFF)
          nonOpaque++;
      if (nonOpaque > 0) {
        nonOpaqueTotal += nonOpaque;
        std::cout << "    ! " << nonOpaque << " pixels with alpha < 255 in the last frame: "
                     "the framebuffer backend shows their RGB (draw the sprite in MASK or ALPHA mode)\n";
      }
    }

    if (!o.breakdown)
      continue;

    double total = pageRender;
    for (double a : acc)
      total += a;

    std::vector<size_t> order(widgets.size());
    for (size_t i = 0; i < order.size(); i++)
      order[i] = i;
    std::sort(order.begin(), order.end(),
              [&](size_t a, size_t b) { return acc[a] > acc[b]; });

    std::cout << std::setprecision(1);
    for (size_t k : order) {
      const double us = acc[k] / o.frames * 1000.0;
      const double pct = total > 0 ? 100.0 * acc[k] / total : 0.0;
      std::cout << "      " << std::setw(26) << std::left << TypeName(widgets[k])
                << std::right << std::setw(8) << us << " us  " << std::setw(5)
                << pct << "%" << (widgets[k]->isVisible ? "" : "  [hidden]")
                << "\n";
    }
    if (pageRender > 0.0)
      std::cout << "      " << std::setw(26) << std::left << "(page itself)"
                << std::right << std::setw(8) << pageRender / o.frames * 1000.0
                << " us  " << std::setw(5)
                << (total > 0 ? 100.0 * pageRender / total : 0.0) << "%\n";
    std::cout << std::setprecision(3) << "\n";
  }

  overall = bench::Summarise(allFrames);
  std::cout << "\n  all pages  mean " << overall.mean << " ms   median "
            << overall.median << "   p95 " << overall.p95 << "\n\n";

  if (!o.dumpPath.empty()) {
    if (!rec.Write(o.dumpPath)) {
      std::cerr << "cannot write " << o.dumpPath << "\n";
      return 1;
    }
    std::cout << "  wrote " << o.dumpPath << "  (" << rec.hashes.size()
              << " frame hashes, " << rec.sampleIdx.size()
              << " full frames)\n\n";
  }

  int verifyStatus = 0;
  if (!o.verifyPath.empty())
    verifyStatus = bench::ReportVerify(o.verifyPath, rec, o.width, o.height,
                                       rec.frames);

  if (!o.jsonOut.empty()) {
    std::ofstream j(o.jsonOut);
    j << std::fixed << std::setprecision(6) << "{\n"
      << "  \"label\": \"" << o.label << "\",\n"
      << "  \"width\": " << o.width << ",\n"
      << "  \"height\": " << o.height << ",\n"
      << "  \"frames\": " << o.frames << ",\n"
      << "  \"pages\": " << pages.size() << ",\n";
    // Per page as well as aggregated: the pages differ by two orders of
    // magnitude, so an aggregate median mostly reports which page happened to
    // contribute the middle sample and moves when any page changes cost.
    for (const auto &pp : perPage)
      j << "  \"page_" << pp.first << "_mean_ms\": " << pp.second.mean
        << ",\n  \"page_" << pp.first << "_median_ms\": " << pp.second.median
        << ",\n";
    j << "  \"frame_mean_ms\": " << overall.mean << ",\n"
      << "  \"frame_median_ms\": " << overall.median << ",\n"
      << "  \"frame_p95_ms\": " << overall.p95 << ",\n"
      << "  \"frame_stddev_ms\": " << overall.stddev << ",\n"
      << "  \"fps\": " << (overall.mean > 0 ? 1000.0 / overall.mean : 0.0)
      << "\n}\n";
    std::cout << "  wrote " << o.jsonOut << "\n\n";
  }

  if (!o.compareWith.empty()) {
    // Per page first: that is the number an optimisation actually moves. The
    // aggregate follows, but on its own it hides a page getting slower while
    // another gets faster.
    std::vector<bench::CompareRow> rows;
    for (const auto &pp : perPage)
      rows.push_back({"page_" + pp.first + "_mean_ms", pp.first, pp.second.mean,
                      true});
    rows.push_back({"frame_mean_ms", "all pages", overall.mean, true});
    if (bench::ReportComparison(o.compareWith, rows) != 0)
      return 1;
  }

  if (nonOpaqueTotal > 0)
    std::cout << "  ! " << nonOpaqueTotal
              << " non-opaque pixels in total: the picture will differ on the framebuffer\n\n";

  return verifyStatus;
}
