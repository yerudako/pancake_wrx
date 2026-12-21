# 🥞 Pancake: how it works

*A tiny round screen that shows hidden engine numbers. It works in two cars: a **2011 Subaru WRX** and a **classic Mini** with a 2009 Yamaha R1 engine. Explained like you're 13.*

## 1. The big idea

Every modern engine has a computer called the **ECU** (Engine Control Unit). It measures everything: turbo boost, temperatures, engine speed, fuel. The dashboard only shows a few of those numbers. Pancake **asks the ECU for the rest** and shows them on its round screen, about 10–20 times a second.

```mermaid
flowchart LR
  subgraph Subaru
    E1["🧠 WRX ECU"] -- "CAN wires" --> D["🔌 OBDLink CX"]
  end
  subgraph Mini
    E2["🧠 R1 ECU"] -- "K-line wire" --> K["🟩 ISO 9141 Click"]
  end
  D -- "Bluetooth" --> P["🥞 Pancake"]
  K -- "3 jumper wires" --> P
```

- **Subaru:** a dongle in the car's diagnostic port passes questions and answers over Bluetooth. No wires to Pancake.
- **Mini:** the R1 ECU talks on one 12 V wire. A small translator board turns that into 3.3 V signals that Pancake understands.

## 2. The parts

- **🥞 Pancake: [Waveshare ESP32-S3-Touch-AMOLED-1.75](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75).** A tiny computer (ESP32-S3 chip) with a 466×466 round touch screen and Bluetooth. It runs *our* program, called **firmware**.
- **🔌 [OBDLink CX](https://www.obdlink.com/products/obdlink-cx/)** (Subaru). Plugs into the car's **OBD-II port** and speaks Bluetooth.
- **🟩 [MikroE ISO 9141 Click](https://www.digikey.ca/en/products/detail/mikroelektronika/MIKROE-4331/13404499)** (Mini). A thumb-sized board with an [L9637](https://www.st.com/resource/en/datasheet/l9637.pdf) chip that translates between the ECU's 12 V **K-line** and Pancake's 3.3 V pins.
- **🧵 [Female-to-female jumper wires](https://www.digikey.ca/en/products/detail/adafruit-industries-llc/3141/7244962)** (Mini). They slide onto pins, so no soldering.

Everything above is ordered. The 10 kΩ and 20 kΩ resistors in the order aren't normally needed (see section 7); they're only for [the 5V case](#my-click-is-set-to-5v).

## 3. What Pancake shows

**Subaru pages:**

- **Boost (psi):** how hard the turbo pushes air in. Below 0 is vacuum (cruising); above 0 means the turbo is working. Yellow above 0, red above 20.
- **Duty:**
  - **Wastegate %:** how hard the ECU holds the turbo's wastegate shut to make boost. Yellow above 90% means it's running out of room.
  - **Injector %:** how much of the time the fuel injectors are open. Yellow above 85%, red above 95% means they're maxed out.

**Mini pages:**

- **RPM + gear:** amber above 10,000, red "shift" above 12,500. The R1 revs to about 13,750.

**Both cars:**

- **Overview:** coolant °C, intake air °C, AFR (air/fuel ratio: about 14.7 cruising, about 11 under boost) and volts (about 14 V with the engine running).

**Every mode:**

- **G-FORCE:** a dot shows how hard the car pushes you. Braking moves it up, speeding up moves it down, and corners move it sideways. The inner ring is 0.5 g and the outer ring 1 g. Yellow above 0.4 g, red above 0.8 g; **pk** is the biggest so far. It uses a motion sensor built into the board, so it works in any car, even in demo mode.
- **DEBUG:** the newest diary lines (section 9).
- **MODE:** choose AUTO, SUBARU or MINI (section 5).

Colours: **white** is fine, **yellow** means watch it, **red** means problem.

On the overview page:
- **Coolant:** yellow when cold (Subaru under 70 °C, Mini under 60 °C, so take it easy) or above 100 °C; red above 108 °C.
- **AFR on boost (Subaru):** yellow above 11.8, red above 12.5 (too lean).
- **AFR (Mini):** yellow above 15.5, red above 16.5.
- **Intake air:** yellow above 50 °C, red above 65 °C.
- **Volts:** yellow under 13.0 or over 14.8; red under 12.0.

In demo mode every third boost pull goes red on purpose so you can see it.

## 4. Using it

- **Tap** anywhere to go to the next page. Only pages for the current car appear.
- **Long-press** resets the peak-boost number. On G-FORCE it **calibrates**: mount Pancake at its final angle, park on flat ground, sit still and hold until it beeps. Pancake remembers this, even after a restart. Until you calibrate, it guesses "level" by itself over about 20 s. On DEBUG it writes a MARK into the diary instead.
- Pancake also beeps once when it starts, if a small speaker is plugged into its 2-pin speaker socket (the board comes without one).
- The **blue word** at the bottom shows the current mode: **SIM** (fake numbers), **SUBARU** or **MINI**.

## 4b. Drive recorder

- Whenever Pancake reads a real car (not demo mode), it saves every number 5 times a second into its own memory.
- It keeps about the last **1½ hours**. When it fills up, the oldest part is deleted.
- Each start makes a new file, so you can tell drives apart.
- **To get it:** plug Pancake into the PC and tell me. I type `drive` to download it as a spreadsheet file (`driveclear` empties it).

## 5. Choosing the car (MODE page)

Tap through to the **MODE** page. It has three big buttons; the blue one is active.

1. **AUTO** (default): Pancake works it out by itself.
   - It starts in **SIM** and scans Bluetooth every 15 s. When it sees the **OBDLink**, it switches to **SUBARU**.
   - If the optional voltage sensor on header pin **IO16** sees 12 V, it switches to **MINI**.
2. **SUBARU:** only looks for the OBDLink and never switches to MINI.
3. **MINI:** goes straight to MINI and starts talking to the R1 ECU. Use this for the bench test.

Tapping a button saves your choice and **restarts Pancake** (about 2 seconds). The choice stays after you unplug it, so set it once per car.

## 6. Subaru setup

![Subaru setup: OBDLink CX in the OBD-II port, Pancake powered by a USB car charger](docs/subaru-setup.svg)

1. **Plug the OBDLink CX** into the OBD-II port under the dash, by your left knee. Its light comes on.
2. **Power Pancake** with a USB-C cable from a USB car charger in the 12 V socket.
3. **Turn the key on** (engine on or off). There's no pairing. Within about 15 s the blue word changes from **SIM** to **SUBARU**.
   - If it doesn't, open MODE and pick **AUTO** or **SUBARU**.
4. **Check the DEBUG page** and send me a photo. It shows what the car answered, including the ECU's **ROM ID**.
5. **Mount Pancake** where you can glance at it without looking away from the road.

Unplug the OBDLink if the car will sit for weeks, because it slowly drains the battery.

## 7. Mini bench setup (R1 engine on its stand)

This assumes the engine still has its **ECU** (a flat black Denso box, sticker **14B-8591A-xx**) and **wiring loom**. The battery only powers the ECU; **we never start the engine** (no oil, coolant, fuel or exhaust).

![Mini bench wiring: Pancake header to ISO 9141 Click, Click to the R1 diagnostic plug and battery](docs/mini-bench.svg)

**Wire colours in the picture:** red = 3.3 V, black = ground, blue/amber = data, orange = 12 V, purple = K-line.

1. **Check the Click is on 3.3 V.** Find the tiny part labelled **VCC SEL** (JP1) on the Click. It should sit on the **3V3** side, which is how it ships. Then its signals are safe for Pancake, so **no resistors are needed**. If it's on **5V**, see [the FAQ at the end](#my-click-is-set-to-5v).
2. **Jumper wires from Pancake's 8-pin header to the Click.** The header is the black strip on the back. Each hole has its name printed next to it:

   ![Back of Pancake: IO18 at the top goes to Click TX, IO17 to Click RX, 3V3 to Click 3V3, GND to Click GND and battery minus](docs/pancake-header.jpg)

   - **3V3** → Click **3V3**
   - **GND** → Click **GND**. Pancake, the Click and the R1 must all share one ground, or the data won't make sense. The Click has **two GND pins** (one on each side) joined inside, so run a second, longer wire from its **other GND** to **battery −** (next to the loom's black wire). No splicing needed.
   - **IO17** → Click **RX**
   - **IO18** → Click **TX**
   - Leave **VBUS**, **TXD**, **RXD** and **IO16** empty.
3. **Click screw terminals to the engine:**
   - **VS** → switched 12 V (the loom's "key on" wire)
   - **K** → the K-line wire in the R1's **diagnostic plug** (a small capped plug in the loom that connects to nothing). The [wiring diagram](https://www.manualslib.com/manual/1080239/Yamaha-2009-Yzf-R1-Y.html) shows which wire.
   - **L** stays empty.
4. **Power the ECU.** Check the main fuse (in the starter relay by the battery leads) is in. Loom black → battery −, loom red → battery +.
5. **Key on.** If the ignition switch was cut off, join its two power wires (usually red to brown on Yamahas). A relay click is normal. **Don't press start.**
6. **Power Pancake** from the laptop's USB (unplug the laptop's charger first, so it runs on its own battery). On the **MODE** page, pick **MINI**.
7. **Watch the DEBUG page.** Pancake tries two "languages" and writes every reply:
   - Yamaha's dash protocol: `dash 01 -> ...`
   - KWP2000: `kwp 12 start -> ...`, `kwp 21 05 -> ...`
   - Only `no reply`? Swap the IO17 and IO18 wires (harmless at 3.3 V), then check K, 12 V and ground.
8. **Send me the log.** Leave it plugged into the laptop and tell me. I'll type `log`, decode which bytes are RPM and temperature, and update the code.

With the engine off we can see temperature, throttle and battery volts; RPM needs it running.

### Later, in the Mini

- Power Pancake with a **12 V → USB-C hardwire kit** with an inline fuse, on an ignition-switched wire.
- Optional: an **air/fuel sensor kit** ([14Point7 Spartan 3](https://www.14point7.com/products/spartan-3-lite)). The R1 can't tell us how rich or lean it's running, so this adds a sensor that sniffs the exhaust. An exhaust shop welds a small threaded nut into the exhaust pipe for it to screw into. See [What do AFR, O2 and the other car words mean?](#what-do-afr-o2-and-the-other-car-words-mean)
- If the Mini gets an **aftermarket ECU with CAN**, a small CAN module replaces the Click.

## 8. The software

- [**PlatformIO**](https://platformio.org/) builds the firmware and copies it onto Pancake over USB. To change the software yourself, see [CONTRIBUTING.md](CONTRIBUTING.md).
- [**Arduino**](https://docs.arduino.cc/): every program has `setup()` (runs once) and `loop()` (runs forever).
- [**LVGL**](https://docs.lvgl.io/8.4/) draws the arcs, numbers and buttons, and handles taps.
- Drivers: [Arduino_GFX](https://github.com/moononournation/Arduino_GFX) for the screen, [SensorLib](https://github.com/lewisxhe/SensorLib) for touch.

**Where things live:**

- `include/board.h`: which chip pin goes where.
- `src/main.cpp`: screen, touch, pages, MODE buttons, and picking the car.
- `src/data_source.h`: the shape every data source shares, plus the **simulator** (a fake drive).
- `src/detect.h`: listens for the OBDLink's Bluetooth "hello".
- `src/subaru.h`: talks to the OBDLink using [ELM327 commands](https://www.elmelectronics.com/wp-content/uploads/2017/01/ELM327DS.pdf), standard [OBD-II PIDs](https://en.wikipedia.org/wiki/OBD-II_PIDs), and Subaru's own **SSM** language for wastegate and injector duty ([RomRaider](https://www.romraider.com/)).
- `src/mini.h`: talks to the R1 ECU on the K-line ([ISO 9141 / KWP2000](https://en.wikipedia.org/wiki/Keyword_Protocol_2000)).
- `src/log.h`: the diary.

## 9. When it doesn't work: debugging

Pancake keeps a **diary** all the time, saved in its memory so it survives unplugging, like a plane's [black box](https://en.wikipedia.org/wiki/Flight_recorder).

1. **Tap to DEBUG.** It shows the newest lines: Bluetooth scans, connection steps, ECU replies and a summary every 10 s.
2. **Take a photo** and send it to me. That's often enough.
3. **Long-press on DEBUG** the moment something weird happens. It writes `===== MARK =====` so we can find it later.
4. **For the full story,** plug Pancake into the PC and tell me. I type `log` to download everything (`clear` empties it).

Each power-up starts with `=== boot N ===`; each line starts with seconds since power-up. Old lines roll off after about 1 MB.

## 10. Progress

1. ✅ Pancake runs: screens, touch, simulator, auto-detect, debug diary.
2. ✅ Subaru code written (Bluetooth, OBD-II, SSM). OBDLink CX ordered.
3. ✅ Mini code written: K-line probe (dash protocol, then KWP2000) and battery volts.
4. ✅ MODE page: pick the car on the screen, no PC needed.
5. ✅ G-FORCE page (with calibration), start-up beep and drive recorder.
6. ✅ Mini parts ordered (ISO 9141 Click, jumper wires).
7. ⏳ **Subaru:** first test in the car, then check the duty numbers look right.
8. ⏳ **Mini:** bench test, send the log, decode RPM and temperature.
9. ⏳ Mount in both cars; optional air/fuel sensor for the Mini.

## 11. Safety

- Pancake only **reads**. It never writes to an ECU, so it can't change how an engine runs.
- Glance, don't stare. Don't fiddle with it while driving.
- On the bench: **never press start**, tape loose wire ends, and connect battery − first.

## Appendix: FAQ

### My Click is set to 5V

Pancake's pins are 3.3 V. More than that can damage them, so pick one of these.

**Option 1 (easiest, no tools): move one wire.** VCC SEL only chooses which Click pin powers the chip. So plug Pancake's **3V3** wire into the Click's **5V** pin instead of its 3V3 pin. The chip still gets 3.3 V, and everything else in the guide stays the same.

**Option 2: move the jumper.** It's a tiny soldered part (or a solder blob). Heat it with a soldering iron and slide or re-blob it onto the **3V3** pads. Then wire it as in the guide.

**Option 3: resistors.** Only if you really want the Click at 5V. Uses the 10 kΩ and 20 kΩ resistors you ordered.
- Pancake **VBUS** (5 V from USB) → Click **5V**. Pancake **GND** → Click **GND**.
- Click **TX** → **10k** → Pancake **IO18**, and a **20k** from **IO18** to **GND**. This turns the Click's 5 V into about 3.3 V.
- Pancake **IO17** → Click **RX** directly. Pancake's 3.3 V is a bit low for a 5V chip, so this side may not work. If you only see `no reply`, use Option 1.

Not sure which it is? Send a photo of the Click before wiring.

### What do AFR, O2 and the other car words mean?

- **AFR (air/fuel ratio):** how much air the engine mixes with each bit of fuel. 14.7 parts air to 1 part fuel is "just right" for cruising. A lower number is **rich** (extra fuel, safe but wasteful). A higher number is **lean** (too little fuel), which makes the engine run hot and can damage it under hard throttle. That's why Pancake turns AFR yellow or red when it gets too lean.
- **O2 sensor (oxygen sensor):** a sensor in the exhaust pipe that measures leftover oxygen. That tells you the AFR.
- **Wideband:** an O2 sensor that reads the exact AFR. Most cars only have a cheaper "narrowband" one that just says "rich" or "lean".
- **0–5 V output:** the sensor kit sends its reading as a voltage between 0 and 5 volts, which Pancake can read on a spare pin.
- **Bung:** a small threaded nut welded onto the exhaust pipe so the sensor can screw in.
- **Boost:** how hard the turbo pushes extra air into the engine (Subaru only).
- **Coolant:** the liquid that carries heat away from the engine. Too cold means not warmed up yet; too hot is bad.
- **ECU:** the engine's computer. **CAN** and **K-line** are two kinds of wire the ECU uses to talk to tools like Pancake.

### What's the difference between K-line and CAN?

Both let an engine's computer (ECU) talk to other devices.

- **K-line** is the old, simple one. It uses 1 wire and is slow (about 10 thousand bits a second). It works like a phone call: a tool asks, the ECU answers, and they take turns. Older cars and many motorbikes use it, including the R1.
- **CAN** is the newer one. It uses 2 twisted wires and is about 50× faster. It works like a group chat: the engine, ABS, dash and airbags all post messages on one network, all the time. US cars have had it since 2008, including the WRX.

### Why can't the Mini use the OBD-II port and the OBDLink?

The problem is the language, not the wire.

- **OBD-II is a law for cars, not bikes.** Every US car since 1996 has the OBD-II plug and answers standard questions like "what's the RPM?". The 2009 R1 is a motorbike engine, so it doesn't have to.
- **The R1 speaks Yamaha's own language.** Its ECU has a small Yamaha diagnostic plug with a K-line wire, but no OBD-II plug. It doesn't understand the standard questions, so the OBDLink would get no useful answers.
- **So Pancake talks to it directly** through the ISO 9141 Click. It tries the Yamaha dash language and then KWP2000, and the bench-test log will show which one the ECU answers.

### What is the ISO 9141 Click and what is it for?

A stamp-sized adapter that **translates between Pancake and the engine's K-line wire** (Mini only).

- **Why it's needed:** Pancake's pins use 3.3 V; the K-line uses 12 V (battery voltage). Wiring them together directly would damage Pancake.
- **What's on it:** one main chip (the **L9637D**, a K-line transmitter + receiver), screw terminals for the engine side (**K-line, 12 V, ground**), pins for Pancake's side (**TX** send, **RX** receive, power, ground), and the **VCC SEL** jumper that picks 3.3 V or 5 V for Pancake's side.
- **How it works:** Pancake sends 3.3 V pulses on TX and the chip copies them onto the 12 V K-line. When the ECU answers, the chip turns its 12 V pulses back into 3.3 V on RX. Send and receive share one wire, so Pancake hears its own message echoed back; the code expects that.
- **The name:** **MikroE** is the company and "Click" is their range of add-on boards. **ISO 9141** is the official name of the K-line standard.
- The Subaru doesn't need it: the OBDLink does that job there.

### Isn't the Click just dropping the voltage?

Mostly, but it works **both ways** and does more than two resistors could:

1. **Sending:** Pancake can only make a weak 3.3 V signal. The chip has a strong switch that pulls the 12 V K-line down to 0 V whenever Pancake sends a "0".
2. **Receiving:** it turns the ECU's 12 V pulses into safe 3.3 V for Pancake.
3. **One wire:** Pancake has separate send and receive pins; the K-line is a single wire. The chip joins them.
4. **Clean reading:** it judges "high" and "low" against the real battery voltage, so 11 V or 14 V both work and small electrical noise is ignored.
5. **Protection:** it survives the voltage spikes, shorts and heat that cars produce, so Pancake doesn't get hit.

A simple voltage divider (two resistors) could only do number 2.

### What's Denso?

**Denso** is a big Japanese car-parts company (a sister of Toyota). It built the R1's **ECU** (engine computer); Yamaha put its own software on it. On the R1 it's a flat black metal box under the seat or tail with a **DENSO** sticker and a part number starting **14B-8591A** ("14B" = 2009-2014 R1). That's the box the K-line wire comes from.

### What is "Yamaha's own language"?

The R1 ECU may speak two languages, and Pancake tries both:

1. **Yamaha dash language:** Yamaha's private, unpublished protocol between the ECU and the dashboard (hobbyists figured it out by listening). It runs at about 16,064 bits/s; Pancake sends one byte (`01`) and gets a short ~5-byte answer.
2. **KWP2000 (Keyword Protocol 2000):** a public standard used by dealer tools. It runs at 10,400 bits/s, starts with a "wake-up" pulse and a "start talking" message, then asks for numbered data.

Even when the wire and message format are standard, **what the numbers mean is Yamaha's secret**. With OBD-II, "RPM" is a fixed public code every scanner knows; on the R1 we have to work out which byte is RPM or temperature from the bench-test log.


## Phone diagnostics (BLE)

On the DEBUG page, long-press to mark the log and enable Pancake BLE diagnostics for 30 minutes. In nRF Connect for Mobile on iOS, scan for Pancake, connect, and subscribe to notifications on Nordic UART TX (6e400003-b5a3-f393-e0a9-e50e24dcca9e). Write one UTF-8 command per write to RX (6e400002-b5a3-f393-e0a9-e50e24dcca9e). No newline is required.

- `tail`: last 14 debug lines.
- `live`: new debug lines, with a gap marker if the ring overruns.
- `stop`: cancel live or historical export.
- `log`: historical debug text.
- `drive`: historical CSV.
- `status`: source, uptime and free heap.

USB commands remain unchanged. BLE is read-only; no ECU commands or log deletion. The physical activation window limits exposure but is not authentication or encryption: nearby phones can connect during that window. Use in a private location. Exports are best effort, not a reliable file transfer protocol: notification loss, rotation or deletion during export can cause missing data. A missing END marker means the transfer did not finish. Default 20-byte packets are deliberately conservative; large exports can take many minutes. Keep the phone connected and app foregrounded. Reconnect and retry after interruption.

Hardware validation required: build with PlatformIO, test SIM and MINI, then verify Subaru OBD polling while connected and exporting; test timeout, reconnect, and compare exported data against USB. Do not rely on BLE diagnostics while driving until bench testing passes.
