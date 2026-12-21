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
- `src/main.cpp` sets up the screen and touch, draws the pages and refreshes them about 20 times a second.

## 6. Modes: SIM, SUBARU and MINI

There's no button. The gauge **figures out which car it's in by itself**, like a phone that switches to car mode when it hears the car's Bluetooth.

1. It starts in **SIM** (fake numbers) and shows every page.
2. Every 15 s it scans Bluetooth for 5 s. If it sees a device named **OBDLink**, it switches to **SUBARU**: Boost, Knock and Overview pages.
3. **MINI** will switch on when the gauge hears the R1 ECU on its [K-line](https://en.wikipedia.org/wiki/On-board_diagnostics#OBD-II_signal_protocols) wire (needs a small [L9637D](https://www.st.com/en/automotive-analog-and-power/l9637.html) chip). Pages: RPM + gear (amber above 10,000, red "shift" above 12,500) and Coolant / Intake / AFR / Volts.

Right now the Subaru and Mini sources are placeholders that show `--` until the real code is written.

## 7. Using it

- **Tap** to switch pages. Only pages for the current car are shown.
- **Long-press** to reset the peak-boost number.
- Colours: white means fine, amber means watch it, and red means problem.
- The blue word at the bottom shows the mode: **SIM**, **SUBARU** or **MINI**.

## 7. Progress

1. ✅ Got the PC to see the board. The first USB cable was charge-only, with no data wires inside.
2. ✅ Picked and ordered the OBDLink CX dongle.
3. ✅ Gauge screens running on simulated data.
4. ✅ Auto-detect modes (SIM → SUBARU when the OBDLink is seen) and Mini pages.
5. ⏳ When the dongle arrives: Bluetooth connection, real OBD-II values, then Subaru's knock values over SSM.
6. ⏳ Mini: K-line chip + R1 protocol, optional wideband AFR sensor.
7. ⏳ In the car: power it from a USB car charger and mount it where you can see it.

## 9. Safety notes

- We only **read** data and never write to the ECU, so this can't change how the car runs.
- Glance, don't stare. Mount it near your line of sight and don't fiddle with it while driving.
- Unplug the dongle if the car will sit for weeks, because it slowly draws power from the battery.
