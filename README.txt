C Port Lab 0.10 -- Windows C11 rewrite in progress
================================================

INCOMPLETE: the requested full CPUI port has not been achieved. See STATUS.csv.
This independent implementation has a new C API, not CPUI ABI/API compatibility.
Target applications use no Rust runtime, Cargo, C++ source, browser or GPU API.
Reference .rs files in validation are optional evidence, not compiled by CMake.

BUILD (Windows 10+, MSVC, Windows SDK, CMake)
  cmake -S . -B build -A x64
  cmake --build build --config Release
  ctest --test-dir build -C Release --output-on-failure
  build\Release\c_port_gallery.exe

The local distribution has binaries in bin; this Git repository excludes them.
Link the CMake c_port target for transitive dependencies. Manual linking needs c_port.lib AND
c_port_unicode.lib plus the Windows libraries in CMakeLists.txt. Microsoft C
runtime and OS DLLs are required. No generator, network or Rust is needed.

IMPLEMENTED
- Opaque AARRGGBB CPU canvas; integer blending; clipping; per-corner rounded
  rectangles; compound strokes; convex polygons; shadows; corner trimming;
  nearest-neighbor RGBA images; safe overlapping scroll copy.
- All 297 upstream icons as static C geometry (2359 strokes), metadata and SVG.
- Gregorian dates; easing/Bezier transitions; inertia; colors and FxHash;
  explicit flex/fit/grow/percent/wrap/grid/overlay box tree.
- Scoped persistent state, aligned stable pointers, lifetime callbacks/pruning.
- Win32 DIB/GDI/Uniscribe, DPI/resize, keyboard/mouse, capture cancellation,
  IME preedit/candidate placement; WIC PNG/JPEG; clipboard; native file/folder/
  save/multiselect dialogs; system theme query.
- Button, checkbox, slider/progress, radio, animated switch, toggle groups,
  range slider, number input, HSV/alpha picker, tabs, collapsible/accordion,
  sidebar, badge, alert, avatar/group, keyboard badge, spinner and skeleton.
- Single/range calendar, date/range picker, select, searchable combobox,
  virtual list, sortable table, tree/multiselect, scroll and resizable panes.
- Popovers, dropdown/context menu, modal/confirmation dialogs, four-side sheets,
  draggable bottom drawer, tooltip, owned-message toasts and field validation.
  Declare popups after underlying content; end every opened popup/panel token.
- UTF-8 editor: grapheme-safe selection/deletion, word movement, 64 undo
  snapshots, clipboard shortcuts, password/read-only, multiline wrapping and
  scrolling, native visual bidi caret/hit testing and IME preedit display.
- Native font family/weight/italic. LRU cache retains at most 128 shaped runs /
  524288 UTF-8 bytes + UTF-16 code units. This budget does NOT measure OS-owned
  glyph-analysis allocations or total process RAM.
- C UI Automation: name/value, disabled/selected states, focus, dialog hierarchy,
  Invoke/Value/RangeValue/Toggle/SelectionItem/ExpandCollapse. Password text is
  excluded from accessibility values.

RENDER CACHE / TRANSITIONS
- Windows rendering records primitives and native text automatically. Unchanged
  frames execute zero raster commands. Changes invalidate the union of previous/
  new bounds; intersecting commands replay in order with clipping. A bounded
  opaque-occlusion search skips fully hidden commands.
  Windows CPU bands use up to 8 workers automatically for large damage; an
  explicit 1..16 worker limit is available. Custom callbacks default to serial.
  executed/skipped statistics count raster calls across bands.
- Copied geometry/image/text payloads compare byte-for-byte. Complete frames
  must start with clear. No hash collision can hide a change.
- Capture/restore/blend and scroll-copy flush to safe direct full-frame mode.
  Call cp_scene_direct BEFORE custom framebuffer read/write. See c_port_scene.h.
  Custom draw/text backends must support recording or call cp_scene_direct.
  Custom callback pointers must stay alive until scene end and honor clipping.
