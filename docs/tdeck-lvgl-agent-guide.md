# T-Deck Plus LVGL: engineering guide for a coding agent

Read this before changing LVGL, display or audio code. Checked against the vendored sources (LVGL
8.3.11 in `lib/lvgl`, TFT_eSPI in `lib/TFT_eSPI`, ESP32-audioI2S 2.1.0 in `lib/ESP32-audioI2S`) and
against the firmware as of 2026-12-25. What could not be confirmed is marked "not verified".

LVGL 8.3 only. LVGL 9 renamed or removed most of this API (`lv_display_t`, byte-sized display
buffers, `LV_EVENT_RENDER_READY`, a `level` parameter in the log callback). Check the vendored header
before believing an API exists.

## 0. Configuration

The effective LVGL configuration is `variants/t_deck_plus/lv_conf.h` (identical to
`variants/t_deck/lv_conf.h`): the build sets `-D LV_CONF_INCLUDE_SIMPLE` and the variant directory is
on the include path.

| Setting                        | Value               | Why it matters                               |
| ------------------------------ | ------------------- | -------------------------------------------- |
| `LV_COLOR_16_SWAP`             | 1                   | hand-built image data must match byte order  |
| `LV_MEM_CUSTOM`                | 1, `ps_malloc`      | object heap in PSRAM; no memory monitor      |
| `LV_DISP_DEF_REFR_PERIOD`      | 16 ms               | also the animation step                      |
| `LV_INDEV_DEF_READ_PERIOD`     | 30 ms               | input poll interval                          |
| `LV_TICK_CUSTOM`               | 1 (`millis()`)      | rule out tick bugs                           |
| `LV_USE_LOG`                   | 0                   | every LVGL warning and error is compiled out |
| `LV_ASSERT_HANDLER`            | `while(1);`         | a failed assert is a silent hang             |
| `LV_USE_ASSERT_OBJ` / `_STYLE` | 0                   | no object validity checks                    |
| `LV_USE_THEME_DEFAULT`         | 1, transition 80 ms | presses animate                              |
| `LV_FONT_DEFAULT`              | `&mc_font_latin_12` | own fonts, see section 7                     |
| `LV_USE_MSGBOX`                | 0                   | no message box widget                        |
| `LV_IMG_CACHE_DEF_SIZE`        | 0                   | decoder open/close per redraw                |
| `LV_TXT_LINE_BREAK_LONG_LEN`   | 0                   | no forced break inside long words            |
| `LV_DPI_DEF`                   | 130                 | drives `LV_DPX()`, scrollbar width           |

Display driver (`src/t-deck/tdeck_main.cpp`): one screen-sized draw buffer from `ps_malloc`,
`buf2 = NULL`, `full_refresh = 0`, hardware rotation through the ST7789 (`tft.setRotation(1)`; do not
add LVGL rotation). `disp_flush()` is fully blocking (`pushColors`, no DMA), takes `xSemaphore` (a
mutex) and draws nothing while the panel sleeps. TFT_eSPI is configured by
`lib/TFT_eSPI/User_Setups/Setup210_LilyGo_T_Deck.h` (40 MHz), which is included for every board.

The T-Deck env pins `platform = espressif32 @ 6.6.0` (Arduino core 2.0.x, ESP-IDF 4.4).
`configMAX_PRIORITIES` is 25, `loopTask` runs at priority 1 on core 1. Code shared by the T-Deck
family (form fields, texts, sky view, GPS) is in `src/ui_common/`; put new shared code there.

## 1. Non-negotiable rules

1. **One task owns LVGL.** Every `lv_*` call runs on the Arduino loop task; LVGL 8.3 has no locking.
   Code on another task posts through a queue or a flag. Only `lv_tick_inc()` and
   `lv_disp_flush_ready()` are safe from outside.
2. **Never block in `read_cb`, an event callback or `flush_cb`.** While one runs, nothing is read or
   rendered and `loop()` does not advance.
3. **Never call `lv_task_handler()` re-entrantly.** A nested call returns at once without running a
   timer.
