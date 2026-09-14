# Prerequisites

```bash
sudo apt update
sudo apt install build-essential cmake libglu1-mesa-dev libpng-dev libx11-dev
```

Per-target extras:

| Target                | Extra requirement                                                        |
| --------------------- | ------------------------------------------------------------------------ |
| `LINUX_X11`           | the packages above                                                        |
| `LINUX_FB`            | nothing beyond `build-essential` + `cmake`                                |
| `WASM`                | emsdk installed and activated (`source ~/sdk/emsdk/emsdk_env.sh`)         |
| `PI_X11` / `PI_FB`    | crosspigcc toolchain — `~/sdk/crosspigcc/toolchain.cmake`                 |
| `BUILDROOT`           | Buildroot env built at least once, for its toolchain file                 |
| `WIN`                 | mingw-w64 (`sudo apt install g++-mingw-w64-x86-64`)                       |

- emsdk setup: <https://emscripten.org/docs/getting_started/index.html>
- Pi cross-compilation setup:
  <https://github.com/abhiTronix/raspberry-pi-cross-compilers/wiki/Cross-Compiler-CMake-Usage-Guide-with-rsynced-Raspberry-Pi-32-bit-OS>
- Buildroot setup: see `.claude/skills/vanassistant-buildroot/SKILL.md`

# Build & run

The `PLATFORM` option selects both the target and the rendering backend.
It defaults to `LINUX_X11` when omitted.

| `PLATFORM`  | Backend | Output binary              |
| ----------- | ------- | -------------------------- |
| `LINUX_X11` | PGE     | `vanassistant.linux_x11`   |
| `LINUX_FB`  | PGEFB   | `vanassistant.linux_fb`    |
| `PI_X11`    | PGE     | `vanassistant.pi_x11`      |
| `PI_FB`     | PGEFB   | `vanassistant.pi_fb`       |
| `BUILDROOT` | PGEFB   | `vanassistant.buildroot`   |
| `WIN`       | PGE     | `vanassistant.win.exe`     |
| `WASM`      | PGE     | `vanassistant.html` + `.js` + `.wasm` |

The binary is named `vanassistant.<platform lowercased>`; WASM is the
exception and produces the three web files instead.

## for X11/wsl2 using PGE engine

```bash
cd ~/dev/vanassistant
mkdir build.x11
cd build.x11
cmake .. -DPLATFORM=LINUX_X11
make
```

To run:

```bash
cd build.x11
./vanassistant.linux_x11
```

## for the Linux framebuffer

```bash
cd ~/dev/vanassistant
mkdir build.fb
cd build.fb
cmake .. -DPLATFORM=LINUX_FB
make
```

Run it from a real TTY (not from a terminal emulator inside X):

```bash
./vanassistant.linux_fb
```

## for the WEB with wasm, using PGE Engine

`emcmake` injects the emscripten toolchain file itself, so there is no
`-DCMAKE_TOOLCHAIN_FILE` to pass:

```bash
source ~/sdk/emsdk/emsdk_env.sh
cd ~/dev/vanassistant
mkdir build.wasm
cd build.wasm
emcmake cmake .. -DPLATFORM=WASM
make
```

This produces `vanassistant.html` (from the `wasm/vanassistant_shell.html`
template), plus `vanassistant.js` and `vanassistant.wasm`.

To run it locally, use the provided python server:

```bash
cd ~/dev/vanassistant
python3 wasm/wasmserve.py
```

Then open <http://localhost:8000/build.wasm/vanassistant.html>

**Do not** substitute `python3 -m http.server`, and do not open the page over
`file://`. The build is linked with `-pthread`, so it needs `SharedArrayBuffer`,
which the browser only enables when the page is cross-origin isolated —
`wasmserve.py` is there to send the required `Cross-Origin-Opener-Policy` and
`Cross-Origin-Embedder-Policy` headers, and to serve `.wasm` as
`application/wasm`.

There is also a wrapper that picks the build directory, starts the server
detached and prints the URLs (including what is needed to reach it from
another device on the LAN under WSL2):

```bash
.claude/scripts/va_wasm_serve.sh start     # then: stop | status | url | lan
```

It serves the build directory itself, so the URL is
<http://localhost:8000/vanassistant.html> in that case.

## for the PI Zero on RASPIOS with direct framebuffer output

```bash
cd ~/dev/vanassistant
mkdir build.pifb
cd build.pifb
cmake .. -DPLATFORM=PI_FB -DCMAKE_TOOLCHAIN_FILE=/home/drzoid/sdk/crosspigcc/toolchain.cmake
make
```

Use `-DPLATFORM=PI_X11` instead for the X11 output on the same hardware.

To push the binary to the Pi Zero W over ssh and restart it there, the build
provides a `deploy` target (it expects an ssh host named `pizerodev` and a
`/opt/vanassistant` directory there):

```bash
cd build.pifb
make deploy
```

