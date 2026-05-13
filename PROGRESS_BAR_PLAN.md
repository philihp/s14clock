# Progress Bar Mode for S14Clock

Add a new display mode that renders a horizontal progress bar across the
14-segment LED display, driven by a value (0–100) settable via the web API.

## Goals

1. New token `~P` that expands to a 24-wide (or 12-wide) progress bar using
   sub-digit segment fills for high resolution.
2. New HTTP endpoint `/progress?value=N` (N is 0–100) that sets the current
   progress value. Subsequent renders of any content slot containing `~P`
   will use the new value.
3. Plays nicely with existing transitions (SHIFT, DRIP, etc.) where it makes
   sense; falls back to a no-transition render where it doesn't.

## Hardware scope

Implement for **V3 hardware first** (24 digits, charlieplexed, no 74HC154).
Gate the token implementation with a runtime check so it degrades to blanks
on V2/V2L rather than rendering corrupted glyphs:

```c
if (_num_of_digits != 24 || _enable_154) {
    // emit spaces instead of progress glyphs
}
```

Leave a `TODO` comment noting that V2 and V2L variants would need their own
segment masks derived from `ver2.h` / `ver2l.h`.

## CRITICAL — verify segment bit constants empirically before writing code

**Do not trust any segment-bit values from the chat conversation.** The font
tables in `s14clock_firmware/ver3.h` encode segment-to-IO-pin mappings that
differ between hardware revisions, and the chat sketch used guessed constants.

Before implementing, do this:

1. Read `s14clock_firmware/map.h` end to end. It documents the IO/segment
   mapping and likely has named constants you can reuse.
2. Read the comment block in `s14clock_firmware.ino` near line 150 that
   shows the 14-segment layout (segments a, b, c, d, e, f, g, G, h, i, j,
   k, l, m, dp).
3. Decode the V3 font table by inspecting known glyphs in `ver3.h`:
   - `asciiA['-' - 0]` = `0x00000204` → that's the middle bars (g + G).
   - `asciiA['_' - 0]` = (look it up) → that's segment d (bottom).
   - `asciiA['0' - 0]` = `0x00007180` → segments a+b+c+d+e+f (no middle).
   - `asciiA['|' - 0]` and `asciiA[']' - 0]` etc. help isolate verticals.
4. From those, derive single-segment bit masks for: `a` (top), `d` (bottom),
   `g`+`G` (middle pair), `b`+`f` (upper outer verticals), `c`+`e` (lower
   outer verticals). Document each constant with the glyph you derived it
   from in a comment.
5. If derivation is ambiguous, write a small test sketch that lights one
   bit at a time across `_chr_buf` and observe — but only fall back to this
   if static analysis fails.

The `s14clock_firmware/zf.pl` and `zf1.pl` Perl scripts generate the font
tables; reading them may also clarify the segment encoding.

## Implementation steps

### Step 1: Add segment bit constants and progress glyphs

In `s14clock_firmware/s14clock_firmware.ino`, near the other globals (around
line 140, after the `_settings` struct), add:

```c
// V3 segment bit constants — derived from ver3.h font table (see comments)
// VERIFY THESE before using
#define SEG_V3_A   0x????????  // top bar — derived from glyph '?'
#define SEG_V3_D   0x????????  // bottom bar — derived from glyph '_'
#define SEG_V3_G   0x00000204  // middle bars (g + G) — from glyph '-'
#define SEG_V3_BF  0x????????  // upper verticals (b + f)
#define SEG_V3_CE  0x????????  // lower verticals (c + e)

// 5-level progress fill, bottom-up
static const uint32_t progress_glyphs_v3[5] = {
    0,                                                          // 0/4 empty
    SEG_V3_D,                                                   // 1/4
    SEG_V3_D | SEG_V3_CE,                                       // 2/4
    SEG_V3_D | SEG_V3_CE | SEG_V3_G,                            // 3/4
    SEG_V3_D | SEG_V3_CE | SEG_V3_G | SEG_V3_BF | SEG_V3_A,     // 4/4 full
};

// Approximate "on time" for brightness PWM — match the scale used by
// asciiOnOff (count of lit segments × small constant). Tune empirically.
static const uint8_t progress_onOff_v3[5] = { 1, 2, 3, 4, 6 };

static uint8_t _progress = 0;  // 0–100, set via /progress endpoint
```

Use `0x80`–`0x84` as the ASCII range for the 5 progress glyphs. These are
currently in the alternate-font region; check `ver3.h` to confirm 0x80–0x84
aren't used by an active alternate set, and if they are, pick a different
contiguous range and document it.

### Step 2: Hook the font lookup in `scan()`

In `scan()` (around line 254), replace:

```c
uint32_t font = _font[_chr_buf[d+_excess_shift]];
```

with:

```c
uint8_t ch = _chr_buf[d+_excess_shift];
uint32_t font;
if (ch >= 0x80 && ch <= 0x84) {
    font = progress_glyphs_v3[ch - 0x80];
} else {
    font = _font[ch];
}
```

And matching the `_onOff` lookup a few lines later (around line 261):

```c
on = _onOff[_chr_buf[d+_excess_shift]];
```

becomes:

