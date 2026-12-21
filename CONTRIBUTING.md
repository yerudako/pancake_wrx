# Changing Pancake's software

Everything you need to edit the firmware and put it on the board, on Windows or Mac. Takes about 20 minutes the first time.

## 1. Install (once)

1. **[Git](https://git-scm.com/downloads)**: downloads the code.
   - Windows: run the installer, keep all defaults.
   - Mac: open **Terminal** and type `git --version`. If it asks to install the developer tools, click **Install**.
2. **[Visual Studio Code](https://code.visualstudio.com/)** (VS Code): the editor.
3. **PlatformIO** extension, inside VS Code: click the **Extensions** icon (four squares) on the left, search **PlatformIO IDE**, click **Install**, then restart VS Code. It downloads the ESP32 compiler and all libraries by itself the first time you build (a few minutes).
4. **A USB-C data cable.** Some cables only charge; if the board never shows up, try another cable.

No USB driver is needed: the board uses the chip's built-in USB on Windows 10/11 and macOS.

## 2. Get the code (once)

The repo is read-only for others, so make your own copy first:

1. Sign in to GitHub and click **Fork** on [yerudako/pancake_wrx](https://github.com/yerudako/pancake_wrx).
2. In VS Code: **View → Command Palette** → `Git: Clone` → paste `https://github.com/<your-username>/pancake_wrx.git` → pick a folder → **Open**.

## 3. Build and flash

1. Plug the board into the computer.
2. Click the **→ (Upload)** arrow in the blue bar at the bottom of VS Code. The first build takes several minutes; later ones about a minute.
3. It finds the board's port by itself. Pancake restarts with the new software when it says **SUCCESS**.

To see the board's log, click the **🔌 (Serial Monitor)** icon in the same bar. Type `log` and press Enter to print the debug log, or `clear` to empty it.

**If the upload fails:**
- **"No serial port" / can't connect:** hold the board's **BOOT** button, tap **RESET**, let go of BOOT, then upload again.
- **Windows, hangs at the progress bar:** open a terminal in VS Code (**Terminal → New Terminal**) and run:

  ```
  $env:PYTHONIOENCODING='utf-8'; pio run -t upload
  ```
- **Wrong board picked** (two USB devices plugged in): add `upload_port = COM5` (Windows) or `upload_port = /dev/cu.usbmodem1101` (Mac) under `[env:wrx-gauge]` in [platformio.ini](platformio.ini), using the port shown in PlatformIO's **Devices** list.

## 4. Where things are

- [src/main.cpp](src/main.cpp): the screens, pages, colours and touch.
- [src/data_source.h](src/data_source.h): the list of values, plus the simulator (SIM mode) that fakes them when no car is connected.
- [src/subaru.h](src/subaru.h): Subaru, over Bluetooth to the OBDLink CX.
- [src/mini.h](src/mini.h): Mini / R1, over K-line.
- [src/detect.h](src/detect.h): picks SIM, SUBARU or MINI.
- [platformio.ini](platformio.ini): board settings and library versions.

The easiest way to try a change is SIM mode: no car needed, the simulator drives every page.

## 5. Send your change back

1. In VS Code's **Source Control** panel (branch icon), type a short message and click **Commit**, then **Sync Changes**.
2. On your fork's GitHub page, click **Contribute → Open pull request**. The repo owner reviews it and merges it.