- Reusable captured pixels support tinted restore and rounded, bilinear scaled
  group-opacity transitions. DPI changes invalidate captures.

VALIDATION
Actual results: validation/report.json, release-tests.txt, address-sanitizer.txt
and scene-benchmark.json. Preview images are exported framebuffers, not desktop
screenshots. Gallery --smoke --page=0..10 exports its framebuffer then exits.
- CPUI pixel references: rounded rectangles (61440000 bytes), all icons (1228800),
  mixed shapes at 1x/2x (6144000), capture transitions at 1x/2x (1536000).
  Each is byte-identical for its specific scene, not all rendering.
- 2847 upstream date/easing records and five basic layout box coordinates.
- Unicode17: 766 grapheme, 1944 word, 19338 strict line records.
- Extended arithmetic/bounds/alpha/geometry/layout, persistent state, virtualized
  callbacks, editing, modal focus and drawer dismissal/cancellation tests.
- Cached vs direct pixels across changing scenes, clipping, translucency,
  images and padded stride; native English/Persian text also has pixel checks.
- Native regression: 30 window lifetimes, stable GDI and detached UIA attachments, font/cache
  validation, malformed UTF-8 and WIC fixtures. Total process handle counts are
  recorded only: asynchronous COM/UIA workers/client resources are not isolated.
- Scene benchmark compares THIS C port with/without its cache. CPU offscreen
  throughput is not screen FPS or a performance comparison with CPUI.

REMAINING / LIMITS
- Full CPUI widget/style/context integration and behavioral parity remain open.
  Complete widget/style and advanced native key semantics still need work.
  Sheets/drawers do not yet match every upstream animation.
- Wallpaper surfaces are explicit C calls. DirectWrite CPU COLR0 and bitmap color glyphs
  are supported. SVG/COLR1 are outside the pinned original renderer's evidenced
  color-glyph path. Native metrics
  differ from swash. Search uses
  Unicode lowercase matching, not complete Unicode case folding.
- Damage uses adaptive disjoint tiles and a reusable worker pool. Guarded
  scroll-content pixel reuse is implemented; complete scheduler/occlusion parity
  is not established.
- UIA Text, Scroll and Grid providers are absent. These are adapter limitations;
  upstream requirements must be checked before treating them as parity blockers.
  End-to-end screen-reader behavior and all events are not claimed verified.
- C Fluent application translation and optional OS dictionary integration are
  available. A non-Windows backend is outside the initial Windows milestone.
- Dialogs are synchronous; actual file-dialog choices and clipboard writes were
  not automated. animated=true uses WM_TIMER around 60 updates/s; that is not
  display synchronization or an FPS guarantee.
- Do not compare this incomplete executable's size/RAM with full CPUI.
  No framework-wide CPU/RAM/FPS advantage is claimed.

LICENSE / ORIGIN
CPUI: https://github.com/DEEIX-AI/cpui
Revision f4a1586cfb76d04543f7b0e1c56543852edfc572 (0.1.3).
Adapted geometry, blending, captures, dates/easing/hash and flex logic; original
icon geometry preserved. New C API and Windows replacements. Apache-2.0;
LICENSE/NOTICE retain attribution. Independent, not endorsed by upstream.
Vendored C: libgrapheme3.0.0 (ISC + Unicode), libunibreak8.0 (zlib/libpng).
See third_party licenses and ORIGIN.json. All required C tables are bundled.

0.4 ADDITIONS
- Rich Text: merged styled paragraphs, bold/italic/code/link/tag/underline/
  strike/muted/color runs; Unicode wrapping across run boundaries; bidi run
  reordering; atomic tags; shared plain-text selection and copy; keyboard links.
  Native metrics still differ from upstream. Arabic joining across different
  style boundaries and every upstream selection interaction are not yet proven.
- Menu bar with disabled/checked items, keyboard navigation and 16-level nested
  panels. Exact hover timing, every expand/collapse automation action and all
  focus combinations are not claimed identical to upstream.
