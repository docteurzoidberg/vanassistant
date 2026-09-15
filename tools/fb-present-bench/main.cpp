// fb-present-bench -- micro-benchmark of the framebuffer presentation path.
//
// The 2D and 3D benches stop at the draw target: they never touch the device.
// This one does nothing else. It fills a 320x240 draw target once with a
// fixed test card and presents it over and over, timing each way the frame
// can reach /dev/fb0, so that the cost of DisplayFrame() on the Pi is a
// number rather than a guess, and the candidates of the PI_FB plan (§1.3:
// page flipping, intermediate buffer) are compared on the same device, in
// the same run, against the path the app uses today.
//
// It goes through the real engine classes -- LinuxFBGPlatform opens and maps
// the device exactly as the app does, LinuxFBGRenderer::DisplayFrame() is the
// app's own presentation -- and only the alternative passes are written here,
// out of the renderer's public ConvertRow()/DescribeFormat(). The instances
// are the bench's own: PGE's olc::platform / olc::renderer are `static` at
// namespace scope, i.e. private to the library's translation unit, so they
// cannot be reached from here; both classes live in a header and take the
// PGE pointer as a public member, which is all DisplayFrame() needs.
//
// Passes (all ms/frame; the device-format frame is 320x240x2 = 150 KB in
// RGB565):
//   convert-ram   ConvertRow into cached RAM. The conversion alone.
//   convert-fb    ConvertRow straight into the mapped device, no vsync.
//                 Conversion plus write-combined writes: the current path
//                 minus the wait.
//   memcpy-fb     memcpy of a ready-made device-format frame into the
//                 device. Raw write bandwidth to the framebuffer.
//   current       LinuxFBGRenderer::DisplayFrame() as the app calls it,
//                 vsync wait included unless --no-vsync. What the app pays.
//   ram+memcpy    candidate (b): convert into RAM, wait for vsync, memcpy.
//   flip          candidate (a): yres_virtual doubled, convert into the
//                 hidden page, FBIOPAN_DISPLAY. Skipped if the device refuses
//                 the virtual size; the original mode is restored afterwards.
//                 Always last: FBIOPUT_VSCREENINFO makes bcm2708_fb reallocate
//                 the buffer, which blanks the screen and leaves every
//                 earlier mapping pointing at the old one.
//
// --hold N keeps the test card on screen for N seconds (through the current
// path, before the flip pass) so it can be looked at, or captured under QEMU.
//
// Needs a real framebuffer: the Pi, QEMU raspi0, or a Linux console (the
// LINUX_FB flavour) -- never under X11. Timings under QEMU are meaningless
// (TCG, -icount): there it only proves the passes run and the picture is
// right.

#ifndef USE_FBGPLATFORM
#error "fb-present-bench measures the framebuffer platform: build with USE_FBGPLATFORM (BENCH_FB=ON)"
#endif

#include <DrzEngine_PGE.h> // pulls FramebufferPlatform.h under USE_FBGPLATFORM
#include <DrzSerial.h>

#include "../common/bench_common.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>

using namespace drz;
using Clock = std::chrono::steady_clock;

