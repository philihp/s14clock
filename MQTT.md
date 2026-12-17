# MQTT and Home Assistant

This firmware connects the S14Clock to an MQTT broker. The clock then shows in Home Assistant as one device. Other programs on the network can also send messages and a quota bar to the clock.

## 1. Set up the broker

1. In Home Assistant, install the **Mosquitto broker** add-on and start it.
2. Add the **MQTT** integration. Home Assistant finds the add-on.
3. Make a Home Assistant user for the clock, for example `s14clock`. The Mosquitto add-on accepts Home Assistant users.

## 2. Set up the clock

1. Build and flash the firmware: `pio run -e lolin_s2_mini -t upload`. You can also upload `firmware.bin` on the `/update` page.
2. Open `http://<clock-ip>/mqtt`.
3. Type the broker host (for example `homeassistant.local`), the port (`1883`), the user and the password.
4. Click **Save**. The page shows `connected` when the clock connects.
5. Write down the **Topic base**, for example `s14clock/A1B2C3`. Scripts need it.

The clock keeps these settings in their own storage area. A **Config Reset** on the main page does not erase them. To turn MQTT off, clear the host and save.

## 3. Home Assistant entities

The clock uses MQTT discovery. Home Assistant shows one device, **S14Clock**, with these entities:

| Entity | Type | Function |
|---|---|---|
| Message | text | Shows the text on the clock. The clock tokens and `strftime` codes work, for example `~R` or `%H:%M`. Maximum 48 characters. An empty text clears the message. |
| Duration | number (s) | Time that a message or the bar stays on the clock. `0` keeps it until you clear it. |
| Clear | button | Removes the message or the bar. The clock shows its usual content again. |
| Override | binary sensor | `on` while a message or the bar is on the clock. |
| Brightness | number 0–3 | Display brightness. The clock saves it. |
| 5-hour quota used | number (%) | Used 5-hour quota. A new value shows the quota gauges. |
| Weekly quota used | number (%) | Used weekly quota. A new value shows the quota gauges. |

When you push the clock button during a message, the message stops. The **Override** sensor then changes to `off`.

## 4. The quota bar

The display shows two gauges, one in each half, and a box in the middle. Each gauge has a number and a bar:

```
 digit:  1  2 | 3  4  5  6  7  8  9 10 11 | 12 13 | 14 15 16 17 18 19 20 21 22 | 23 24
         5h % | [## 5-hour used ##>       |  box  |        <## weekly used ##] | wk %
```

- **Digits 1–2: 5-hour quota, in percent.**
- **Digits 3–11: 5-hour bar.** The bar starts next to the number. When you use more quota, the bar becomes longer, away from the number.
- **Digits 12–13: box.** It shows the time left in the 5-hour window (see "The box" below).
- **Digits 14–22: weekly bar.** The bar starts next to the weekly number. When you use more quota, the bar becomes longer, away from that number.
- **Digits 23–24: weekly quota, in percent.**

The numbers show the percent used, rounded down. Thus the gauges rise like a tachometer, and `FU` means that you reached the limit:

| Used | 5-hour number (digits 1–2) | Weekly number (digits 23–24) |
|---|---|---|
| 100 % | `FU` | `FU` |
| 42.9 % | `42` | `42` |
| 7.8 % | `7` in digit 1, digit 2 blank | digit 23 blank, `7` in digit 24 |
| no value yet | `--` | `--` |

Each digit of a bar has 14 steps, one for each segment, so each bar has 126 steps (1 step = 0.79 %). In one digit, the segments come on one at a time, column by column. In each column, the upper segment comes on before the lower segment. The top bar and the bottom bar come on before the last column.

| Step | Bar from the left | Bar from the right |
|---|---|---|
| 1 | upper-left vertical | upper-right vertical |
| 2 | lower-left vertical | lower-right vertical |
| 3 | upper-left diagonal | upper-right diagonal |
| 4 | left middle bar | right middle bar |
| 5 | lower-left diagonal | lower-right diagonal |
| 6 | upper center vertical | upper center vertical |
| 7 | lower center vertical | lower center vertical |
| 8 | upper-right diagonal | upper-left diagonal |
| 9 | right middle bar | left middle bar |
| 10 | lower-right diagonal | lower-left diagonal |
| 11 | top bar | top bar |
| 12 | bottom bar | bottom bar |
| 13 | upper-right vertical | upper-left vertical |
| 14 | lower-right vertical (all 14 segments) | lower-left vertical (all 14 segments) |

Examples:

- 16.67 % of the 5-hour quota used: digits 1–2 show `16`. That is 21 of 126 steps, so digit 3 is full, digit 4 has 7 segments, and digits 5–11 are empty.
- 50 % of the weekly quota used: digits 23–24 show `50`. That is 63 steps, so digits 19–22 are full, digit 18 has 7 segments, and digits 14–17 are empty.