- Premultiplied transparent layers: paint callback executes once; saved commands
  replay over black/white; original alpha recovery matches CPUI at scales 1/2.
  Custom callbacks must honor the supplied target canvas. Direct readback during
  transparent recording is rejected. Native glyph masks support offscreen targets.
- Separable box-pass layer blur and backdrop blur with tint and reusable storage.
  This is a new blur algorithm, not claimed pixel-identical to CPUI effects.
- Native grayscale glyph masks, text alpha, up to 8 MiB retained glyph coverage
  per window. Large runs rasterize only the visible area. The shape/text budget
  and OS-owned analysis allocations are separate; transient DIBs add memory.
- Multiple independently owned windows and a shared message pump; owner-thread
  window controls; generation-checked cross-thread wakers. Destroy C window
  objects outside their frame callback, after closing them. cp_run remains the
  one-window convenience function.

0.5 ADDITIONS
- Forms with a shared measured label column; required markers; descriptions and
  errors; scoped invalid appearance; label-to-control focus; UIA required/valid
  metadata. Validation errors are supplied by the app, as in original CPUI.
- Unicode/named shortcut parsing/formatting, action enable/trigger/take/buttons,
  keymap override files with conflict diagnostics and serialization. Text editing
  and selectable paragraphs claim their own shortcuts. Immediate C actions after
  an earlier same-frame query are delivered on the next requested frame.
- Cursor feedback for controls, text, links and split handles; native modifier
  state retained across mouse frames and refreshed on key-up/focus changes.
- Wallpaper Fill/Fit/Stretch/Tile, global-canvas mapping, alpha/opacity tint,
  rounded and clipped surfaces; resize/DPI cache. 36 actual upstream cases at
  scale 1/1.5/2 are byte-identical (1,781,760 bytes). Keep wallpaper objects alive
  through scene end/replay. Wallpaper callbacks stay serial to protect map cache.
- Five original built-in locale tables (English, Simplified/Traditional Chinese,
  Japanese, Korean), language-tag matching, Windows preferred language list and
  system selection. Calendar headings/weekdays/week start and search/confirmation
  defaults use the current locale. Custom strings remain borrowed. Application
  translations/Fluent and all remaining control labels are not complete.
- Editor wrap layout now invalidates on font family/weight/italic changes.
- Native window client size/position, min/max constraints, border/resizing options,
  fullscreen with placement restoration, topmost, pointer pass-through, focus,
  dragging and deduplicated attention. Window operations stay on the UI thread.
  Size/position setters reject fullscreen windows. Focus is subject to OS policy.
- App-wide native taskbar badge on this UI thread, including later windows and
  TaskbarButtonCreated replay; NULL clears. true means the request was stored;
  the Windows shell decides visibility. GDI badge text is not pixel-identical to
  upstream swash. Stored text is released with the last window object.
- Gallery now has ten pages: forms/shortcuts, wallpaper/locales and native window
  controls and theme scaling are available alongside earlier pages. Escape exits fullscreen.
- Windows tests cover native state/limits/fullscreen restoration and 100 badge
  icon create/destroy cycles with stable GDI/USER resource counts. Cross-process
  pointer delivery and visual Explorer badge display are not asserted by tests.

- Optional clear/reveal input buttons with localized labels; clear has undo and
  restores editor focus. Read-only/disabled rules are enforced. Password text
  stays absent from accessibility snapshots even while shown visually. Password
  copy/cut remain blocked while hidden; revealed text allows explicit copying. These flags default to false, as in CPUI.
- Original 42 design tokens, five gray palettes, derived accent colors, font-size
  and system text scaling, radius scaling, compact density and color blending.
  114 original-library theme cases pass 2160 checks. C tokens store packed 8-bit
  color; repeated color blends can round differently from original float colors.
  C names text/hover/muted correspond to original foreground/muted/muted_foreground.
  Default theme colors and body size now follow CPUI on Windows (14 px). Existing
  C-only padding/gap fields remain; explicit widget dimensions still come from apps.
  Semantic tones, text selection, tooltip and modal/shadow colors use these tokens;
  complete widget styling/scoped animated theme parity remains open.

