# CCPUI

A standalone C11 implementation of CPUI functionality, currently focused on Windows.
Applications build with CMake and the Windows SDK; they do not link Rust, C++ runtimes, a browser, or a GPU renderer.

**In development. This is not a complete or API-compatible replacement for CPUI.**
The current reference is [CPUI commit `f4a1586`](https://github.com/DEEIX-AI/cpui/tree/f4a1586cfb76d04543f7b0e1c56543852edfc572), a 0.1.3 development snapshot. The newer CPUI 0.1.4 release has not been used as this port's parity target.

## Build

Windows 10+, MSVC, Windows SDK, and CMake:

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
.\build\Release\c_port_gallery.exe
```

Link the `c_port` CMake target for its transitive dependencies. See [README.txt](README.txt) for manual linking, API details, validation scopes, and known limitations.

![Native gallery](preview.png)

## Included

- CPU drawing, clipping, shadows, images, layers, all 297 reference icons, and retained damage tracking.
- Windows windows/input/IME, touch and inertia, file drops, private fonts, DirectWrite color glyphs, and native accessibility.
- Stateful controls, tables, forms, menus, Unicode editing, Rich Text, localization, and Fluent formatting.
- A bounded, guarded scroll cache that reuses proven unchanged pixels and redraws changed or exposed regions.
- Source tests, reference fixtures, licenses, and validation reports. Native tests use their own windows; physical touch hardware and complete screen-reader interaction are not verified.

The latest validation covers 45 CTest targets in Release and AddressSanitizer. Detailed results are under [validation](validation); source parity status is in [STATUS.csv](STATUS.csv). Benchmark numbers apply only to their documented workloads and pinned reference version.

Optional Rust source under `validation` is a development reference, not an application dependency or part of the CMake build.

## License and origin

Derived from [DEEIX-AI/CPUI](https://github.com/DEEIX-AI/cpui), under Apache-2.0. See [LICENSE](LICENSE), [NOTICE](NOTICE), and the vendored third-party license files. This project is independent and is not endorsed by upstream CPUI.

Historical benchmark reports in `validation` predate the final upright-text correction. They retain their original scope and are not a final performance claim for this repository snapshot. Current correctness results are recorded in `validation/verification.json`.