4. **Never invalidate from a draw event.** `_lv_inv_area()` returns silently while rendering is in
   progress.
5. **Go through the widget API.** Nothing polls widget state.
6. **Every SD access takes the bus** with `tdeck_sd_bus_take()` / `tdeck_sd_bus_give()`
   (`src/t-deck/tdeck_helpers.cpp`); TFT and SD share SPI2. Never call it while holding `xSemaphore`.
7. **Extend the existing instrumentation** (`src/t-deck/tdeck_debug.cpp`, `src/instrument.{h,cpp}`,
   parsed by `tools/bench/tdeck_parse.py`); do not add a third layer.
8. **Do not change buffering mode to fix a missing redraw.** Rule out a missing invalidation first.

## 2. Why an object does not repaint

Pipeline: `lv_obj_invalidate` -> `lv_obj_invalidate_area` -> visibility gate
`lv_obj_area_is_visible()` -> MeshCom hook `lv_obj_invalidate_hook()` -> `_lv_inv_area` -> refresh
timer (16 ms) -> draw -> `flush_cb` (must call `lv_disp_flush_ready()`) -> `monitor_cb`.

An invalidation is dropped without any output when:

- the object or an ancestor has `LV_OBJ_FLAG_HIDDEN`, or its screen is not the active one,
- the area does not survive the ancestor clip chain, lies off screen or the object has zero size,
- it happens while rendering is in progress,
- a shared `lv_style_t` changed without `lv_obj_report_style_change()`,
- widget private data was written instead of using the setter,
- position or size was set to the value it already has,
- coordinates were read before `lv_obj_update_layout()`.

More than 32 separate areas between two refreshes do not lose anything but collapse to one full-screen
redraw (an unexplained slow frame).

Do not chase: a stalled tick (bound to `millis()`), a wrong display (one driver registered), a paused
refresh timer (every accepted invalidation resumes it).

`full_refresh = 1` repaints everything on any change and therefore hides missing invalidations. Do not
set it back as a fix. `lv_refr_now()` is only for forcing one acknowledgement frame before a
deliberately blocking step, never from a draw event or a flush callback.

## 3. Lost first transfer after another SPI user

Measured on DK5EN-14: **the first display transfer after an SD card access on the shared bus can be
lost by the panel.** The symptom looks like a redraw bug (a message tone plays, the bubble does not
appear until something else repaints). It is not an LVGL problem: the invalidation and the rendered
buffer are correct. With a tone-file lookup right before the flush, 0 of 30 messages appeared.

Countermeasure, on by default: `disp_flush()` sends one throw-away `NOP` transaction before the real
transfer (`--flushfix on|off`), which re-arms the SPI peripheral; with it, 30 of 30 appeared. Keep it,
and keep the switch to demonstrate the defect. Which SPI register the SD path disturbs is not known;
`--spitrace` prints register snapshots around each flush.

**The display cannot be read back.** The panel does not drive MISO, so `tft.readRect()` returns a
constant and `--screencrc` proves nothing about the glass. To show what was sent, compare the pushed
bytes (`--disptest`, `--framedump`); whether it is visible only an eye or a camera can tell. See
[tdeck-display-test.md](tdeck-display-test.md).

## 4. Buffers, DMA and throughput

One full-size buffer without DMA is legal and is not the cause of redraw bugs; it only forfeits
render/flush overlap. A full 320x240 flush at 40 MHz takes about 37 ms; a render plus flush of the
whole screen about 57 ms; partial refresh averaged under 8 ms when measured.

If DMA is introduced:

- draw buffers must be internal DMA-capable RAM (two buffers of 1/8 screen are about 38 KB); a PSRAM
  buffer makes the driver copy it per transfer,
- the LVGL object heap stays in PSRAM,
- a buffer must hold at least one full row of the widest area, else LVGL hangs,
- TFT_eSPI's `initDMA()` claims the SPI bus itself, which conflicts with `SPI.begin()` for the SD card,
- with `initDMA(false)`, `endWrite()` may release chip select while DMA is still clocking. Not
  verified; resolve on hardware first.