0.6 ADDITIONS
- Windows Toast notifications via C WinRT ABI: app identity/optional registration,
  title/body/silent/frontmost rules; stable UTF-16-limited tags; send and replace,
  remove/clear history, permission state, owned click keys and generation wakers.
  Methods serialize and may be called by worker threads, initializing WinRT there.
  Destroy on the creating thread after callers stop; already shown notifications
  remain unless explicitly removed/cleared. No C++ or Rust runtime is used.
- Desktop notification controls are on the Native window gallery page. Enabling
  writes this app's AppUserModelId display name under HKCU, as unpackaged toasts
  require. Installer-registered applications can disable registration in the API.
- Native notification test builds 100 real WinRT Toast objects without posting,
  validates on a worker thread and queues callbacks from 8 threads. 256 formatting
  cases compare against original cpui-notify code. A separate --live test passed
  worker-thread send plus owner-thread replace/history/remove/clear using a unique temporary registration, cleaned
  afterward. Actual user-click delivery through the shell was not automated.
- Accessibility now has list/tree/tab/table/header containers and parented visible
  children. Tab/tree selection containers expose single/multiple/required flags;
  tree levels and tab/set positions are published. Select replaces tree selection;
  Add/Remove preserve the other selected items. Native C COM tests cover selection
  requests, containers, virtual row labels and detached/cached provider failures.
- UIA name/help/enabled/required/valid, edit value/read-only, slider value/bounds,
  checkbox state, expansion and selection changes now raise property/events when
  clients listen. Password values stay hidden. Text/Grid/Scroll and all remaining
  access behaviors still require work. A virtualized container reports built items.

0.7 ADDITIONS
- Fixed-header virtual table now has an extended API: a bound current row, compact
  bit-set multiple selection, Ctrl toggles, Shift ranges, Ctrl+A, Home/End/Page/
  arrow navigation, Enter/double-click activation, secondary-click preservation,
  column alignment and pointer/keyboard/UIA column resizing/reset. Child controls
  receive input before their containing row. Legacy cp_table still reports only
  sort changes; new cp_table_ex returns the separate row/width/sort responses.
  Sorting stays in the app. cp_table_text applies the column's text alignment.
- Visible table rows form accessible selection items; native tests cover Select,
  AddToSelection and RemoveFromSelection. Offscreen rows remain virtualized.
  One bit per row (capacity can reserve up to twice the current requirement), with
  interval updates and selected-row iteration. The table still needs full styling
  and every upstream sizing/layout interaction before claiming full parity.
- Right-button press/release/held state, horizontal wheel, OS click counting,
  pointer-leave tracking and cancellation are exposed in cp_input. Native message
  tests cover 12 steps. Cancelled button presses no longer invoke a click; OS
  Alt+Tab/Alt+Escape are handed to Windows. Native pointer touch is implemented; physical touch hardware is unverified.
- Text inputs now have a Unicode scalar max_length, optional autofocus when newly
  shown, leading/trailing icons, double-click word selection and triple-click all.
  Stationary held/released double clicks preserve word selection. Hidden passwords
  select as a single word. Revealed text allows explicit copy/cut; accessibility
  still withholds password values. Pasted/assigned CRLF normalizes to LF, and
  single-line breaks normalize to spaces. Byte capacity remains a separate bound.
- 709387 table/selection checks and 32 focused editor-options checks passed during
  development; final Release/ASAN totals are in validation, not inferred from code.

0.8 ADDITIONS
- c_port_style.h: all six upstream button variants; sizes/icons/icon-only/loading;
  hover/focus transitions; scoped theme/font/locale/enabled/invalid settings;
  stateful animated values/lengths/themes and delayed repaint requests.
