# CCPUI

A standalone **C11** implementation of [DEEIX-AI/CPUI](https://github.com/DEEIX-AI/cpui), focused on Windows.
Applications compile directly with CMake, MSVC, and the Windows SDK—without Rust, Cargo, a C++ runtime, a browser engine, or a GPU backend.

**Status:** Standalone C11 port with its own native C API (`cp_*`), not ABI- or API-compatible with Rust `cpui`. Originally derived from CPUI `f4a1586` (0.1.3-dev) and updated with architecture, animation, smooth scrolling, precision touchpad, and widget parity from upstream CPUI `0.1.4` (`f6a9c89` and selective subsequent commits).

## Build & Run

Requirements: Windows 10+, MSVC (VS 2022+), Windows SDK, and CMake 3.20+.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\c_port_gallery.exe
```

Link the `c_port` CMake target for automatic transitive dependencies (`c_port_unicode` and Windows SDK libraries). See [README.txt](README.txt) for manual linking details and low-level notes.

![Native gallery](preview.png)

## Included Capabilities

- **CPU Scene & Parallel Rasterizer:** Retained damage-tracking scene graph with parallel tile worker pool, bounded guarded scroll cache (reusing unchanged pixel regions), 1:1 alpha-blended layer compositor (`cp_layer`), interior-fast-path rounded shadows, clipping, compound strokes, polygons, images, and all **297** upstream icons as static C geometry.
- **Native Windows Integration:** Win32 DIB/GDI + DirectWrite color/emoji glyph rendering, DwmFlush display-clock pacing, per-monitor DPI scaling, keyboard/mouse/capture handling, Windows Precision Touchpad pan/zoom via Direct Manipulation (`IDirectManipulationManager`), WM_POINTER touch + inertial fling, IME preedit/candidate positioning, WIC PNG/JPEG loading, clipboard, native file/folder dialogs, drag-and-drop, UI Automation accessibility (`UIA`), and native toast notifications.
- **Widgets, Overlays & Animations:** Immediate-mode widgets with scoped persistent state (buttons, checkboxes, switches, radios, sliders, range sliders, toggle groups, numeric inputs, HSV/alpha color picker, tabs, collapsible/accordion, sidebar, badge, alert, avatar/group, spinner, skeleton), virtualized lists, sortable/resizable/horizontal-scrolling tables, multi-select trees, reorderable lists, calendars/date pickers, searchable combobox/select, menus/menu bars, popovers, modal dialogs, 4-edge sheets, draggable bottom drawers, tooltips, and toast notifications—matched to upstream `0.12s` fade and `0.20s` reveal timings (`REVEAL = 5/3`), modal `2.5x` shadow depth, and `8px`/`24px` overlay motion.
- **Unified Smooth Scrolling:** Shared quintic mouse-wheel glide (`cp_wheel_glide`, `0.125s` glide, `2.5x` initial velocity, `0.4s` run chaining), `300ms` nested scroll gesture locking (prevents inner-edge overflow leaks mid-gesture), 3-button glide settle, cubic-eased overlay scrollbars, and Windows system scroll metrics across scroll areas, virtual lists, selects/comboboxes, menus, tables, tabs, and multiline text editors.
- **Text, Unicode & i18n:** UTF-8 editor (`libgrapheme` + `libunibreak`) with grapheme-safe selection/deletion, word navigation, 64-step undo history, clipboard shortcuts, password/readonly modes, unwrapped/wrapped multiline scrolling, native bidi caret & hit testing, Rich Text, Gregorian calendars, and a pure-C Fluent (`FTL`) parser/formatter with CLDR cardinal plural rules and language negotiation.

## Comprehensive Comparison: CCPUI (C11) vs Upstream CPUI (Rust `0.1.4`)

### Architecture & Feature Matrix

| Dimension | CCPUI (C11) | Upstream CPUI (Rust `0.1.4`) |
| :--- | :--- | :--- |
| **Language & Toolchain** | Pure C11 + CMake + MSVC + Windows SDK | Rust (edition 2024, MSRV 1.89) + Cargo |
| **Platform Support** | Windows (Win32 / DirectWrite / UIA / Direct Manipulation) | Cross-platform (`winit`: Windows, macOS, Linux, Android, iOS, Web/WASM) |
| **API Model** | Procedural immediate-mode C API (`cp_*`, caller-owned buffers/state) | Closure/builder idiomatic Rust UI (`App`, `Ui<'_>`, `Context`) |
| **Text & Font Shaping** | Windows Uniscribe + GDI + DirectWrite color/emoji + glyph/run caches | Embedded `harfrust` + `skrifa` + `zeno` + system font fallback (`fontconfig`/Win/Apple) |
| **Rasterizer & Parallelism** | CPU ARGB32 scene graph + C thread-pool tile rasterizer + dirty-region scroll cache + DwmFlush frame clock | CPU scene renderer + parallel tile worker pool + dirty-region scroll cache + display-link frame pacing |
| **Scrolling & Touchpad** | Quintic wheel glide, 300ms nested gesture lock, 3-button settle, Win32 Direct Manipulation pan/zoom, WM_POINTER inertia | Same quintic wheel glide, 300ms nested gesture lock, dual-axis inertia, native touchpad pan/zoom, **+ Scroll Snap (`snap.rs`)** |
| **Animations & Overlays** | Cubic/bezier easing, `0.12s` hover/fade, `0.20s` dialog/sheet/drawer/toast/accordion reveal, separate outer shadow capture | Same transition system, cubic ease-out, and overlay reveal geometry |
| **Localization & Unicode** | Vendored `libgrapheme`, `libunibreak`, `ryu`, custom C Fluent parser + CLDR plural rules | `unicode-properties`, `intl-pluralrules`, `fluent` crate ecosystem |
| **External Runtime Deps** | OS DLLs + MSVC CRT only (zero Rust/C++ runtime) | Rust std + workspace crates (~20+ transitive crates) |

### Measured Performance & Footprint (Windows x64 Showcase)

Both implementations were benchmarked head-to-head in `Release` mode on Windows x64 using the same 6-page `1120×740` interactive showcase (`ccpui` C11 vs upstream Rust `cpui` `0.1.4` at `f6a9c89`).

- **Binary size (`ccpui_showcase.exe` vs `cpui_showcase.exe`):** **`0.97 MB`** (`1,019,904 B`) vs **`5.45 MB`** (`5,712,896 B`) — **5.6× smaller**
- **Peak working set (RSS):** **`52.55 MB`** (`55,107,584 B`) vs **`43.85 MB`** (`45,981,696 B`) (C carries Win32 GDI/DirectWrite native structures alongside buffers)
- **Visual & interactive parity:** Both passed **`6/6`** interactive checks with `bg_rgb_dist = 0.0` and `hist_cosine_sim = 1.0` on all 6 showcase pages (`page0..page5`).

| Workload (`1120×740`, Windows x64 Release) | CCPUI (C11) Mean / p50 / p95 (µs) | Rust CPUI Mean / p50 / p95 (µs) | Notes |
| :--- | :---: | :---: | :--- |
| **W1** Cold full frame | `834.8 / 768.9 / 1291.2` | `399.1 / 397.1 / 406.4` | Rust's in-process `harfrust`/`skrifa` warms faster than first GDI/DirectWrite calls |
| **W2** Idle unchanged frame | `52.0 / 49.6 / 53.9` | `39.8 / 39.7 / 40.7` | Sub-0.06 ms no-op frame in both |
| **W3** Single slider mutation | **`81.8 / 71.8 / 85.0`** | `181.5 / 179.7 / 190.6` | **C 2.2× faster** (minimal scene/retained damage overhead) |
| **W4** Color picker hue change | **`109.1 / 95.0 / 171.4`** | `187.2 / 183.2 / 213.4` | **C 1.7× faster** |
| **W5** 100k-row table scroll | **`258.4 / 248.3 / 293.0`** | `368.5 / 308.8 / 635.7` | **C 1.4× faster mean**, **2.2× lower p95 tail** |
| **W6** Rich Persian / RTL static | `36.1 / 35.1 / 40.9` | `37.9 / 37.8 / 38.3` | Essential parity |
| **W7** Animated graphics wave | `237.0 / 222.4 / 351.8` | `246.2 / 234.0 / 325.9` | Essential parity |

### When to Choose Which

- **Choose CCPUI (C11)** when targeting **Windows-only C/C++ or FFI deployments**, needing a tiny `< 1 MB` binary, minimal incremental damage latency (`W3`–`W5`), or a pure CMake/MSVC toolchain without Rust/Cargo.
- **Choose Upstream CPUI (Rust)** when needing **cross-platform portability** (macOS, Linux, Android, iOS, WebAssembly), Scroll Snap containers, Rust type safety, or faster first-frame cold text shaping via embedded `harfrust`/`skrifa`.

> *Benchmark scope:* Numbers reflect the `1120×740` Windows x64 interactive showcase workloads after warm/cold harness stabilization on a single test machine; real applications vary with font usage, DPI, and content complexity.

## Testing & Validation

The CMake/CTest suite defines **49** tests (`48/48` runnable targets pass in `Release`; `c_port_touch_native` is skipped when OS touch injection is unavailable):

- Pixel/binary parity via SHA-256 against reference outputs (`c_port_upstream_shapes`, `c_port_upstream_icons`, `c_port_upstream_layers`, `c_port_upstream_transparent`, `c_port_upstream_wallpaper`)
- Unicode UAX #9/#14/#29 conformance and Fluent syntax/runtime/CLDR plural suites under [validation](validation)
- Native Win32 windowing, input ordering, IME, DirectWrite bitmap/color fonts, drag-and-drop, notifications, UIA accessibility, and scroll-cache / smooth-glide regression suites
- Feature parity details are tracked in [STATUS.csv](STATUS.csv).

## License and Origin

Derived from [DEEIX-AI/CPUI](https://github.com/DEEIX-AI/cpui) under Apache-2.0. See [LICENSE](LICENSE), [NOTICE](NOTICE), and the vendored third-party license files (`libgrapheme`, `libunibreak`, `ryu`, `fluent`, `pluralrules`). This project is independent and is not endorsed by upstream CPUI.
