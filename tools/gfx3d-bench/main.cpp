// gfx3d-bench -- headless benchmark for the drzengine GFX3D pipeline.
//
// Why this exists next to obj-viewer: obj-viewer is an interactive X11 app that
// runs until you close it, times nothing, and advances its rotation from the
// wall clock, so two runs never render the same frames. None of that can be
// driven or compared from a script.
//
// This tool drives the very same GFX3D::PipeLine, but against a headless
// IDrzGraphics that writes into a plain framebuffer array. No display, fixed
// frame count, deterministic camera path, machine-readable output. It measures
// the engine and nothing else -- no X11 present, no window manager.
//
// The headless backend implements DrawPixel for real (bounds check plus a
// store) rather than making it a no-op: the rasteriser issues one virtual call
// and one write per pixel, and that traffic is exactly what an optimisation
// pass would be trying to reduce. A no-op would flatter the numbers.

#include <DrzGraphics.h>
#include <gfx3d.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace drz;
using Clock = std::chrono::steady_clock;

// ---------------------------------------------------------------- backend ---

class BenchGfx : public IDrzGraphics {
public:
  BenchGfx(int w, int h) : w(w), h(h), fb((size_t)w * h, Color(0, 0, 0)) {}

  long pixelsDrawn = 0;
  long pixelsRejected = 0;

  void ResetCounters() {
    pixelsDrawn = 0;
    pixelsRejected = 0;
  }

  void Clear(Color c) override { std::fill(fb.begin(), fb.end(), c); }

  bool DrawPixel(int x, int y, Color c) override {
    if (x < 0 || x >= w || y < 0 || y >= h) {
      pixelsRejected++;
      return false;
    }
    fb[(size_t)y * w + x] = c;
    pixelsDrawn++;
    return true;
  }

  // Off by default so the measured path is the one every real backend uses.
  // --direct turns it on to price the per-pixel virtual call.
  bool allowDirect = false;
  Color *GetPixelBuffer() override { return allowDirect ? fb.data() : nullptr; }

  int GetScreenWidth() override { return w; }
  int GetScreenHeight() override { return h; }

  // Unused by the 3D pipeline, but IDrzGraphics is abstract.
  void LoadFont(const std::string &, font *) override {}
  void SetPaintMode(Mode) override {}
  void SetFont(font *) override {}
  void SetFont(std::string) override {}
  void DrawLine(int, int, int, int, Color) override {}
  void DrawRect(int, int, int, int, Color) override {}
  void DrawTriangle(int, int, int, int, int, int, Color) override {}
  void DrawText(std::string, int, int, Color) override {}
  void DrawSprite(int, int, Sprite *) override {}
  void DrawPartialSprite(int, int, Sprite *, int, int, int, int) override {}
  void DrawPartialSprite(vi2d, Sprite *, vi2d, vi2d) override {}
  void FillRect(int, int, int, int, Color) override {}
  void FillCircle(int, int, int, Color) override {}
  void FillTriangle(int, int, int, int, int, int, Color) override {}
  rect GetTextBounds(const std::string &, int, int) override {
    return {0, 0, 0, 0};
  }

  int w, h;
  std::vector<Color> fb;
};

// ------------------------------------------------------------------- mesh ---

static bool LoadOBJ(const std::string &path, GFX3D::mesh &mesh) {
  std::ifstream f(path);
  if (!f.is_open())
    return false;

  std::vector<GFX3D::vec3d> verts;
  std::string line;
  while (std::getline(f, line)) {
    if (line.rfind("v ", 0) == 0) {
      std::stringstream s(line.substr(2));
      GFX3D::vec3d v;
      s >> v.x >> v.y >> v.z;
      v.w = 1.0f;
      verts.push_back(v);
    } else if (line.rfind("f ", 0) == 0) {
      // Accepts "f a b c", "f a/t b/t c/t" and "f a/t/n ...": only the vertex
      // index of each triple matters here.
      std::stringstream s(line.substr(2));
      std::string tok;
      std::vector<int> idx;
      while (s >> tok) {
        size_t slash = tok.find('/');
        if (slash != std::string::npos)
          tok = tok.substr(0, slash);
        idx.push_back(std::stoi(tok));
      }
      // Fan-triangulate anything with more than three corners.
      for (size_t k = 2; k < idx.size(); k++) {
        int a = idx[0], b = idx[k - 1], c = idx[k];
        auto res = [&](int i) {
          return i > 0 ? i - 1 : (int)verts.size() + i;
        };
        GFX3D::triangle tri;
        tri.p[0] = verts[res(a)];
        tri.p[1] = verts[res(b)];
        tri.p[2] = verts[res(c)];
        tri.t[0] = tri.t[1] = tri.t[2] = {0.0f, 0.0f, 0.0f};
        tri.col[0] = tri.col[1] = tri.col[2] = drz::WHITE;
        mesh.tris.push_back(tri);
      }
    }
  }
  return !mesh.tris.empty();
}

