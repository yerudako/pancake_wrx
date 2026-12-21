# pancake_wrx

**Pancake**: a custom round gauge for a 2008–2014 Subaru WRX and an R1-engined Mini on a [Waveshare ESP32-S3-Touch-AMOLED-1.75](https://www.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.75). It shows boost, AFR, coolant, volts, and wastegate/injector duty, read from an [OBDLink CX](https://www.obdlink.com/products/obdlink-cx/) over Bluetooth LE, plus a G-force meter from the board's motion sensor.

- **How it works (plain English):** [GUIDE.md](GUIDE.md)
- **Change the software on your own computer:** [CONTRIBUTING.md](CONTRIBUTING.md)
- **Build and flash:** `pio run -t upload` (the port is found automatically); full setup in [CONTRIBUTING.md](CONTRIBUTING.md). On Windows, set `PYTHONIOENCODING=utf-8` first or the upload hangs on the progress bar.
- **Status:** UI runs on simulated data; auto-detects SIM/SUBARU/MINI, or pick the car on the on-screen MODE page (saved across reboots). Subaru BLE + OBD-II + SSM source written, untested until the dongle arrives. Always-on debug log: DEBUG page on-device, `log`/`clear` over USB serial. Mini source probes the R1 ECU over K-line (Yamaha dash protocol, then KWP2000) and logs raw replies; `mini` forces Mini mode; `beep` plays a test beep. Drive recorder: real-car data at 5 Hz to LittleFS (`/drive/*.csv`, ~2 MB ring, oldest dropped); `drive` dumps CSV, `driveclear` empties it. G-FORCE long-press saves a calibration to NVS.