Partial refresh artifacts to know: stale rectangles (missing invalidation or wrong flush area),
ghosting (old position of a moved object not invalidated), wrong background colour in custom drawing
that assumed a full repaint.

## 5. Responsiveness

`lv_task_handler()` runs all timers one after the other on the loop task. Acknowledge first, do the
work later: set the visible state, then defer with `lv_async_call()`, a one-shot `lv_timer` or a state
machine that does a bounded amount per call. Blocking I/O belongs on a worker task that never calls
`lv_*` (as `queueDisplayText()` / `flushDeferredDisplayUpdates()` do).

**Open:** `touchpad_read()` calls `tft_on()` directly when the panel is dark, and that path runs
`tft.init()` with several hundred milliseconds of `delay()` inside the input callback. Setting a flag
and waking from `loop()` would take it off the timer stack. The wake already invalidates the screen.

Do not add a separate LVGL task while the flush is blocking: it only moves the freeze.

Animations are real SPI pushes here. Every scroll step repaints the whole scrolled container; use
`LV_ANIM_OFF` for scrolls the user did not ask for.

## 6. Audio

`src/esp32/esp32_audio.cpp`: one audio task (priority 3, core 1) owns the I2S driver and plays all
file and CW requests from a queue, so nothing audio runs on the loop task. Mute and driver teardown go
through the same queue, so the driver is never removed while it plays. The task takes the bus mutex
around the file lookup, the open and each `audio.loop()` read. The driver is released after an idle
time and installed again on the next sound.

Keep it that way: no playback call on the loop task, no `i2s_driver_uninstall()` outside the audio
task, priority just above the loop task. The library is the legacy `driver/i2s.h` generation; do not
apply 3.x advice to it. It writes one sample per `i2s_write()`; batching would mean patching vendored
code (fork only).

## 7. Fonts and text

The text fonts are `mc_font_latin_{12,14,16,18,20}` (`src/t-deck/fonts/`): ASCII from the built-in
Montserrat as fallback, U+00A0 to U+017F and some punctuation. `src/t-deck/tdeck_text_cover.h` says
which characters can be drawn and folds the rest; compare it with the `.c` files when a font changes
(`tools/tests/test_tdeck_fonts.py`). Received text is arbitrary UTF-8, so it goes through that filter.

- `lv_label_set_text()` never compares: it always invalidates and reallocates. Guard labels that are
  refreshed by a timer with a `strcmp`.
- `lv_label_set_text_static()` for literals and long-lived buffers; no `_fmt` in hot loops.
- `LV_LABEL_LONG_SCROLL*` animates forever. Use clip or wrap.
- Keep uncompressed fonts; compressed ones decode per glyph at draw time.

## 8. Widgets, lists, images

- The UI is one persistent screen with a tab view; no `lv_scr_load()`. The message list is a
  hand-built flex column, not `lv_list`.
- The message model is capped at 50 per tab (`MSG_TAB_MAX_MESSAGES`); the rendered list is trimmed to
  match (`msg_list_trim_view()`). Keep view and model in step on every new append path.
- Deleting an ancestor from a child's click handler is safe synchronously; `lv_obj_del_async` is only
  needed when deleting the object from its own `LV_EVENT_DELETE`.
- There is no working pop-up code: `lv_msgbox()` is declared and never defined, and the widget is
  disabled. A translucent full-screen backdrop costs several software compositing passes; use an
  opaque one.
- The map tile path is already right: each PNG is decoded once into a raw `lv_color_t` buffer in PSRAM
  and drawn as `LV_IMG_CF_TRUE_COLOR` from a variable source. Do not switch map tiles to file or
  indexed image sources.
- **PNG decoding is 55 to 60 % of the time to compose a map view** (about 95 ms per 256x256 tile,
  lodepng). A cache of decoded tiles in PSRAM or a format that needs no decoder is where to gain.