// ------------------------------------------------------------------ stats ---

struct Stats {
  double mean = 0, median = 0, min = 0, max = 0, p95 = 0, stddev = 0;
};

static Stats Summarise(std::vector<double> v) {
  Stats s;
  if (v.empty())
    return s;
  std::sort(v.begin(), v.end());
  s.min = v.front();
  s.max = v.back();
  s.median = v[v.size() / 2];
  s.p95 = v[(size_t)(v.size() * 0.95) < v.size() ? (size_t)(v.size() * 0.95)
                                                 : v.size() - 1];
  double sum = 0;
  for (double x : v)
    sum += x;
  s.mean = sum / v.size();
  double acc = 0;
  for (double x : v)
    acc += (x - s.mean) * (x - s.mean);
  s.stddev = std::sqrt(acc / v.size());
  return s;
}

// ------------------------------------------------------------------ image ---

// An optimisation that speeds the pipeline up but changes what it draws is a
// regression, not a win. --dump records what the renderer produced; --verify
// re-renders and diffs against that recording, so every timing claim can be
// paired with proof the picture did not move.
//
// Every measured frame contributes a hash, which catches any change at all.
// A handful of whole frames are stored as well, so when the hashes do differ
// the diff can say by how much -- reordering float operations legitimately
// moves a few least-significant bits, while a broken cull or depth test moves
// thousands of pixels.

static const char kImgMagic[8] = {'G', '3', 'D', 'I', 'M', 'G', 1, 0};
static const int kSamples = 8;

static uint64_t HashFrame(const std::vector<Color> &fb) {
  uint64_t h = 1469598103934665603ull; // FNV-1a
  for (const Color &c : fb) {
    uint32_t v = c.n;
    for (int i = 0; i < 4; i++) {
      h ^= (uint8_t)(v >> (i * 8));
      h *= 1099511628211ull;
    }
  }
  return h;
}

struct ImageRecord {
  int w = 0, h = 0, frames = 0;
  std::vector<uint64_t> hashes;
  std::vector<int> sampleIdx;
  std::vector<std::vector<Color>> samples;

  bool Write(const std::string &path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open())
      return false;
    int n = (int)sampleIdx.size();
    f.write(kImgMagic, 8);
    f.write((const char *)&w, 4);
    f.write((const char *)&h, 4);
    f.write((const char *)&frames, 4);
    f.write((const char *)&n, 4);
    f.write((const char *)hashes.data(), (std::streamsize)hashes.size() * 8);
    f.write((const char *)sampleIdx.data(), (std::streamsize)n * 4);
    for (const auto &s : samples)
      f.write((const char *)s.data(), (std::streamsize)s.size() * 4);
    return f.good();
  }

  bool Read(const std::string &path, std::string &err) {
    std::ifstream f(path, std::ios::binary);
    if (!f.is_open()) {
      err = "cannot open " + path;
      return false;
    }
    char magic[8];
    f.read(magic, 8);
    if (memcmp(magic, kImgMagic, 8) != 0) {
      err = path + " is not a gfx3d-bench recording";
      return false;
    }
    int n = 0;
    f.read((char *)&w, 4);
    f.read((char *)&h, 4);
    f.read((char *)&frames, 4);
    f.read((char *)&n, 4);
    if (w <= 0 || h <= 0 || frames <= 0 || n < 0 || n > 1024) {
      err = path + " is corrupt";
      return false;
    }
    hashes.resize(frames);
    sampleIdx.resize(n);
    f.read((char *)hashes.data(), (std::streamsize)frames * 8);
    f.read((char *)sampleIdx.data(), (std::streamsize)n * 4);
    samples.assign(n, std::vector<Color>((size_t)w * h));
    for (auto &s : samples)
      f.read((char *)s.data(), (std::streamsize)s.size() * 4);
    if (!f)
      err = path + " ended early";
    return (bool)f;
  }
};

