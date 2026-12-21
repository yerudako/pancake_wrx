# 🚗 WRX Gauge: how it works

*Turning a tiny round screen into an extra dashboard for a Subaru WRX, explained like you're 13.*

## 1. The big idea

Your car has a computer called the **ECU** (Engine Control Unit). It's always measuring things, like how hard the turbo is pushing and whether the engine is "knocking". The dashboard only shows a few of those. We'll **ask the ECU for the rest** and show the answers on a little round screen.

```mermaid
flowchart LR
  ECU["🧠 Car ECU"] -- "CAN bus (wires)" --> D["🔌 OBDLink CX dongle"]
  D -- "Bluetooth LE" --> S["📟 ESP32 round screen"]
```

It works like texting. The screen asks the dongle "what's the boost?", the dongle passes the question to the car over its internal wires, and the answer comes back the same way, about 10–20 times a second.

## 2. The parts

- **📟 Screen: Waveshare ESP32-S3-Touch-AMOLED-1.75.** A tiny computer (an **ESP32-S3** chip) with a 466×466 round touch screen. It runs *our* program, which is called **firmware**, and it talks Bluetooth Low Energy (BLE). [Waveshare wiki](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75)
- **🔌 Dongle: OBDLink CX.** Plugs into the car's **OBD-II port**, under the steering wheel by your left knee. It turns the car's internal network into something you can reach over Bluetooth. [OBDLink CX](https://www.obdlink.com/products/obdlink-cx/)
- **🧠 Car: 2008–2014 WRX (2.5 L turbo).** Its computers talk to each other on a network called **CAN bus**. [What is CAN?](https://en.wikipedia.org/wiki/CAN_bus)

## 3. What we'll show, and why it matters

- **Boost (psi).** How much extra air the turbo pushes into the engine. Negative means vacuum (cruising); positive means the turbo is working. We calculate it as *pressure inside the engine's intake minus the air pressure outside*.
- **Knock: FBKC, FLKC, IAM.** "Knock" is fuel exploding at the wrong moment, which is bad for the engine. The ECU protects it by pulling back the spark timing.
  - **FBKC:** how much it's pulling back right now.
  - **FLKC:** how much it has learned to pull back over time.
  - **IAM:** its overall confidence (1.0 is perfect).
  - Anything below 0 (or IAM below 1) is a warning sign. [RomRaider: how Subaru knock control works](https://www.romraider.com/forum/viewtopic.php?t=6110)
- **Coolant temperature (°C).** Don't drive hard until it's around 80 °C or higher.
- **AFR (air/fuel ratio).** How much air there is for each bit of fuel. It's about 14.7 when cruising and should drop to about 11 under boost, because the extra fuel keeps the engine cool.
- **Volts.** Battery and alternator health. About 14 V with the engine running is good.

## 4. Two "languages" the car speaks

- **OBD-II** is the standard every car since 1996 must speak. It gives us boost, coolant, AFR and volts. Each question is a short code called a **PID**; for example, `010B` asks for the pressure inside the intake. [List of PIDs](https://en.wikipedia.org/wiki/OBD-II_PIDs)
- **SSM (Subaru Select Monitor)** is Subaru's own language, and the knock values are only available through it. We ask the ECU to read specific spots in its memory. Those spots move around between ECU software versions, so we ask the ECU for its ID first, then look the spots up in [RomRaider](https://www.romraider.com/)'s definition files.

## 5. The software

- [**PlatformIO**](https://platformio.org/) is the "workshop". It turns our code into firmware and copies it onto the board over USB (COM4).
- The [**Arduino**](https://docs.arduino.cc/) framework is a friendly way to write programs for small chips. A program has `setup()`, which runs once, and `loop()`, which runs forever.
- [**LVGL**](https://docs.lvgl.io/8.4/) is a graphics library. It draws the arcs, numbers and colours, and handles taps.
- **Drivers:**
  - [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) knows how to send pixels to this screen's display chip (CO5300).
  - [SensorLib](https://github.com/lewisxhe/SensorLib) reads the touch chip (CST9217).

### How the code is organised

- `platformio.ini` holds the build settings: which chip, which libraries and which USB port.
- `include/board.h` is the wiring map: which chip pins connect to the screen and the touch chip.
- `src/data_source.h` is where the numbers come from.
  - Today it's a **simulator** that fakes a drive (cruise → full boost → lift off), so we can build the screens before the dongle arrives.
  - Later we add a **Bluetooth source** with the same shape and swap it in, like changing a battery.
- `src/detect.h` listens in the background for the OBDLink's Bluetooth "hello" (its advertisement) so the gauge knows which car it's in.
- `src/subaru.h` is the real Subaru source: it connects to the OBDLink over Bluetooth, sends it [ELM327 `AT` commands](https://www.elmelectronics.com/wp-content/uploads/2017/01/ELM327DS.pdf), asks the ECU for OBD-II values ([PID list](https://en.wikipedia.org/wiki/OBD-II_PIDs)) and Subaru's own SSM values ([RomRaider](https://www.romraider.com/)).
- `src/log.h` is the gauge's diary (see section 8).
- `src/main.cpp` sets up the screen and touch, draws the pages and refreshes them about 20 times a second.

## 6. Modes: SIM, SUBARU and MINI

There's no button. The gauge **figures out which car it's in by itself**, like a phone that switches to car mode when it hears the car's Bluetooth.

1. It starts in **SIM** (fake numbers) and shows every page.
2. Every 15 s it scans Bluetooth for 5 s. If it sees a device named **OBDLink**, it switches to **SUBARU**: Boost, Knock and Overview pages.
3. **MINI** switches on when the gauge's voltage sensor sees 12 V (checked every 2 s), or when you type `mini` over USB. It then talks to the R1 ECU on its [K-line](https://en.wikipedia.org/wiki/On-board_diagnostics#OBD-II_signal_protocols) wire through a small [L9637D](https://www.st.com/en/automotive-analog-and-power/l9637.html) chip. Pages: RPM + gear (amber above 10,000, red "shift" above 12,500) and Coolant / Intake / AFR / Volts.

The Subaru code is **written but untested**: we'll try it the first time the dongle is in the car. Knock values (FBKC/FLKC/IAM) also need your ECU's **ROM ID**, which the gauge reads and writes to its log; I then look up the memory addresses. The Mini source is still a placeholder showing `--`.

## 7. Using it

- **Tap** to switch pages. Only pages for the current car are shown.
- **Long-press** to reset the peak-boost number (on the DEBUG page it adds a MARK instead).
- Colours: white means fine, amber means watch it, and red means problem.
- The blue word at the bottom shows the mode: **SIM**, **SUBARU** or **MINI**.

## 8. When it doesn't work: debugging

The gauge keeps a **diary** (a log) all the time, so there's nothing to switch on. It's saved in the board's flash memory, so it survives unplugging, like a [black box](https://en.wikipedia.org/wiki/Flight_recorder) in a plane.

1. **Tap to the last page, DEBUG.** It shows the newest 14 diary lines: Bluetooth scan results, connection steps, the dongle's answers, and a summary every 10 s.
2. **Take a photo** of it and send it to me. That's often enough.
3. **Long-press on DEBUG** when something weird happens (e.g. boost stuck). It writes `===== MARK =====` into the diary so we can find that moment later.
4. **For the full story**, bring the gauge to the PC, plug it in by USB and tell me. I type `log` on its [serial port](https://en.wikipedia.org/wiki/Serial_port) to download the whole diary (and `clear` to empty it).

Each power-up starts with `=== boot N ===`, and every line starts with seconds since power-up. The diary holds about 1 MB; old entries roll off.
## 9. Mini / R1: shopping and setup

The 2009 R1 ECU talks on one wire called the [K-line](https://en.wikipedia.org/wiki/On-board_diagnostics#OBD-II_signal_protocols), but Yamaha's "language" on it isn't public. So we plan for two ways in: **ask the ECU** (best) or **read the sensors directly** (backup that always works).

The gauge has an 8-pin header (3 spare pins plus a serial pair) that takes plug-in [jumper wires](https://en.wikipedia.org/wiki/Jump_wire). **No soldering on the gauge.**

### Three words you'll need

- **K-line:** a single wire the ECU uses to chat with a diagnostic tool. It works like a walkie-talkie: one side talks at a time, and the wire flips between 12 V ("1") and 0 V ("0") to send bits. Standards: [ISO 9141 / KWP2000](https://en.wikipedia.org/wiki/Keyword_Protocol_2000).
- **Transceiver** (transmitter + receiver): a small translator chip. The gauge speaks 3.3 V on two separate wires (send and receive); the K-line is 12 V on one shared wire. The [L9637D](https://www.st.com/resource/en/datasheet/l9637.pdf) converts in both directions so neither side gets hurt.
- **Pigtail:** a short cable with the right plug on one end and loose wires on the other. It plugs into the bike's socket, so we never cut the original wiring.

### The engine on its own: what we can read

The engine is out of the bike and not in the Mini yet. A bare engine can't report anything: the numbers come from the **ECU** (the engine's computer), and the ECU talks through the bike's **wiring loom**. So the question is what came with the engine:

- **Engine + ECU + loom:** we can talk to it on the bench. Power the ECU from a 12 V battery and connect to the diagnostic plug on the loom (a small capped 3–4 wire plug that connects to nothing), or tap the K-line wire at the ECU's connector using the [wiring diagram](https://www.manualslib.com/manual/1080239/Yamaha-2009-Yzf-R1-Y.html). With the engine not running we'd see things like temperature, throttle position and battery voltage; RPM needs it running.
- **Engine only (no ECU):** there's nothing to talk to yet. Whoever installs it in the Mini will pick a computer: the R1's stock ECU (then use the plug above) or an aftermarket ECU (e.g. ECUMaster, Emerald, MBE, Omex), which usually sends data over CAN or serial, which is easier for us.

**What to check now:** see whether the ECU and loom are with the engine. A stock 2009 R1 ECU is a flat black box about the size of a paperback, made by **Denso**, with a blue-and-white sticker reading **14B-8591A-xx** and two black plugs (one large, one small) on one edge ([photos, pages 1–2](https://ecutools.vn/wp-content/uploads/2024/10/ECUTools-Vietnam-Pinout-Dimsport-Bench-Mode-Denso-14B-8591A-XX-MICRO-2-Yamaha.pdf)). If you have it, photograph the sticker, both plugs, and any loose capped plug in the loom.
**How to check (about 10 minutes):**

1. **Look at the top of the engine.** If plugs are still clipped onto the ignition coils and fuel injectors, follow those wires. If they lead into one thick, taped bundle, that's the loom.
2. **Follow the bundle to its end.** If the stock ECU is still attached, it ends at the flat black Denso box.
3. **If the engine is bare,** with no wires on the coils or injectors, the loom and ECU were removed. Check the boxes and bags of parts that came with it.
4. **Ask whoever gave you the engine:** "Did the ECU, the main wiring harness, and the key and immobilizer unit come with it?" Many R1s have an immobilizer (a ring around the ignition switch). Without the matching key and immobilizer, a stock ECU may not start the engine.
5. **Photograph what you find,** even if you're not sure what it is.
### Bench test: talking to the engine on a stand

This assumes the ECU and loom are still attached. We only power up the **ECU**; we never crank or start the engine.

**Extra things to buy:**
- A 12 V battery (any motorcycle or car battery) or a 12 V, 5 A bench power supply.
- A **multimeter** (about $20), to find the right wires and check voltages.
- An inline fuse holder with a **10 A** fuse, for the battery's + lead.
- The L9637D module, pigtail and jumper wires from the list below.

**Steps:**
1. **Find the loom's battery leads:** a thick red (+) and a black (−) wire with ring terminals, near the starter relay and fuse box. Check the fuses are in. Connect black to battery −, then red through the 10 A fuse to battery +.
2. **Turn the "key" on.** If the ignition switch is still on the loom, turn it on. If it was cut off, join its two power wires using the [wiring diagram](https://www.manualslib.com/manual/1080239/Yamaha-2009-Yzf-R1-Y.html) (on Yamahas usually red to brown). Check with the multimeter that the ECU's plug now gets about 12 V.
3. **Don't press the starter.** The engine has no oil, coolant, fuel or exhaust connected. A relay click when the key turns on is normal.
4. **Hook up the gauge** (power it from the laptop's USB). The gauge has an 8-pin header; jumper wires plug straight on:

   | Gauge header pin | Goes to |
   |---|---|
   | 1 (5 V) | L9637D **VCC** |
   | 2 (GND) | L9637D **GND**, battery −, voltage sensor − |
   | 6 (GPIO17) | L9637D **TX** |
   | 7 (GPIO18) | L9637D **RX**, through the divider (10 kΩ from RX to pin 7, 20 kΩ from pin 7 to GND) |
   | 8 (GPIO16) | Voltage sensor **S** (its + to switched 12 V) |

   Also: L9637D **K** to the diagnostic plug's K-line wire, L9637D **VBAT** to switched 12 V.

   The same wiring as a list:
   - Pin 1 (5 V) → L9637D VCC.
   - Pin 2 (GND) → L9637D GND, battery −, voltage sensor −.
   - Pin 6 → L9637D TX.
   - Pin 7 → L9637D RX through the 10 kΩ / 20 kΩ divider (the module puts out 5 V; the gauge only takes 3.3 V).
   - Pin 8 → voltage sensor S; sensor + → switched 12 V.
   - L9637D K → K-line wire; L9637D VBAT → switched 12 V.
5. **Test:** when the voltage sensor sees more than 9 V the gauge switches to **MINI** by itself (or type `mini` over USB serial to force it). It then tries two "languages" in turn and writes every reply to its log as hex bytes:
   - Yamaha's dashboard protocol (16064 baud): lines like `dash 01 -> ...`.
   - KWP2000, the standard diagnostic protocol (10400 baud): lines like `kwp 12 start -> ...` and `kwp 21 05 -> ...`.
   - If neither answers you'll see `no reply` every few seconds: check the K-line wire, the 12 V and the shared ground.

   Type `log` and send me the output. Yamaha doesn't publish which bytes mean RPM or temperature, so I'll decode them from your log and update the code.

The immobilizer only stops the engine from running; the ECU should still answer diagnostic questions with the key on. With the engine off we can read temperature, throttle position and battery voltage; RPM needs it running.
### Shopping list

| Item | Why | Approx. |
|---|---|---|
| L9637D K-line module, **pre-soldered pins** | Translates the ECU's 12 V wire to the gauge | $5–10 |
| Pigtail for the R1 diagnostic plug (or the Yamaha 3+3+4-pin adapter) | Plug in without cutting wires | $5–15 |
| "0–25 V voltage sensor" modules | Battery volts, safely scaled down | $5 / 5 pcs |
| Mini breadboard + 10 kΩ / 20 kΩ resistors + jumper-wire kit | Scale 5 V signals down to 3.3 V | $10 |
| 12 V → USB-C hardwire kit with inline fuse (2–3 A) | Powers the gauge with the ignition | $10–15 |
| Wire (20 AWG), Wago 221 lever connectors, heat shrink | Solderless car wiring | $15 |
| Optional: wideband O2 kit with 0–5 V output ([14Point7 Spartan 3](https://www.14point7.com/products/spartan-3-lite), [AEM 30-0300](https://www.aemelectronics.com/products/wideband-controllers-and-gauges/wideband-uego-air-fuel-ratio-sensor-controller-gauges/x-series-uego-afr-gauge)) | Real AFR | $170–230 |
| If it's an **aftermarket ECU with CAN**: SN65HVD230 CAN module | Replaces the K-line module; much easier | $5 |

The same items as a list:
- L9637D K-line module (pre-soldered).
- Pigtail for the R1 diagnostic plug (or the Yamaha 3+3+4-pin adapter).
- 0–25 V voltage sensor modules.
- Mini breadboard, 10 kΩ and 20 kΩ resistors, jumper wires.
- 12 V → USB-C hardwire kit with inline fuse.
- 20 AWG wire, Wago 221 connectors, heat shrink.
- Optional wideband O2 kit with 0–5 V output.
- Aftermarket ECU only: SN65HVD230 CAN module instead of the L9637D.

### Do I need to solder?

- **Gauge:** no. Jumper wires plug onto its header.
- **Modules:** no, if you buy versions with pins already soldered. Otherwise it's 4–6 easy joints.
- **Car wiring:** no. Use Wago lever connectors or crimp terminals.
- **Wideband:** its sensor needs a threaded bung **welded** into the exhaust. Any exhaust shop does this in minutes.

### Setup steps

1. **Photos first:** the ECU label (part number), the diagnostic connector, and whether the ECU is stock R1 or aftermarket.
2. **Bench test:** follow the bench-test steps above with the engine on its stand. The R1 code is ready and logs what the ECU says.
3. **In the car:** plug into the diagnostic connector, ignition on, check the DEBUG page (section 8).
4. **Power:** fuse-tap an ignition-switched 12 V wire to the USB-C kit.
5. **Backup if the ECU won't talk:** read the tach wire (RPM), battery volts and wideband AFR directly.
6. **Later:** wideband sensor in the exhaust, connected to a spare pin.
## 10. Progress

1. ✅ Got the PC to see the board. The first USB cable was charge-only, with no data wires inside.
2. ✅ Picked and ordered the OBDLink CX dongle.
3. ✅ Gauge screens running on simulated data.
4. ✅ Auto-detect modes (SIM → SUBARU when the OBDLink is seen) and Mini pages.
5. ✅ Subaru code written (Bluetooth, OBD-II, SSM) and an always-on debug diary.
6. ⏳ When the dongle arrives: first test in the car, then fill in knock addresses from the ROM ID.
7. ✅ Mini code: K-line probe (Yamaha dash protocol, then KWP2000), battery volts, `mini` command.
8. ⏳ Mini bench test: send me the log so I can decode RPM and temperature; optional wideband AFR sensor.
9. ⏳ In the car: power it from a USB car charger and mount it where you can see it.

## 11. Safety notes

- We only **read** data and never write to the ECU, so this can't change how the car runs.
- Glance, don't stare. Mount it near your line of sight and don't fiddle with it while driving.
- Unplug the dongle if the car will sit for weeks, because it slowly draws power from the battery.