Known limitations, not fixed yet: the target passes `/dev/ttyAMA0 115200` as
positional arguments, which `main.cpp` ignores (it only reads
`--serial <port> --bauds <n>`), so the deployed app runs without a serial
port; and the `PI_X11` variant copies `vanassistant.pi_fb` instead of
`vanassistant.pi_x11`.

## for the PI Zero on BUILDROOT with direct framebuffer output

```bash
cd ~/dev/vanassistant
mkdir build.buildroot
cd build.buildroot
cmake .. -DPLATFORM=BUILDROOT -DCMAKE_TOOLCHAIN_FILE=/home/drzoid/sdk/buildroot/output/host/share/buildroot/toolchainfile.cmake
make
```

The binary is copied into Buildroot's `vanassistant_overlay` as a post-build
step. To then regenerate the SD card image (`vanassistant.sdcard.img` in the
build directory):

```bash
cd build.buildroot
make image
```

The whole embedded distribution flow (kernel, boot logo, image, SD flashing)
is wrapped by `.claude/scripts/va_buildroot.sh` — see
`.claude/skills/vanassistant-buildroot/SKILL.md`.

## for Windows, cross-compiled with mingw-w64

```bash
cd ~/dev/vanassistant
mkdir build.win
cd build.win
cmake .. -DPLATFORM=WIN -DCMAKE_TOOLCHAIN_FILE=../.claude/scripts/toolchains/mingw64.cmake
make
```

# Checking every target builds

To compile all the targets whose toolchain is available on this machine, each
in its own throwaway `build.check.<target>/` directory:

```bash
.claude/scripts/va_build_all.sh list     # toolchain status per target
.claude/scripts/va_build_all.sh quick    # LINUX_X11 only, fast smoke test
.claude/scripts/va_build_all.sh all      # everything available + summary
```

See `.claude/skills/vanassistant-build-all/SKILL.md`.

# Tools

Helper programs live in `tools/` and build together:

```bash
cd tools
cmake -S . -B build
cmake --build build -j$(nproc)
```

Binaries land back in `tools/` (gitignored): `png2h`, `obj2h`, `font2h`,
`serialgui`, `genproject`, `objviewer.linux_x11`, `gfx3dbench`, `widgetbench`.

The two benchmarks can also be configured on their own, which is what their
skills do:

```bash
cmake -S tools/gfx3d-bench  -B tools/build.gfx3dbench  && cmake --build tools/build.gfx3dbench  -j$(nproc)
cmake -S tools/widget-bench -B tools/build.widgetbench && cmake --build tools/build.widgetbench -j$(nproc)
./tools/gfx3dbench models/J7_body.obj      # 3D pipeline, headless
./tools/widgetbench --list                 # app pages and widgets, headless
```

`widgetbench --page <name> --dump <file>` records full frames of a page
without opening a window — the only way to look at a page from a headless
session.

# Generate raw sprite headers for drzengine

```bash
python3 tools/make_sprite_header.py filename.png output.h
```

or, from the tools build above, `./tools/png2h input.png output.h`.

# Generate new font headers for drzengine

Adafruit GFX font format, from a TTF, with the tools build above:

```bash
./tools/font2h police.ttf 12 32 126 output.h   # <font.ttf> <size_pt> <first_char> <last_char> [output.h]
```

Drop the header in `src/vanassistant/fonts/` and load it with
`gfx->LoadFont("name", const_cast<font*>(&Name))` in `VanAssistantApp::Setup()`.

# Text-to-speech (SAM)

`lib/sam` is compiled into the app and played through miniaudio
(`src/tts/SamMiniaudio.{h,cpp}`). Try it without a keyboard with
`./build/vanassistant.linux_x11 --say "Hello, I am your assistant."`, or type
a sentence in the PGE console (F1). On the Pi the image has no ALSA yet, so
miniaudio falls back to its `Null` backend: the Scout's mouth moves but
nothing is heard (`docs/audio-pi.md`). The upstream copy can still be tried
on its own:

```bash
cd samlibs/SAM-master
make
./say Hello world
```

# Documentation

| File | What it is |
| --- | --- |
| `CLAUDE.md` | Working rules for coding agents (changelog, checkpoints, tools) |
| `.github/prompts/vanassistant.prompt.md` | Full project context: architecture, serial protocol, Buildroot distribution, conventions, pitfalls |
| `CHANGELOG.md` | What changed, per session, and why |
| `docs/plan-migration-canbus.md` | Plan for replacing the J7 serial protocol with a CAN bus (planning only, no code yet) |
| `docs/audio-pi.md` | Audio on the Pi Zero W: what SAM/miniaudio can do today, what the Buildroot image lacks, output hardware options |
| `.claude/skills/*/SKILL.md` | Build matrix, Buildroot image, WASM server, 3D and widget benchmarks |
| `/home/drzoid/dev/drzengine/{CLAUDE.md,README.md,docs/text-rendering.md}` | The engine: build, architecture, text-rendering contract (`DrawText` takes the top of the line box) |