## 9. Memory: the allocator asymmetry

- `LV_MEM_CUSTOM_ALLOC ps_malloc`: **every LVGL object is in PSRAM**, whatever its size.
- The SDK sets `SPIRAM_MALLOC_ALWAYSINTERNAL=4096`: **every `String`, `new` or `std::vector` block up
  to 4 KB is taken from internal RAM**, larger ones from PSRAM.

Internal RAM is about 95 KB, PSRAM about 8 MB. A GUI defect can drain internal RAM while PSRAM looks
healthy. The instrument for it is `heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)`, not the
free heap.

Claims that were checked and refuted, do not re-investigate:

- A use-after-free in the map path was real but is not a heap leak: LVGL memory is PSRAM only, it
  corrupts at once and needs a person zooming.
- Short Arduino `String`s (up to 13 characters) do not allocate.
- The unbounded message view (fixed) grew PSRAM by about 2.8 KB per message, not internal RAM.
- Large buffers (raw PNG, decoded tile) land in PSRAM, not internal RAM; unchecked file sizes from the
  SD card are an input validation matter.
- The SPI bus is also serialised by the Arduino HAL bus lock, since TFT_eSPI and SD use the same
  `SPIClass`.
- The image cache size of 0 does not cause repeated tile decoding.

## 10. Observability

`--redrawlog on|off|refr|obj` enables the trace lines of `tdeck_debug.cpp`. The diagnostic commands
are only in instrument builds, except where noted in `--help`; all are off by default.

| Command                       | Output or effect                                                                             |
| ----------------------------- | -------------------------------------------------------------------------------------------- |
| `--redrawlog`                 | `[REDRAW]` per invalidation with backtrace (rate capped), `[REFRSTART]`, `[REFR]`, `[FLUSH]` |
| `--uistat`                    | tab, drawer, object count, list children, invalidation totals, heap, panel state             |
| `--tab`, `--drawer`           | navigation                                                                                   |
| `--injectmsg <dst> <text>`    | a message as if received by LoRa (use group 9999 or an own node)                             |
| `--playtone start/msg/<file>` | tones with explicit errors, ignores mute                                                     |
| `--mute on/off`               | mute, removes and installs the I2S driver                                                    |
| `--flushfix on/off`           | the NOP transaction of section 3                                                             |
| `--spitrace`                  | SPI register snapshots and bus user counts around each flush                                 |
| `--screencrc`                 | void on this hardware (constant readback)                                                    |
| `--disptest`                  | colour and geometry sequence, see [tdeck-display-test.md](tdeck-display-test.md)             |
| `--touch`                     | injected touch events                                                                        |
| `--tft on/off/state`          | panel sleep and wake                                                                         |

Harness: `tools/bench/tdeck_harness.py` (`--list` shows the scenarios).

A missing `[REDRAW]` line does not say whether the invalidation was never called or was gated by the
visibility check (the hook fires after it). Check the object tree as well.

| Stage                     | Signal                                                        |
| ------------------------- | ------------------------------------------------------------- |
| no invalidation           | no `[REDRAW]`: section 2                                      |
| queued but not drawn      | no `[REFRSTART]` within one period: starved or nested handler |
| drawn but not flushed     | no `[FLUSH]`: stuck in draw or on the mutex                   |
| flushed but not on screen | section 3                                                     |

- `LV_USE_LOG 1` with `lv_log_register_print_cb()` is the biggest free diagnostic; prefix the output,
  and revert it before shipping (`printf` above 64 B allocates).
- `monitor_cb` reports render plus flush, because the flush is synchronous.
- `LV_USE_PERF_MONITOR` ignores small refreshes; do not use it for partial refresh.
- `Serial.printf` blocks while the USB ring is full: heavy tracing stalls the task being measured.

## 11. Open questions

- Chip select timing with `initDMA(false)`.
- 80 MHz SPI on this board; never measured.
- Which register the SD path leaves behind (section 3).
- Whether the GT911 driver offers an interrupt mode.