namespace {

struct Options {
  int frames = 300, warmup = 20, hold = 0;
  bool vsync = true;
  std::string only; // one pass by name, empty = all
  std::string jsonOut, compareWith, label;
};

void Usage() {
  std::cout
      << "fb-present-bench [options]\n\n"
         "  --frames N             measured presentations per pass (default 300)\n"
         "  --warmup N             unmeasured presentations per pass (default 20)\n"
         "  --no-vsync             never wait for vsync (current, ram+memcpy, flip)\n"
         "  --hold SEC             keep the test card on screen SEC seconds\n"
         "                         (presented by the current path, before flip)\n"
         "  --pass NAME            run one pass only: convert-ram, convert-fb,\n"
         "                         memcpy-fb, current, ram+memcpy, flip\n"
         "  --json FILE            write results as JSON\n"
         "  --compare FILE         diff against a JSON produced by --json\n"
         "  --label NAME           name this run in the output\n"
         "  --help\n\n"
         "Opens /dev/fb0 through the engine's own framebuffer platform and\n"
         "presents a fixed test card by every path that can reach the device.\n"
         "With vsync on, every waiting pass is quantised to the refresh period\n"
         "(16.7 ms at 60 Hz): compare the non-waiting passes for CPU cost, the\n"
         "waiting ones for what a frame actually costs the app.\n\n"
         "Deltas under 3% are reported as noise, not as a result.\n";
}

// The test card: gradients, a checkerboard and PGE's built-in text, so that
// every converter path has real data and the picture can be judged by eye.
void DrawTestCard(olc::PixelGameEngine &pge, olc::Sprite &target) {
  const int w = target.width, h = target.height;
  for (int y = 0; y < h; y++)
    for (int x = 0; x < w; x++) {
      olc::Pixel p;
      if (y < h / 2) {
        // Left half: R over x, G over y. Right half: blue ramp.
        p = x < w / 2 ? olc::Pixel(uint8_t(x * 255 / (w / 2)),
                                   uint8_t(y * 255 / (h / 2)), 0)
                      : olc::Pixel(0, 0, uint8_t((x - w / 2) * 255 / (w / 2)));
      } else if (y < h * 3 / 4) {
        const bool c = ((x / 8) + (y / 8)) & 1;
        p = c ? olc::Pixel(255, 255, 255) : olc::Pixel(0, 0, 0);
      } else {
        const uint8_t g = uint8_t(x * 255 / w);
        p = olc::Pixel(g, g, g);
      }
      target.SetPixel(x, y, p);
    }
  pge.DrawString(8, h * 3 / 4 + 8, "fb-present-bench", olc::Pixel(255, 255, 0), 2);
  pge.DrawString(8, h * 3 / 4 + 28, "320x240 test card", olc::Pixel(0, 255, 255), 1);
}

struct Device {
  int fd = -1;
  uint8_t *mapped = nullptr;
  size_t mappedLen = 0;
  fb_var_screeninfo vinfo{};
  fb_fix_screeninfo finfo{};
  LinuxFBGRenderer::Format format;
  bool vsyncWorks = true;

  uint8_t *Front() const {
    return mapped + vinfo.yoffset * finfo.line_length +
           vinfo.xoffset * format.bytesPerPixel;
  }

  // Same policy as the renderer: try once, give up for good if it fails.
  void WaitVsync() {
    if (!vsyncWorks)
      return;
#ifdef FBIO_WAITFORVSYNC
    uint32_t dummy = 0;
    if (ioctl(fd, FBIO_WAITFORVSYNC, &dummy) == -1) {
      std::cout << "  FBIO_WAITFORVSYNC not supported on this device: the "
                   "waiting passes will not wait\n";
      vsyncWorks = false;
    }
#else
    vsyncWorks = false;
#endif
  }
};

struct PassResult {
  std::string name;
  bench::Stats stats;
  bool ran = false;
  std::string note;
};

PassResult RunPass(const std::string &name, const Options &o,
                   const std::function<void()> &present) {
  PassResult r;
  r.name = name;
  for (int i = 0; i < o.warmup; i++)
    present();
  std::vector<double> ms;
  ms.reserve(o.frames);
  for (int i = 0; i < o.frames; i++) {
    const auto t0 = Clock::now();
    present();
    ms.push_back(std::chrono::duration<double, std::milli>(Clock::now() - t0).count());
  }
  r.stats = bench::Summarise(ms);
  r.ran = true;
  return r;
}

std::string JsonKey(const std::string &pass) {
  std::string k = pass;
  for (char &c : k)
    if (c == '-' || c == '+')
      c = '_';
  return k + "_median_ms";
}

} // namespace