```c
{
    uint8_t ch = _chr_buf[d+_excess_shift];
    on = (ch >= 0x80 && ch <= 0x84)
        ? progress_onOff_v3[ch - 0x80]
        : _onOff[ch];
}
```

(Or refactor to read `ch` once at the top of the block.)

**Important:** `scan()` runs at 40 kHz in an ISR. Keep the special-case
branch minimal. Don't add logging, don't add bounds checks beyond what's
shown. The existing code reads `_chr_buf` without bounds checks too.

### Step 3: Add `~P` token to `macroSub`

In `macroSub()` (around line 1485), extend the token character set:

```c
// change:
if (*sp == '~' && (strchr("~1234WwRrUuDdXx+-!<>=", *(sp+1)))) {
// to:
if (*sp == '~' && (strchr("~1234WwRrUuDdXx+-!<>=P", *(sp+1)))) {
```

Then inside that block, alongside the other token handlers, add:

```c
if (*sp == 'P') {
    // V3 only — emit spaces on other hardware
    if (_num_of_digits != 24 || _enable_154) {
        for (uint8_t i = 0; i < _num_of_digits; i++) *dp++ = ' ';
    } else {
        uint16_t pct = _progress > 100 ? 100 : _progress;
        // 4 fill levels per digit × 24 digits = 96 total steps
        uint16_t total_steps = _num_of_digits * 4;
        uint16_t filled = (pct * total_steps + 50) / 100;
        for (uint8_t i = 0; i < _num_of_digits; i++) {
            uint8_t level = filled >= 4 ? 4 : filled;
            *dp++ = 0x80 + level;
            filled = filled > 4 ? filled - 4 : 0;
        }
    }
}
```

### Step 4: Add the `/progress` web endpoint

In `setupWebServer()` (around line 1306), add:

```c
server.on("/progress", handleProgress);
```

Define `handleProgress` near the other handlers (e.g., near `handleFix`):

```c
void handleProgress() {
    if (server.hasArg("value")) {
        int v = server.arg("value").toInt();
        _progress = v < 0 ? 0 : (v > 100 ? 100 : v);
        server.send(200, "text/plain", "OK");
    } else {
        server.send(400, "text/plain", "missing value param");
    }
}
```

Forward-declare it near the top of the file alongside `macroSub` and
`wordTime` if needed.

### Step 5: Add a default content slot for testing (optional)

In `resetConfig()` (around line 672), consider populating one of the unused
slots with `~P` so the feature is discoverable. Don't enable it by default
(`use` flag stays `' '`) — just have it present:

```c
strcpy(_settings.text[7], "~P");
strcpy(_settings.addn[7], "");
```

But only if slot 7 isn't already meaningfully used. Check first.

### Step 6: Document the new token in `index.md`

Add an entry to the token reference table in `index.md`:

```
~P    24-character progress bar (V3 hardware only)
      Value set via /progress?value=N (N is 0-100)
```

## Testing

1. Build: `pio run --target upload` from the repo root.
2. After flashing, connect to WiFi as documented.
3. Use the web UI to set content slot 7 (or any unused slot) to `~P` and
   enable its `use` flag.
4. From a terminal:
   ```
   curl 'http://<clock-ip>/progress?value=0'    # should be empty
   curl 'http://<clock-ip>/progress?value=50'   # should be half full
   curl 'http://<clock-ip>/progress?value=100'  # should be fully lit
   curl 'http://<clock-ip>/progress?value=25'   # ~6 digits fully lit
   ```
5. Verify smooth visual gradient between intermediate values (try 1, 4, 8,
   12, ... up to 100 in steps).

## Things to watch for

- **Brightness mismatch.** If progress glyphs look noticeably brighter or
  dimmer than text, tune `progress_onOff_v3[]`. The existing `_onOff`
  pattern weights by lit segment count.
- **Transition weirdness.** SHIFT and DRIP should treat progress chars as
  ordinary bytes and scroll them. FLIP iterates `'0'`–`'Z'` through the
  middle of transitions, which will look wrong for progress glyphs. For
  now, accept that as a known limitation. A follow-up could detect a
  progress-only buffer and skip the FLIP animation.
- **Cycling and rotation.** If `OPT_ROTATED` is set, the bar will render
  right-to-left. That's probably fine and follows the convention of the
  rest of the display.
- **`_excess` scrolling.** A pure `~P` content is exactly 24 chars so it
  won't trigger excess-shift scrolling. If someone combines `~P` with
  other text, that's their problem — document it.

## Don't do

- Don't refactor `scan()` beyond the minimum needed. It's an ISR running
  at 40 kHz and the existing code is carefully tuned.
- Don't add a new file unless strictly necessary; the conventions in this
  repo are to keep firmware in `s14clock_firmware.ino` and per-hardware
  constants in `verN.h`.
- Don't add semicolons-or-similar style "fixes" to surrounding code. Match
  the existing style: K&R-ish braces, trailing `//if`/`//while` comments
  on closing braces, comment-tag dated edits (`// cYYMMDD ...`) for any
  notable changes.
- Don't `Serial.println()` anything — the recent v2.04 release notes
  specifically removed those because they caused crashes.

## When done

Print a unified diff of the changes and a one-paragraph summary of what
was modified, including which segment bit constants you derived and from
which reference glyphs.
