---
mode: ask
---
> **Obsolète (2026-09-14).** Prompt générique d'août 2025, conservé pour
> mémoire : il cite `lib/fb` (n'existe plus, le framebuffer vient de
> drzengine) et `wasm/serve.py` (c'est `wasm/wasmserve.py`), et ignore les
> bancs de mesure, les skills et le plan CAN. Utiliser
> `vanassistant.prompt.md` et `CLAUDE.md` à la place.

Project / Codebase Context

VanAssistant is a multi‑platform C++ application built on top of a custom engine layer (DrzEngine) that can target several platforms (LINUX_X11, LINUX_FB, PI_X11, PI_FB, BUILDROOT, WASM, WIN). Depending on PLATFORM a backend is selected (PGE or PGEFB) and appropriate platform libraries are linked (OpenGL + X11 + PNG + Threads for X11; framebuffer + minimal libs for FB variants; Emscripten flags for WASM; Win32/GDI+ for Windows). The repo also embeds a set of developer utilities under tools/ (asset converters, obj viewer, font/png/sprite headers generators, serial GUI) and a project template (test_projects/template_drzengineproject) now accompanied by a C++ project-generator utility (tools/project-generator) that instantiates new standalone DrzEngine-based projects from that template.

Primary Goals
1. Develop and run the VanAssistant application across supported targets from a unified CMake workflow.
2. Allow rapid creation of new DrzEngine sample / satellite projects using the template + project-generator tool.
3. Maintain portability with minimal per-platform conditional code isolated in CMake.
4. Keep external engine (drzengine) integrated via add_subdirectory with build options toggled (BUILD_PGELIB / BUILD_PGEFBLIB, etc.).

Key Components
- Root CMakeLists.txt: Configures PLATFORM -> BACKEND mapping, sets build flags, pulls in drzengine, defines executable naming (vanassistant.<lowercase platform>). Adds post-build deploy/image targets for some platforms.
- test_projects/template_drzengineproject: Minimal example project (CMakeLists + main.cpp) showcasing engine initialization.
- tools/project-generator: CLI tool (project-generator) producing a new project directory from template with substitutions (name, platform) and usage: project-generator -n MyGame -p LINUX_X11 -d /path/to/parent.
- tools/*: Asset conversion utilities (png-to-header, font-to-header, object-to-header, obj-viewer, serial-gui, etc.).
- wasm/: Shell HTML + serve.py for local WebAssembly hosting.
- lib/sam, lib/fb and external integrations required by engine features.

Build/Run Summary
- Standard out-of-source builds: mkdir build.<platform> && cd build.<platform> && cmake .. -DPLATFORM=<PLATFORM> [toolchain] && cmake --build .
- WASM: Requires emscripten sdk in PATH and proper toolchain file; produces vanassistant.html with Emscripten flags.
- Raspberry Pi / Buildroot: Requires prepared cross toolchain or Buildroot sysroot; custom deploy/image targets copy binaries or rebuild images.

Constraints & Considerations
- C++17 baseline (set via CMake). Some targets rely on stdc++fs (legacy Filesystem) linking.
- External environment prerequisites (OpenGL/X11 libs, PNG, Threads, dl, atomic) must be present per platform.
- Template project currently hardcodes engine path (DRZENGINE_LIB_DIR). Long term improvement: parameterize or infer relative path.
- Generator performs regex substitutions; care must be taken if template evolves (avoid accidental replacements inside binary data—only text files are copied now).
- Cross builds (BUILDROOT / PI_*) may require proper CMAKE_SYSROOT and FIND_ROOT_PATH adjustments already partially encoded.

Non-Goals (for scope clarity)
- Managing package installation for dependencies (user installs system libs/toolchains separately).
- Providing full CI/CD pipeline descriptions (not yet defined here).
- Advanced asset pipeline orchestration (tools are manual CLI utilities for now).

Open Improvement Ideas
- Add unit tests for generator (golden file diff) and for engine bootstrap code.
- Centralize PLATFORM↔BACKEND decision logic into a CMake module reused by template & root.
- Parameterize template via placeholder tokens (e.g. __PROJECT_NAME__) instead of raw name occurrences to reduce false positives.
- Provide a super-build option to fetch/update drzengine automatically (e.g. via FetchContent) instead of assuming fixed absolute path.
- Enhance WASM target with optional audio, input, and packaging helpers.

Success Criteria (for any task referencing this context)
1. Builds succeed for at least one desktop target (LINUX_X11) after a clean configure.
2. Generator creates a compilable project (cmake configure + build without manual fixups) with chosen name & platform.
3. No regression in existing platform builds (unchanged behavior for other PLATFORM settings).
4. Clear, minimal documentation or inline --help explains added tooling features.
5. Changes keep template + root CMake logic consistent (no drift in PLATFORM/BACKEND mapping or variable naming).

Definition of Done Example (if adding a new feature/tool)
- Code merged, compiles on LINUX_X11 & WASM (at minimum) and passes a smoke run (app launches or main loop starts).
- Added or updated README snippet / --help output.
- Any new scripts are executable & shebang-correct; any new CMake options documented.

When you craft a task based on this prompt, state: objective, constraints (platforms, performance, portability), acceptance tests (build commands + expected outputs), and any follow-up refactors.

Provide now: A precise task definition with its requirements, constraints, and success criteria drawing from the above context.