// Which measured frames get stored whole.
static bool IsSampleFrame(int i, int frames) {
  if (frames <= kSamples)
    return true;
  return i % (frames / kSamples) == 0 && i / (frames / kSamples) < kSamples;
}

// ------------------------------------------------------------------- args ---

struct Options {
  std::string model;
  int width = 320, height = 240;
  int frames = 1000, warmup = 100;
  uint32_t flags = GFX3D::RENDER_FLAT | GFX3D::RENDER_DEPTH |
                   GFX3D::RENDER_LIGHTS | GFX3D::RENDER_CULL_CW;
  std::string flagsLabel = "flat,depth,lights,cull_cw";
  std::string jsonOut, compareWith, label;
  std::string dumpPath, verifyPath;
  bool direct = false;
};

static void Usage() {
  std::cout
      << "gfx3d-bench <model.obj> [options]\n\n"
         "  --width N --height N   render target size (default 320x240)\n"
         "  --frames N             measured frames (default 1000)\n"
         "  --warmup N             unmeasured warmup frames (default 100)\n"
         "  --flags a,b,c          wire,flat,textured,depth,lights,cull_cw,\n"
         "                         cull_ccw (default flat,depth,lights,cull_cw)\n"
         "  --json FILE            write results as JSON\n"
         "  --compare FILE         diff against a JSON produced by --json\n"
         "  --label NAME           name this run in the output\n"
         "  --direct               let the rasteriser write the pixel buffer\n"
         "                         directly instead of calling DrawPixel\n"
         "  --dump FILE            record the rendered frames as a\n"
         "                         reference image set\n"
         "  --verify FILE          re-render and diff against such a\n"
         "                         recording; reports changed pixels\n"
         "  --help\n\n"
         "The camera path is a full turn split evenly across --frames, so two\n"
         "runs with the same arguments render byte-identical work and are\n"
         "directly comparable.\n\n"
         "Run-to-run spread of the frame median on this machine is ~3% at the\n"
         "default 1000 frames (~8% at 240), so --compare flags anything under\n"
         "3% as noise. Treat a smaller delta as unmeasured, not as a win.\n";
}

static bool ParseFlags(const std::string &spec, uint32_t &out) {
  out = 0;
  std::stringstream s(spec);
  std::string t;
  while (std::getline(s, t, ',')) {
    if (t == "wire")
      out |= GFX3D::RENDER_WIRE;
    else if (t == "flat")
      out |= GFX3D::RENDER_FLAT;
    else if (t == "textured")
      out |= GFX3D::RENDER_TEXTURED;
    else if (t == "depth")
      out |= GFX3D::RENDER_DEPTH;
    else if (t == "lights")
      out |= GFX3D::RENDER_LIGHTS;
    else if (t == "cull_cw")
      out |= GFX3D::RENDER_CULL_CW;
    else if (t == "cull_ccw")
      out |= GFX3D::RENDER_CULL_CCW;
    else if (!t.empty()) {
      std::cerr << "unknown render flag: " << t << "\n";
      return false;
    }
  }
  return true;
}

// Minimal reader for the flat JSON this tool writes itself.
static bool ReadJsonNumber(const std::string &body, const std::string &key,
                           double &out) {
  size_t k = body.find("\"" + key + "\"");
  if (k == std::string::npos)
    return false;
  size_t colon = body.find(':', k);
  if (colon == std::string::npos)
    return false;
  try {
    out = std::stod(body.substr(colon + 1));
  } catch (...) {
    return false;
  }
  return true;
}

// ------------------------------------------------------------------- main ---