int main(int argc, char **argv) {
  Options o;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) {
        std::cerr << a << " needs a value\n";
        std::exit(1);
      }
      return argv[++i];
    };
    if (a == "--frames")
      o.frames = std::atoi(next().c_str());
    else if (a == "--warmup")
      o.warmup = std::atoi(next().c_str());
    else if (a == "--no-vsync")
      o.vsync = false;
    else if (a == "--hold")
      o.hold = std::atoi(next().c_str());
    else if (a == "--pass")
      o.only = next();
    else if (a == "--json")
      o.jsonOut = next();
    else if (a == "--compare")
      o.compareWith = next();
    else if (a == "--label")
      o.label = next();
    else if (a == "--help") {
      Usage();
      return 0;
    } else {
      std::cerr << "unknown option " << a << "\n";
      Usage();
      return 1;
    }
  }
  if (o.frames <= 0) {
    std::cerr << "--frames must be positive\n";
    return 1;
  }

  // The renderer reads this once, in CreateDevice(); it has to be in place
  // before the engine opens the device.
  if (!o.vsync)
    setenv("DRZENGINE_FB_NO_VSYNC", "1", 1);

  // The engine, without an app, for a PGE instance to own the draw target;
  // Start() would open the device and run the loop, both are done by hand
  // below on instances of our own (see the header comment).
  const int w = 320, h = 240;
  auto engine = std::make_unique<DrzEngine_PGE>(w, h, 1);
  DrzSerial::Set(nullptr);
  if (!engine->pge->Construct(w, h, 1, 1)) {
    std::cerr << "PGE Construct failed\n";
    return 1;
  }
  olc::Sprite target(w, h);
  engine->pge->SetDrawTarget(&target);
  // DrawString() needs the built-in font sheet, which PGE only builds in
  // Start() (olc_PrepareEngine); its decal goes through the renderer's
  // CreateTexture(), a no-op on this platform.
  engine->pge->olc_ConstructFontSheet();
  DrawTestCard(*engine->pge, target);

  LinuxFBGPlatform fbPlatform;
  LinuxFBGRenderer fbRenderer;
  fbPlatform.ptrPGE = engine->pge;
  fbRenderer.ptrPGE = engine->pge;
  auto *platform = &fbPlatform;
  auto *renderer = &fbRenderer;
  if (platform->ApplicationStartUp() != olc::rcode::OK) {
    std::cerr << "cannot open /dev/fb0 (fbg_fbdevSetup failed)\n";
    return 1;
  }
  if (renderer->CreateDevice({platform}, false, o.vsync) != olc::rcode::OK) {
    std::cerr << "CreateDevice failed\n";
    return 1;
  }

  // The device as the platform mapped it; the alternative passes write
  // through the same mapping.
  Device dev;
  {
    auto *ctx = static_cast<struct _fbg_fbdev_context *>(
        platform->GetFrameBufferInstance()->user_context);
    dev.fd = ctx->fd;
    dev.mapped = ctx->buffer;
    dev.mappedLen = ctx->finfo.smem_len;
    dev.vinfo = ctx->vinfo;
    dev.finfo = ctx->finfo;
    dev.format = LinuxFBGRenderer::DescribeFormat(dev.vinfo);
    dev.vsyncWorks = o.vsync;
  }
  const int fw = std::min(w, (int)dev.vinfo.xres);
  const int fh = std::min(h, (int)dev.vinfo.yres);
  const int pitch = (int)dev.finfo.line_length;
  const bool aligned = (reinterpret_cast<uintptr_t>(dev.Front()) % 4 == 0) && (pitch % 4 == 0);
  const size_t frameBytes = (size_t)pitch * fh;

  std::cout << "\n  fb-present-bench" << (o.label.empty() ? "" : "  [" + o.label + "]") << "\n"
            << "  device     /dev/fb0  " << dev.vinfo.xres << "x" << dev.vinfo.yres
            << " (virtual " << dev.vinfo.xres_virtual << "x" << dev.vinfo.yres_virtual << ")  "
            << dev.vinfo.bits_per_pixel << " bpp, "
            << (dev.format.layout == LinuxFBGRenderer::Layout::RGB565 ? "RGB565"
                : dev.format.layout == LinuxFBGRenderer::Layout::XRGB8888 ? "XRGB8888" : "generic layout")
            << ", line " << pitch << " bytes, " << dev.finfo.smem_len << " bytes mapped\n"
            << "  frame      " << fw << "x" << fh << " = " << frameBytes << " bytes per presentation\n"
            << "  frames     " << o.frames << " measured, " << o.warmup << " warmup, per pass;  vsync "
            << (o.vsync ? "on" : "off (--no-vsync)") << "\n\n";

  const olc::Pixel *src = target.GetData();
  std::vector<uint8_t> ram(frameBytes + 64);
  uint8_t *ramFrame = ram.data();
  // 4-byte aligned like the device mapping, so ConvertRow takes the same path.
  while (reinterpret_cast<uintptr_t>(ramFrame) % 4)
    ramFrame++;

  auto convertTo = [&](uint8_t *dst) {
    for (int y = 0; y < fh; y++)
      LinuxFBGRenderer::ConvertRow(src + y * w, dst + y * pitch, fw, dev.format, aligned);
  };
  convertTo(ramFrame); // the ready-made frame memcpy-fb copies

  auto wants = [&](const std::string &n) { return o.only.empty() || o.only == n; };
  std::vector<PassResult> results;

  if (wants("convert-ram"))
    results.push_back(RunPass("convert-ram", o, [&] { convertTo(ramFrame); }));
  if (wants("convert-fb"))
    results.push_back(RunPass("convert-fb", o, [&] { convertTo(dev.Front()); }));
  if (wants("memcpy-fb"))
    results.push_back(RunPass("memcpy-fb", o, [&] { std::memcpy(dev.Front(), ramFrame, frameBytes); }));
  if (wants("current"))
    results.push_back(RunPass("current", o, [&] { renderer->DisplayFrame(); }));
  if (wants("ram+memcpy"))
    results.push_back(RunPass("ram+memcpy", o, [&] {
      convertTo(ramFrame);
      dev.WaitVsync();
      std::memcpy(dev.Front(), ramFrame, frameBytes);
    }));

  if (o.hold > 0) {
    renderer->DisplayFrame();
    std::cout << "  hold: test card on screen for " << o.hold << " s" << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(o.hold));
  }

  if (wants("flip")) {
    PassResult r;
    r.name = "flip";
    fb_var_screeninfo orig = dev.vinfo, dbl = dev.vinfo;
    dbl.yres_virtual = dev.vinfo.yres * 2;
    dbl.yoffset = 0;
    if (ioctl(dev.fd, FBIOPUT_VSCREENINFO, &dbl) == -1) {
      r.note = "device refuses yres_virtual = 2 x yres (FBIOPUT_VSCREENINFO)";
    } else {
      // The allocation may have moved or grown: re-read and remap for the
      // pass, through a mapping of our own.
      fb_var_screeninfo v{};
      fb_fix_screeninfo f{};
      ioctl(dev.fd, FBIOGET_VSCREENINFO, &v);
      ioctl(dev.fd, FBIOGET_FSCREENINFO, &f);
      if (v.yres_virtual < dev.vinfo.yres * 2) {
        r.note = "device kept yres_virtual = " + std::to_string(v.yres_virtual) + ", no hidden page";
      } else {
        uint8_t *map = static_cast<uint8_t *>(
            mmap(nullptr, f.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, dev.fd, 0));
        if (map == MAP_FAILED) {
          r.note = "cannot map the doubled framebuffer";
        } else {
          const size_t pageBytes = (size_t)f.line_length * v.yres;
          uint32_t page = 0;
          r = RunPass("flip", o, [&] {
            page ^= 1;
            uint8_t *hidden = map + page * pageBytes;
            for (int y = 0; y < fh; y++)
              LinuxFBGRenderer::ConvertRow(src + y * w, hidden + y * f.line_length, fw, dev.format,
                                           (reinterpret_cast<uintptr_t>(hidden) % 4 == 0) && (f.line_length % 4 == 0));
            v.yoffset = page * v.yres;
            dev.WaitVsync();
            ioctl(dev.fd, FBIOPAN_DISPLAY, &v);
          });
          munmap(map, f.smem_len);
        }
      }
      ioctl(dev.fd, FBIOPUT_VSCREENINFO, &orig); // leave the device as found
    }
    results.push_back(r);
  }

  std::cout << std::fixed << std::setprecision(3);
  for (const PassResult &r : results) {
    std::cout << "  " << std::setw(12) << std::left << r.name << std::right;
    if (!r.ran) {
      std::cout << "  skipped: " << r.note << "\n";
      continue;
    }
    std::cout << "  mean " << std::setw(7) << r.stats.mean << " ms   median " << std::setw(7) << r.stats.median
              << "   min " << std::setw(7) << r.stats.min << "   p95 " << std::setw(7) << r.stats.p95
              << "   sd " << r.stats.stddev << "\n";
  }
  std::cout << "\n";

  if (!o.compareWith.empty()) {
    std::vector<bench::CompareRow> rows;
    for (const PassResult &r : results)
      if (r.ran)
        rows.push_back({JsonKey(r.name), r.name, r.stats.median, true});
    bench::ReportComparison(o.compareWith, rows);
  }

  if (!o.jsonOut.empty()) {
    std::ofstream j(o.jsonOut);
    j << std::fixed << std::setprecision(6) << "{\n"
      << "  \"label\": \"" << o.label << "\",\n"
      << "  \"device\": \"" << dev.vinfo.xres << "x" << dev.vinfo.yres << "x" << dev.vinfo.bits_per_pixel << "\",\n"
      << "  \"line_length\": " << pitch << ",\n"
      << "  \"frames\": " << o.frames << ",\n"
      << "  \"vsync\": " << (o.vsync ? "true" : "false");
    for (const PassResult &r : results) {
      if (!r.ran)
        continue;
      const std::string k = JsonKey(r.name);
      j << ",\n  \"" << k << "\": " << r.stats.median
        << ",\n  \"" << k.substr(0, k.size() - 10) << "_mean_ms\": " << r.stats.mean;
    }
    j << "\n}\n";
    std::cout << "  wrote " << o.jsonOut << "\n\n";
  }

  platform->ApplicationCleanUp();
  return 0;
}