If the clock has no value for a half, that bar stays empty and its number shows `--`. The firmware finds the segments from the characters of the font (`L`, `H`, `K`, `X`, `F`, `T`, `u`, `\`, `'`, `-`, `_`). Thus the bar works on all hardware versions and also when the display is rotated. On 12-digit hardware, each half has 2 number digits, a 3-digit bar and one box digit.

### The box

Digits 12 and 13 make a box. The 8 border segments are always on: the top bar, the bottom bar and the two outer verticals of each digit. The box looks like `[  ]`.

The 20 segments inside the box show the time left in the 5-hour window. These are the 8 diagonals and middle bars of each digit, and the 4 verticals between the two digits.

| Time in the window | Inside segments on | Look |
|---|---|---|
| Start, and before the window | 20 | `[**]` |
| Each 1/21 of the window (about 14.3 minutes) | 1 less | |
| Last 1/21 of the window, and after its end | 0 | `[  ]` |

The segments go out from top to bottom, in 5 levels of 4 segments:

| Level | Segments |
|---|---|
| 1 | Upper verticals: the upper center vertical of each digit, and the 2 upper verticals between the digits |
| 2 | Upper diagonals |
| 3 | Middle bars |
| 4 | Lower verticals: the lower center vertical of each digit, and the 2 lower verticals between the digits |
| 5 | Lower diagonals |

Inside one level, the order is random. The order is the same for all of one window, and a new window has a new order. A PCG32 generator, seeded with the window end time rounded to the minute, shuffles each level. Thus a few seconds of difference in the end time do not change the order.

The clock calculates the box from its own NTP time once each second while the gauges show. It needs the window end time in `five_hour_resets_at` (section 5). If the clock does not have that time, or its NTP time is not set, the box digits stay dark.

### Change the layout

The layout above is the default. To change it:

1. Open `http://<clock-ip>/gauges`, or click "Quota gauges" on the main page.
2. For each zone, type the first digit and the last digit. Digits are counted from 1 at the left.
3. Select the direction of each bar, the alignment of each number, and "leading zero" if you want it.
4. Click "Save and show for 10 s" to see the result on the clock.

| Zone | Digits | Setting |
|---|---|---|
| 5-hour number, Weekly number | 2 | Alignment and leading zero. They apply to a percent below 10: `07` with a leading zero, `7 ` (left) or ` 7` (right) without. |
| 5-hour bar, Weekly bar | 1 or more | Direction. "left to right" lights the left digit first. "right to left" lights the right digit first. |
| Hourglass (the box) | 2 | None. |

Rules:

- A zone with the two fields empty does not show. Digits that no zone uses stay dark.
- The zones can be in any sequence on the display.
- Two zones cannot use the same digit. If the input is not correct, the page shows the cause and saves nothing.
- "Save and show for 10 s" shows the last quota values. If the clock has none, it shows 42 % and 67 % and a full box.
- "Defaults" erases the saved layout.
- The "Layout" line shows the saved layout, one character for each digit, for example `55>>>>>>>>>[]<<<<<<<<<WW`.

The clock keeps the layout in flash memory. "Reset Configuration" on the main page does not erase it.

## 5. MQTT topics

`<base>` is the topic base from the `/mqtt` page, for example `s14clock/A1B2C3`.

| Topic | Direction | Payload |
|---|---|---|
| `<base>/show` | to clock | `{"text":"MEETING IN 10","duration":600,"transition":"flash"}`. `duration` and `transition` are optional. `transition` is `none`, `shutter`, `shift`, `drip`, `flip`, `flash` or `spin` (or 0–6). Without it, the clock uses the transition in its settings. |
| `<base>/quota` | to clock | `{"five_hour":16.67,"weekly":50,"five_hour_resets_at":1796900400,"duration":300}`. All keys are optional. `five_hour_resets_at` is the end of the 5-hour window, in Unix seconds. |
| `<base>/clear` | to clock | Any payload. |
| `<base>/message/set` | to clock | Plain text. Uses the Duration value. |
| `<base>/duration/set` | to clock | Seconds, 0–86400. |
| `<base>/brightness/set` | to clock | 0–3. |
| `<base>/quota/five_hour/set` | to clock | Percent, 0–100. |
| `<base>/quota/weekly/set` | to clock | Percent, 0–100. |
| `<base>/status` | from clock | `online` or `offline` (last will). Retained. |
| `<base>/message`, `/override`, `/duration`, `/brightness`, `/quota/five_hour`, `/quota/weekly` | from clock | Current state. Retained. |

All percent values are the **used** quota. The firmware shows any percent that it gets; desk-agent sends the used quota.

## 6. Send from a computer

The `tools/s14send` folder has a small Node.js program.

```sh
cd tools/s14send
npm install
export S14_TOPIC=s14clock/A1B2C3
export S14_MQTT_URL=mqtt://homeassistant.local:1883
export S14_MQTT_USER=s14clock
export S14_MQTT_PASS=...

./s14send.mjs quota --five-hour 62.5 --weekly 81 --duration 300
./s14send.mjs show "STANDUP IN 5" --duration 300
./s14send.mjs clear
npm test
```

You can also use `mosquitto_pub`:

```sh
mosquitto_pub -h homeassistant.local -u s14clock -P ... \
  -t s14clock/A1B2C3/quota -m '{"five_hour":62.5,"weekly":81}'
```

## 7. Example: calendar warning in Home Assistant

This automation needs a calendar entity in Home Assistant, for example from the Google Calendar integration. Change `calendar.work` and the device entity to your names.

```yaml
alias: S14Clock - next event warning
triggers:
  - trigger: calendar
    event: start
    offset: "-0:10:00"
    entity_id: calendar.work
actions:
  - action: mqtt.publish
    data:
      topic: s14clock/A1B2C3/show
      payload: >-
        {{ {"text": (trigger.calendar_event.summary | upper)[:14] ~ " IN 10",
            "duration": 600} | tojson }}
```

## Notes

- The firmware tries to connect to the broker every 5 seconds. During a try, the web page and the button do not respond for a maximum of 2 seconds. The display continues to work, because a timer interrupt drives it.
- A new `<base>/quota` message while the bar is on the clock redraws it in place, without a blank frame. desk-agent sends the bar again each minute while you use Claude.
- While the bar is on the clock, character codes `0xE1`–`0xFE` are bar and box segments. At other times they are Aurebesh characters, as before.
- `test/bar_math_test.c` tests the bar layout and the layout check, the box, the PCG32 generator (with the published test values) and the segment groups on all font tables: `cc -std=c99 -o /tmp/bar_test test/bar_math_test.c && /tmp/bar_test`
