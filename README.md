# Smart Medicine Dispenser

Web app and ESP32 firmware for the **Smart Medicine Dispenser**, an IoT capstone project in Digital Electronics at KR Mangalam University.

The dispenser rewards a daily habit done during a set time window. When you tap **I did it** in the app it gives you one small reward (a candy or token), and a latch stops a second reward until the window closes.

```
H = habit confirmed ("I did it" in the app)
D = T · H · S · Q'    dispense   (servo + green LED)
R = S'                refill     (red LED)
Latch Q: Set = D, Reset = NOT T
```

## What's in here

```
web/                         the app (plain HTML, CSS and JavaScript, no build step)
firmware/SmartHabitDispenser Arduino sketch for the ESP32, which also serves the app
tools/embed_web.py           packs web/ into the firmware (run after changing the app)
tools/mock_device.py         a fake dispenser for working on the app without hardware
```

The app has four screens:

- **Today**: a live drawing of the dispenser (LCD, LEDs, gate and tray), the habit window, an "I did it" button, the streak, and where you are in the habit cycle.
- **Logic**: the T, H, S and Q inputs, the D and R equations lighting up term by term, the truth table and SR latch with the current row highlighted, a 60-second signal trace (timing diagram), and the report's five test cases, which you can run with one button.
- **History**: an 8-week calendar, current and longest streak, completion rate and an activity log.
- **Settings**: habit name, reward, window times, Simulator or real dispenser, and hardware tests (gate, clock).

It runs in two modes:

| Mode | When to use it |
|---|---|
| **Simulator** | No hardware needed. A software copy of the dispenser runs in the browser. Use **Force open** on the Logic screen to demo the window at any time of day. |
| **My dispenser** | The app talks to the ESP32 over Wi-Fi. When the ESP32 serves the page itself, the app connects to it automatically. |

## Try the app without hardware

You need Python 3 (already on most laptops).

```
python tools/mock_device.py --no-api
```

Open http://localhost:8080. The app starts in Simulator mode.

To try **device mode** against a fake dispenser that speaks the same API as the ESP32:

```
python tools/mock_device.py
```

Open http://localhost:8787. To pretend the container is empty:
`curl -X POST -d S=0 http://localhost:8787/api/mock`

## Hardware

Wire only the parts below, on the pins from Figure 2 of the report. This build confirms the habit with "I did it" in the app. All grounds are common, and power comes from 5 V USB.

| Part | ESP32 pin | Notes |
|---|---|---|
| IR obstacle sensor OUT | GPIO26 | VCC 3V3, GND (active LOW: LOW = item present) |
| SG90 servo signal | GPIO13 | VCC 5 V (VIN), GND |
| Green LED | GPIO18 | through 220 Ω, cathode to GND |
| Red LED | GPIO19 | through 220 Ω, cathode to GND |
| *Optional* 16x2 I2C LCD | SDA 21, SCL 22 | set `USE_LCD 1` in `config.h` |
| *Optional* DS3231 RTC | SDA 21, SCL 22 | set `USE_RTC 1` in `config.h` |
| *Optional* push button | GPIO27 | other leg to GND; set `USE_BUTTON 1` in `config.h` |

Leave GPIO27 unconnected when the button is not fitted.

The LCD and RTC come from the hand-written build notes. They are off by default because the report uses network time and has no LCD.

## Flash the ESP32

1. Install the **Arduino IDE** (2.x).
2. In **Boards Manager**, install **esp32 by Espressif Systems**. Select the board **ESP32 Dev Module**.
3. In **Library Manager**, install **ESP32Servo**. For the optional parts, also install **LiquidCrystal I2C** (by Frank de Brabander) and **RTClib** (by Adafruit).
4. In `firmware/SmartHabitDispenser/`, copy `secrets.example.h` to `secrets.h` and fill in your Wi-Fi name and password. `secrets.h` is never committed.
5. Open `firmware/SmartHabitDispenser/SmartHabitDispenser.ino` and click **Upload**.
6. Open **Serial Monitor** at 115200 baud. It prints the address to open, for example `http://192.168.1.40`. It also works as `http://habit-dispenser.local` on most laptops and iPhones.

Other settings, such as gate angles and time zone, are in `config.h`. The time zone defaults to India (`IST-5:30`).

### No Wi-Fi? Use the dispenser's hotspot

If the ESP32 cannot join Wi-Fi within 15 seconds (for example, a college network with a login page), it starts its own hotspot:

- Network: `HabitDispenser`, password `habit1234`
- Then open http://192.168.4.1
- There is no internet on the hotspot, so go to **Settings → Set clock from this phone** once.
- On Android, if asked, choose to stay connected even though the network has no internet.

### After changing the app

The ESP32 serves a copy of `web/` that is built into the firmware. After editing anything in `web/`, run:

```
python tools/embed_web.py
```

Then upload the sketch again.

## API

All responses are JSON. POST bodies are form-encoded (`a=1&b=2`).

| Request | What it does |
|---|---|
| `GET /api/status?since=<id>` | signals T H S Q D R, settings, count, 64-day history, and events newer than `id` |
| `POST /api/press` | confirms the habit ("I did it" in the app) |
| `POST /api/config` | `habit`, `reward`, `start`, `end` (HH:MM) |
| `POST /api/override` | `mode` = `auto`, `open` or `closed` (for demos) |
| `POST /api/test` | `what` = `gate`; does not count as a reward |
| `POST /api/time` | `epoch` = Unix seconds, to set the clock without internet |

## Changes from the report

These address items in the report's *Limitations* and *Future work* sections:

- **Count, latch and history survive a power cut.** They are stored in the ESP32's flash using Preferences.
- **Mobile interface and history.** The app works on phones, and the device keeps 64 days of history that the app shows as a calendar and streaks.
- **Works without internet.** The hotspot fallback, the clock set from the phone and the optional RTC mean the dispenser does not depend on campus Wi-Fi.
- **No push button.** H comes from "I did it" in the app. A button can be added later with `USE_BUTTON 1`.
- **The gate opens without blocking** (no `delay(2000)`), so the web page stays responsive while a reward drops.

The logic (D, R and the latch) is exactly as written in the report.

## Hosting the app online

`web/` is a static site, so it can go on GitHub Pages, Netlify or Vercel. A page served over **https** can only use the **Simulator**, because browsers block https pages from calling an `http://` device on your local network. To control the real dispenser, open the app from the dispenser's own address.