int main(int argc, char **argv) {
  Options o;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    auto next = [&]() -> std::string {
      return (i + 1 < argc) ? argv[++i] : std::string();
    };
    if (a == "--help" || a == "-h") {
      Usage();
      return 0;
    } else if (a == "--width")
      o.width = std::stoi(next());
    else if (a == "--height")
      o.height = std::stoi(next());
    else if (a == "--frames")
      o.frames = std::stoi(next());
    else if (a == "--warmup")
      o.warmup = std::stoi(next());
    else if (a == "--flags") {
      o.flagsLabel = next();
      if (!ParseFlags(o.flagsLabel, o.flags))
        return 1;
    } else if (a == "--json")
      o.jsonOut = next();
    else if (a == "--compare")
      o.compareWith = next();
    else if (a == "--direct")
      o.direct = true;
    else if (a == "--dump")
      o.dumpPath = next();
    else if (a == "--verify")
      o.verifyPath = next();
    else if (a == "--label")
      o.label = next();
    else if (!a.empty() && a[0] == '-') {
      std::cerr << "unknown option: " << a << "\n";
      return 1;
    } else
      o.model = a;
  }

  if (o.model.empty()) {
    Usage();
    return 1;
  }
  if (o.frames < 1) {
    std::cerr << "--frames must be >= 1\n";
    return 1;
  }
  if (o.label.empty())
    o.label = o.model.substr(o.model.find_last_of("/\\") + 1);

  GFX3D::mesh mesh;
  if (!LoadOBJ(o.model, mesh)) {
    std::cerr << "failed to load model: " << o.model << "\n";
    return 1;
  }

  BenchGfx gfx(o.width, o.height);
  gfx.allowDirect = o.direct;
  DrzGraphics::Set(&gfx); // PipeLine's constructor reads the singleton
  GFX3D::ConfigureDisplay(&gfx);

  GFX3D::PipeLine renderer;
  renderer.SetProjection(90.0f, (float)o.height / (float)o.width, 0.1f, 1000.0f,
                         0.0f, 0.0f, (float)o.width, (float)o.height);

  GFX3D::vec3d vCamera = {0, 0, -3, 1}, vUp = {0, 1, 0, 1},
               vLookDir = {0, 0, 1, 1}, vLight = {0, 0, -1, 1};
  GFX3D::vec3d vTarget = GFX3D::Math::Vec_Add(vCamera, vLookDir);
  renderer.SetCamera(vCamera, vTarget, vUp);
  renderer.SetLightSource(0, GFX3D::LIGHTS::LIGHT_DIRECTIONAL, drz::WHITE,
                          {0, 0, 0}, vLight);

  std::vector<double> frameMs, clearMs, renderMs;
  frameMs.reserve(o.frames);
  long trisRasterised = 0;
  long pixelsTotal = 0, pixelsRejectedTotal = 0;

  const bool recording = !o.dumpPath.empty() || !o.verifyPath.empty();
  ImageRecord rec;
  rec.w = o.width;
  rec.h = o.height;
  rec.frames = o.frames;
  if (recording)
    rec.hashes.reserve(o.frames);

  const int total = o.warmup + o.frames;
  for (int f = 0; f < total; f++) {
    const bool measured = f >= o.warmup;
    // Deterministic: one full turn spread over the measured frames, so the
    // same arguments always submit the same geometry.
    const float theta =
        6.283185307f * (float)(measured ? f - o.warmup : f) / (float)o.frames;
    GFX3D::mat4x4 matWorld = GFX3D::Math::Mat_MakeRotationY(theta);

    if (measured)
      gfx.ResetCounters();

    auto t0 = Clock::now();
    gfx.Clear(drz::BLACK);
    GFX3D::ClearDepth();
    auto t1 = Clock::now();
    renderer.SetTransform(matWorld);
    uint32_t n = renderer.Render(mesh.tris, o.flags);
    auto t2 = Clock::now();

    if (measured) {
      auto ms = [](Clock::time_point a, Clock::time_point b) {
        return std::chrono::duration<double, std::milli>(b - a).count();
      };
      clearMs.push_back(ms(t0, t1));
      renderMs.push_back(ms(t1, t2));
      frameMs.push_back(ms(t0, t2));
      trisRasterised += n;
      pixelsTotal += gfx.pixelsDrawn;
      pixelsRejectedTotal += gfx.pixelsRejected;
      // Captured outside the timed region so recording does not skew results.
      if (recording) {
        const int mf = f - o.warmup;
        rec.hashes.push_back(HashFrame(gfx.fb));
        if (IsSampleFrame(mf, o.frames)) {
          rec.sampleIdx.push_back(mf);
          rec.samples.push_back(gfx.fb);
        }
      }
    }
  }

  Stats fs = Summarise(frameMs), cs = Summarise(clearMs),
        rs = Summarise(renderMs);
  const double fps = fs.mean > 0 ? 1000.0 / fs.mean : 0.0;
  const double avgTris = (double)trisRasterised / o.frames;
  const double avgPixels = (double)pixelsTotal / o.frames;
  const double trisPerSec = rs.mean > 0 ? avgTris / (rs.mean / 1000.0) : 0.0;

  std::cout << std::fixed << std::setprecision(3);
  std::cout << "\n  model      " << o.model << "  (" << mesh.tris.size()
            << " triangles submitted)\n"
              "  target     "
            << o.width << "x" << o.height << "   flags: " << o.flagsLabel
            << "\n  frames     " << o.frames << " measured, " << o.warmup
            << " warmup\n\n";
  std::cout << "  frame time   mean " << fs.mean << " ms   median " << fs.median
            << "   min " << fs.min << "   max " << fs.max << "   p95 " << fs.p95
            << "   sd " << fs.stddev << "\n";
  std::cout << "    clear      mean " << cs.mean << " ms\n";
  std::cout << "    render     mean " << rs.mean << " ms\n\n";
  std::cout << std::setprecision(1);
  std::cout << "  FPS        " << fps << "\n";
  std::cout << "  triangles  " << avgTris << " rasterised/frame   "
            << trisPerSec / 1000.0 << "k tris/s\n";
  std::cout << "  pixels     " << avgPixels << " drawn/frame";
  if (pixelsRejectedTotal)
    std::cout << "   (" << (double)pixelsRejectedTotal / o.frames
              << " rejected out of bounds)";
  std::cout << "\n\n";

  if (!o.jsonOut.empty()) {
    std::ofstream j(o.jsonOut);
    j << std::fixed << std::setprecision(6) << "{\n"
      << "  \"label\": \"" << o.label << "\",\n"
      << "  \"model\": \"" << o.model << "\",\n"
      << "  \"width\": " << o.width << ",\n"
      << "  \"height\": " << o.height << ",\n"
      << "  \"flags\": \"" << o.flagsLabel << "\",\n"
      << "  \"frames\": " << o.frames << ",\n"
      << "  \"frame_mean_ms\": " << fs.mean << ",\n"
      << "  \"frame_median_ms\": " << fs.median << ",\n"
      << "  \"frame_min_ms\": " << fs.min << ",\n"
      << "  \"frame_max_ms\": " << fs.max << ",\n"
      << "  \"frame_p95_ms\": " << fs.p95 << ",\n"
      << "  \"frame_stddev_ms\": " << fs.stddev << ",\n"
      << "  \"clear_mean_ms\": " << cs.mean << ",\n"
      << "  \"render_mean_ms\": " << rs.mean << ",\n"
      << "  \"fps\": " << fps << ",\n"
      << "  \"tris_per_frame\": " << avgTris << ",\n"
      << "  \"pixels_per_frame\": " << avgPixels << "\n}\n";
    std::cout << "  wrote " << o.jsonOut << "\n\n";
  }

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
  if (!o.verifyPath.empty()) {
    ImageRecord ref;
    std::string err;
    if (!ref.Read(o.verifyPath, err)) {
      std::cerr << err << "\n";
      return 1;
    }
    if (ref.w != o.width || ref.h != o.height || ref.frames != o.frames) {
      std::cerr << "  recording is " << ref.w << "x" << ref.h << " over "
                << ref.frames << " frames; this run is " << o.width << "x"
                << o.height << " over " << o.frames
                << ".\n  Re-run --verify with the same geometry.\n\n";
      return 1;
    }

    int framesDiffering = 0;
    for (int i = 0; i < o.frames; i++)
      if (ref.hashes[i] != rec.hashes[i])
        framesDiffering++;

    long pixelsDiffering = 0, pixelsCompared = 0;
    int maxDelta = 0;
    for (size_t k = 0; k < ref.samples.size() && k < rec.samples.size(); k++) {
      const auto &a = ref.samples[k];
      const auto &b = rec.samples[k];
      for (size_t i = 0; i < a.size() && i < b.size(); i++) {
        pixelsCompared++;
        if (a[i].n == b[i].n)
          continue;
        pixelsDiffering++;
        int d = std::max(std::max(std::abs((int)a[i].r - (int)b[i].r),
                                  std::abs((int)a[i].g - (int)b[i].g)),
                         std::abs((int)a[i].b - (int)b[i].b));
        maxDelta = std::max(maxDelta, d);
      }
    }

    std::cout << std::setprecision(4);
    std::cout << "  verify     against " << o.verifyPath << "\n";
    if (framesDiffering == 0) {
      std::cout << "    identical: all " << o.frames
                << " frames hash the same.\n\n";
    } else {
      const double pctFrames = 100.0 * framesDiffering / o.frames;
      const double pctPixels =
          pixelsCompared ? 100.0 * pixelsDiffering / pixelsCompared : 0.0;
      std::cout << "    CHANGED: " << framesDiffering << "/" << o.frames
                << " frames (" << pctFrames << "%) differ\n"
                << "    sampled " << ref.samples.size() << " full frames: "
                << pixelsDiffering << " of " << pixelsCompared << " pixels ("
                << pctPixels << "%) differ, max channel delta " << maxDelta
                << "\n";
      if (maxDelta <= 1)
        std::cout << "    delta of 1 is float rounding, not a visible "
                     "change.\n\n";
      else
        std::cout << "    a delta above 1 means the picture actually moved. "
                     "Investigate before\n    keeping the change.\n\n";
      verifyStatus = 2;
    }
  }

  if (!o.compareWith.empty()) {
    std::ifstream b(o.compareWith);
    if (!b.is_open()) {
      std::cerr << "cannot open baseline: " << o.compareWith << "\n";
      return 1;
    }
    std::stringstream ss;
    ss << b.rdbuf();
    const std::string body = ss.str();

    struct Row {
      const char *key;
      const char *name;
      double now;
      bool lowerIsBetter;
    };
    const Row rows[] = {
        {"frame_median_ms", "frame median", fs.median, true},
        {"frame_mean_ms", "frame mean", fs.mean, true},
        {"render_mean_ms", "render mean", rs.mean, true},
        {"frame_p95_ms", "frame p95", fs.p95, true},
        {"fps", "FPS", fps, false},
    };

    // Measured by re-running identical code: the frame median moves by about
    // this much between runs at the default frame count. Anything smaller is
    // not a result.
    constexpr double kNoiseFloorPct = 3.0;

    std::cout << "  vs baseline " << o.compareWith << "  (deltas under "
              << (int)kNoiseFloorPct << "% are within run-to-run noise)\n";
    std::cout << std::setprecision(3);
    for (const Row &r : rows) {
      double base;
      if (!ReadJsonNumber(body, r.key, base) || base == 0)
        continue;
      const double delta = (r.now - base) / base * 100.0;
      const bool better = r.lowerIsBetter ? (delta < 0) : (delta > 0);
      std::cout << "    " << std::setw(13) << std::left << r.name << std::right
                << std::setw(10) << base << "  ->" << std::setw(10) << r.now
                << "   " << std::showpos << std::setprecision(1) << delta
                << "%" << std::noshowpos << std::setprecision(3)
                << (std::abs(delta) < kNoiseFloorPct ? "  (noise)"
                                          : (better ? "  better" : "  WORSE"))
                << "\n";
    }
    std::cout << "\n";
  }

  // Non-zero when --verify found the picture changed, so a build script can
  // refuse an optimisation that altered the output.
  return verifyStatus;
}