- Editor Ctrl-word movement/deletion skips punctuation/space. 147 actual upstream
  word cases test logical boundaries and selection. Native visual word endpoints
  filter alphanumeric words. Password Ctrl-arrows go to the entire input's ends.
- Native per-pixel alpha windows use UpdateLayeredWindow and recovered premultiplied
  pixels, with one application callback. Background alpha is respected; other
  canvas operations remain opaque CPU operations. Direct framebuffer readback/
  backdrop blur in an alpha-window frame is not supported by the recovery path.
  Alpha capture workspaces and command storage are reused across frames.
- Initial hidden/unfocused/fullscreen/position/taskbar options and copied native
  RGBA icons. System/fixed light-dark appearance and accessibility text scaling;
  registry events wake the shared message loop. Private in-memory font resources.
- Scroll areas: horizontal, hidden bars, sticky end, explicit reveal/to-end,
  previous-frame routing to the deepest eligible scroll area, edge fallback to
  its parent, accessible thumb values, and disabled/cancel guards.
- c_port_intl.h: optional Thai/Lao/Khmer/Myanmar dictionary breaks using Windows
  ICU, a 128-paragraph / 2 MiB cache, used in rich text and textarea wrapping.
  Default off like CPUI's optional word-break feature. OS dictionary/data versions
  can differ from CPUI's ICU4X. ICU is loaded from System32 only when enabled.
- These additions do not establish full parity. Remaining work is listed in
  STATUS.csv; full Release and AddressSanitizer results are recorded in validation.

0.9 ADDITIONS
- C Fluent parser/catalog/resolver in c_port_i18n.h: files, attributes, terms and
  term parameters, nested selectors, Unicode string escapes, numeric/string args,
  references, missing-value placeholders, cycles and source-language fallback.
  CPUI does not register Fluent optional functions such as NUMBER; that behavior
  is preserved. Diagnostics check missing/extra messages/attributes/variables.
- Same CLDR37 cardinal rules as CPUI's intl_pluralrules7.0.2: 212 language tags,
  36 distinct generated C rules. Same default fluent-langneg Lookup algorithm.
  Ryu's small-table C converter supplies shortest round-trip decimal formatting.
  These are C sources/data; Rust is only an optional reference tool under validation.
- Windows catalogs synchronize concurrent readers/writers. Language changes from
  worker threads use generation-checked weak wakers; every bound native window
  updates its framework locale. Bind/detach UIs on their owner thread. Catalogs
  outlive their UIs and concurrent callers. Custom locale strings stay borrowed.
- Explicit-length string arguments and escaped NUL bytes survive formatting and
  references. Plain-text messages and small interpolated output avoid temporary
  output heap allocation; longer output grows as required.
- Official syntax files: 39. Compared to real upstream CPUI: 895 runtime cases,
  193 official message renderings, 28832 cardinal cases, 192 language lookups.
  Parser mutation/depth cases and private lifecycle checks bring focused checks
  to 35276. Native test: 2 windows, 8 readers x1000, cross-thread language change.
- Gallery adds page 11 with English/Persian/Arabic/French and interactive plurals.
  Full parity is still not established. See STATUS.csv for remaining work.

0.10 INTEGRATION
- Pure C DirectWrite COM text adapter: COLR0 color glyph layers, private memory
  font collections, native fallback and bounded layout/raster caches. Default
  native backend; cp_native_color_text can select the GDI compatibility path.
  Rendering remains CPU based. No C++ or Rust linkage is introduced.
- Visual caret affinity across bidi boundaries and undo/redo. Full complex
  multi-line mixed-direction interaction parity still needs verification.
- Touch recognizer and WM_POINTER input: delayed tap, long press, slop, primary
  finger ownership, cancellation and nested scroll routing with inertia.
  Long press selects a word; draggable endpoints and a floating Cut/Copy/Paste/
  Select All menu retain editor focus and enforce password/read-only guards.
  Physical touch hardware and native clipboard commands remain unverified.
