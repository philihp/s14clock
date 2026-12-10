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
| 5-hour quota | number (%) | Remaining 5-hour quota. A new value shows the quota bar. |
| Weekly quota | number (%) | Remaining weekly quota. A new value shows the quota bar. |

When you push the clock button during a message, the message stops. The **Override** sensor then changes to `off`.

## 4. The quota bar

The bar uses two halves of the display:

```
 digit:  1  2  3  4  5  6  7  8  9 10 11 12 | 13 14 15 16 17 18 19 20 21 22 23 24
         [## 5-hour remaining ##>          |          <## weekly remaining ##]
```

- **Left half (digits 1–12): 5-hour quota.** The bar starts at the left border. When the quota decreases, the bar becomes shorter toward the left border.
- **Right half (digits 13–24): weekly quota.** The bar starts at the right border. When the quota decreases, the bar becomes shorter toward the right border.

Each digit has 14 steps, one for each segment, so each half has 168 steps (1 step = 0.6 %). In one digit, the segments come on one at a time, column by column. In each column, the upper segment comes on before the lower segment. The top bar and the bottom bar go across the full digit, so they come on last.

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
| 11 | upper-right vertical | upper-left vertical |
| 12 | lower-right vertical | lower-left vertical |
| 13 | top bar | top bar |
| 14 | bottom bar (all 14 segments) | bottom bar (all 14 segments) |

Examples:

- 16.67 % of the 5-hour quota (2/12): digits 1–2 are full and digits 3–12 are empty.
- 50 % of the weekly quota: digits 13–18 are empty and digits 19–24 are full.

If the clock has no value for a half, that half stays empty. The firmware finds the segments from the characters of the font (`L`, `H`, `K`, `X`, `F`, `T`, `u`, `\`, `'`, `-`, `_`). Thus the bar works on all hardware versions and also when the display is rotated. On 12-digit hardware, each half has 6 digits.

## 5. MQTT topics

`<base>` is the topic base from the `/mqtt` page, for example `s14clock/A1B2C3`.

| Topic | Direction | Payload |
|---|---|---|
| `<base>/show` | to clock | `{"text":"MEETING IN 10","duration":600}`. `duration` is optional. |
| `<base>/quota` | to clock | `{"five_hour":16.67,"weekly":50,"duration":300}`. All keys are optional. |
| `<base>/clear` | to clock | Any payload. |
| `<base>/message/set` | to clock | Plain text. Uses the Duration value. |
| `<base>/duration/set` | to clock | Seconds, 0–86400. |
| `<base>/brightness/set` | to clock | 0–3. |
| `<base>/quota/five_hour/set` | to clock | Percent, 0–100. |
| `<base>/quota/weekly/set` | to clock | Percent, 0–100. |
| `<base>/status` | from clock | `online` or `offline` (last will). Retained. |
| `<base>/message`, `/override`, `/duration`, `/brightness`, `/quota/five_hour`, `/quota/weekly` | from clock | Current state. Retained. |

All percent values are the **remaining** quota, not the used quota.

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
- While the bar is on the clock, character codes `0xE1`–`0xFD` are bar segments. At other times they are Aurebesh characters, as before.
- `test/bar_math_test.c` tests the bar layout and the segment groups on all font tables: `cc -std=c99 -o /tmp/bar_test test/bar_math_test.c && /tmp/bar_test`
