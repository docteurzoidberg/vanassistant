#pragma once

// Measurement plumbing shared by the benchmark tools in this directory.
//
// gfx3d-bench measures the 3D pipeline and widget-bench measures the widget
// system, but a benchmark is only worth what its statistics and its proof of
// correctness are worth, and those are the same problem in both cases. Keeping
// one copy means a fix to the noise floor or the image diff reaches both tools
// instead of drifting between two pasted versions.
//
// Header-only on purpose: these are small, and neither tool should need a
// library target to use them.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

namespace bench {

// --------------------------------------------------------------- statistics

struct Stats {
  double mean = 0, median = 0, min = 0, max = 0, p95 = 0, stddev = 0;
};

inline Stats Summarise(std::vector<double> v) {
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

// -------------------------------------------------------------------- image

// An optimisation that speeds a renderer up but changes what it draws is a
// regression, not a win. A recording holds a hash of every measured frame,
// which catches any change at all, plus a handful of whole frames, which say
// by how much: reordering float operations legitimately moves a few
// least-significant bits, while a broken cull or clip moves thousands of
// pixels.
//
// Pixels are passed as raw 32-bit words because the two tools hold them in
// different types -- drz::Color here, olc::Pixel there -- that are both
// 4-byte unions over a uint32_t.

inline constexpr int kSamples = 8;

inline uint64_t HashPixels(const uint32_t *px, size_t n) {
  uint64_t h = 1469598103934665603ull; // FNV-1a
  for (size_t i = 0; i < n; i++) {
    uint32_t v = px[i];
    for (int b = 0; b < 4; b++) {
      h ^= (uint8_t)(v >> (b * 8));
      h *= 1099511628211ull;
    }
  }
  return h;
}

// Which measured frames get stored whole.
inline bool IsSampleFrame(int i, int frames) {
  if (frames <= kSamples)
    return true;
  return i % (frames / kSamples) == 0 && i / (frames / kSamples) < kSamples;
}

struct ImageRecord {
  static constexpr char kMagic[8] = {'G', '3', 'D', 'I', 'M', 'G', 1, 0};

  int w = 0, h = 0, frames = 0;
  std::vector<uint64_t> hashes;
  std::vector<int> sampleIdx;
  std::vector<std::vector<uint32_t>> samples;

  void Capture(int measuredFrame, const uint32_t *px, size_t n) {
    hashes.push_back(HashPixels(px, n));
    if (IsSampleFrame(measuredFrame, frames)) {
      sampleIdx.push_back(measuredFrame);
      samples.emplace_back(px, px + n);
    }
  }

  bool Write(const std::string &path) const {
    std::ofstream f(path, std::ios::binary);
    if (!f.is_open())
      return false;
    int n = (int)sampleIdx.size();
    f.write(kMagic, 8);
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
    if (memcmp(magic, kMagic, 8) != 0) {
      err = path + " is not a benchmark recording";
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
    samples.assign(n, std::vector<uint32_t>((size_t)w * h));
    for (auto &s : samples)
      f.read((char *)s.data(), (std::streamsize)s.size() * 4);
    if (!f)
      err = path + " ended early";
    return (bool)f;
  }
};

// Prints the diff and returns non-zero when the image moved, so a caller can
// use it as an exit status.
inline int ReportVerify(const std::string &path, const ImageRecord &now,
                        int width, int height, int frames) {
  ImageRecord ref;
  std::string err;
  if (!ref.Read(path, err)) {
    std::cerr << err << "\n";
    return 1;
  }
  if (ref.w != width || ref.h != height || ref.frames != frames) {
    std::cerr << "  recording is " << ref.w << "x" << ref.h << " over "
              << ref.frames << " frames; this run is " << width << "x" << height
              << " over " << frames
              << ".\n  Re-run --verify with the same geometry.\n\n";
    return 1;
  }

  int framesDiffering = 0;
  for (int i = 0; i < frames && i < (int)now.hashes.size(); i++)
    if (ref.hashes[i] != now.hashes[i])
      framesDiffering++;

  long pixelsDiffering = 0, pixelsCompared = 0;
  int maxDelta = 0;
  for (size_t k = 0; k < ref.samples.size() && k < now.samples.size(); k++) {
    const auto &a = ref.samples[k];
    const auto &b = now.samples[k];
    for (size_t i = 0; i < a.size() && i < b.size(); i++) {
      pixelsCompared++;
      if (a[i] == b[i])
        continue;
      pixelsDiffering++;
      int d = 0;
      for (int c = 0; c < 3; c++)
        d = std::max(d, std::abs((int)((a[i] >> (c * 8)) & 0xFF) -
                                 (int)((b[i] >> (c * 8)) & 0xFF)));
      maxDelta = std::max(maxDelta, d);
    }
  }

  std::cout << std::setprecision(4);
  std::cout << "  verify     against " << path << "\n";
  if (framesDiffering == 0) {
    std::cout << "    identical: all " << frames << " frames hash the same.\n\n";
    return 0;
  }

  const double pctFrames = 100.0 * framesDiffering / frames;
  const double pctPixels =
      pixelsCompared ? 100.0 * pixelsDiffering / pixelsCompared : 0.0;
  std::cout << "    CHANGED: " << framesDiffering << "/" << frames
            << " frames (" << pctFrames << "%) differ\n"
            << "    sampled " << ref.samples.size() << " full frames: "
            << pixelsDiffering << " of " << pixelsCompared << " pixels ("
            << pctPixels << "%) differ, max channel delta " << maxDelta << "\n";
  if (maxDelta <= 1)
    std::cout << "    delta of 1 is float rounding, not a visible change.\n\n";
  else
    std::cout << "    a delta above 1 means the picture actually moved. "
                 "Investigate before\n    keeping the change.\n\n";
  return 2;
}

// ---------------------------------------------------------------- baselines

// Measured by re-running identical code: the frame median moves by about this
// much between runs at the default frame count. Anything smaller is not a
// result.
inline constexpr double kNoiseFloorPct = 3.0;

inline bool ReadJsonNumber(const std::string &body, const std::string &key,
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

struct CompareRow {
  // Strings, not const char*: callers build per-page keys at runtime.
  std::string key;
  std::string name;
  double now;
  bool lowerIsBetter;
};

inline int ReportComparison(const std::string &path,
                            const std::vector<CompareRow> &rows) {
  std::ifstream b(path);
  if (!b.is_open()) {
    std::cerr << "cannot open baseline: " << path << "\n";
    return 1;
  }
  std::stringstream ss;
  ss << b.rdbuf();
  const std::string body = ss.str();

  std::cout << "  vs baseline " << path << "  (deltas under "
            << (int)kNoiseFloorPct << "% are within run-to-run noise)\n";
  std::cout << std::fixed << std::setprecision(3);
  for (const CompareRow &r : rows) {
    double base;
    if (!ReadJsonNumber(body, r.key, base) || base == 0)
      continue;
    const double delta = (r.now - base) / base * 100.0;
    const bool better = r.lowerIsBetter ? (delta < 0) : (delta > 0);
    std::cout << "    " << std::setw(13) << std::left << r.name << std::right
              << std::setw(10) << base << "  ->" << std::setw(10) << r.now
              << "   " << std::showpos << std::setprecision(1) << delta << "%"
              << std::noshowpos << std::setprecision(3)
              << (std::abs(delta) < kNoiseFloorPct
                      ? "  (noise)"
                      : (better ? "  better" : "  WORSE"))
              << "\n";
  }
  std::cout << "\n";
  return 0;
}

} // namespace bench