- Disjoint adaptive damage tiles and bounded shared Windows thread-pool work.
  Unknown custom callbacks retain conservative single-union replay semantics.
- Extended control options include mixed checkbox state, stepped sliders,
  exact signed/unsigned integer values, range thumbs and numeric input options.
- UIA snapshot metadata adds mixed state, placeholder, shortcut, current item,
  sort direction, live announcements and explicit numeric step. Toasts expose
  polite live regions; fields expose validation labels and errors.
- This section describes source changes. Only validation logs from the matching
  build establish which checks passed; the requested full port remains open.

0.10 FOLLOW-UP INTEGRATION
- Menu keyboard navigation wraps and skips disabled rows/separators; virtual
  menus reveal focused rows. Explicit toggle/keep-open items stay open.
- Radio groups share one Tab stop and support ordered arrow navigation;
  radio/switch geometry and theme-duration motion follow the original controls.
- Touch editor handles and menu render after normal UI content, outside the
  field clip. Selection endpoints cannot cross. Removing the owner hides the
  overlay; all overlay state is released with the UI.

0.10 NATIVE INPUT AND RICH TEXT
- Native ordered key/text transport flushes bounded batches without dropping
  repeat keys or long UTF-8 input. Text following a focus/editing key is applied
  after that key. Nested callbacks queue input without re-entering application
  UI; draining yields after 256 queued events. Long committed text may form
  multiple UI/undo batches. The public inline input arrays remain bounded.
- Native dropped-file UTF-8 paths include Unicode and long paths; batches and
  nested delivery stay owned until the next UI frame. No dropped file is opened.
- Rich runs add font weights, monospace, explicit background/transparent colors;
  paragraph color, truncation and clamped-line ellipsis work in LTR/RTL.
  Hidden/clipped link areas do not activate. Selectable Rich uses the same touch
  handles/menu, word/all click selection, and logical non-crossing endpoints.
- Animated Rich hover/underlines and focus rings; disabled paragraphs composite
  as one layer. Keyboard-versus-pointer focus-ring visibility is still the older
  C-wide policy, not fully matched to CPUI's focus_visible state.
- Color bitmap glyphs use FontFace4+WIC CPU decoding and premultiplied blending.
  An authored CC0 sbix font checks PNG/JPEG/TIFF, strike selection, clipping,
  opacity and DPI. Pinned Swash's sbix path supports PNG; JPEG/TIFF are extras.
  Raw PBGRA decoding exists but has no real-font fixture proof.

0.10 SCROLL CACHE AND VALIDATION TARGET
- Automatic isolated scroll groups reuse pixels only when the opaque uniform
  background and translated built-in output can be proven. Changed overlap
  regions and newly exposed strips redraw; later overlays stay outside caches.
  Unknown callbacks, unsupported background conditions, fractional physical
  shifts and nested parent groups fall back safely. All built-in primitives,
  native text, resize/DPI and transparent-layer behavior have regression tests.
- Cache storage is lazy and bounded to 32 MiB across groups of one scene. The
  bitmap currently uses full-canvas addressing. cp_scene_set_scroll_cache_budget
  controls public scenes; the private native-window scene uses the default.
  Main retained command buffers and font caches are accounted separately.
- Three ONE-raster-thread offscreen trials: cards 1.993 to 0.576 ms/frame;
  native text 3.026 to 0.831. Every compared frame had identical pixels.
  These measure this C port with/without scroll cache, not displayed FPS,
  the default parallel policy, or CPUI. See validation/scroll-cache-benchmark.json.
- Current parity references remain commit f4a1586 (0.1.3 development snapshot).
  CPUI 0.1.4 (ab9f150) is now available; it has not been used as this package's
  validation target. validation/upstream-v014-delta.json records a source-tree
  comparison; changed files are not a remaining-feature count.

The repository snapshot includes the final upright-text correction. Historical
benchmark reports predate that correction and are not a final performance claim.
Current correctness results: validation/verification.json.
