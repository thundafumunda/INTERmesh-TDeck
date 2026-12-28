# INTERmesh (RatDeck-TCP) for LilyGO T-Deck Plus & bmorcelli/Launcher

A beginner-friendly, WadaMesh-inspired **LVGL touch / trackball / QWERTY keyboard** firmware for the **LilyGO T-Deck Plus**, built for **Reticulum over TCP (Wi-Fi Client + Local TCP Server)** and **Ratspeak 1.1+ Bluetooth Peer GATT** — with **LoRa completely disabled**, custom **INTERmesh boot logo & MP3 startup sound**, and full **`bmorcelli/Launcher`** compatibility.

---

## Key Features
- **bmorcelli/Launcher Native Compatibility:**
  - Exports an app-only `.bin` (`dist/INTERmesh-TDeckPlus-Launcher.bin`) that flashes cleanly via **Launcher's WebUI (IP login)** or **SD Card Installer** without overwriting Launcher.
  - Built-in **"Reboot to bmorcelli/Launcher"** button in the **Setup** tab.
  - Safe multi-tier filesystem: uses **FAT32 microSD (`/INTERmesh/`)** first, safely probes **LittleFS (`littlefs` / `spiffs`)** second without crashing on custom Launcher partition layouts, and mirrors settings to **NVS**.
- **Custom INTERmesh Boot Logo & Startup Sound:**
  - Displays the full **INTERmesh** logo on a matching `#1A162C` dark indigo splash screen and plays your attached MP3 startup sound over the T-Deck Plus I2S speaker.
  - Automatically exports `/INTERmesh/startup.mp3` and `/INTERmesh/config.json` to your microSD card on first boot so you can edit Wi-Fi/TCP settings or swap the startup MP3 right from **Launcher's WebUI File Manager**!
- **All T-Deck Plus Hardware Supported (Except LoRa, Intentionally Disabled):**
  - 2.8" ST7789 TFT + GT911 Capacitive Touch + Trackball (scroll + click) + I2C QWERTY Keyboard
  - Wi-Fi STA & Easy Setup AP (`INTERmesh-Setup` at `192.168.4.1`) + Bluetooth 5.0 LE (Ratspeak 1.1+ Peer UUID `13370001-c7cb-4de2-98de-5d87fa06443d`)
  - Onboard GPS (`RX=44, TX=43`), MAX98357A I2S speaker, Battery ADC, microSD
  - SX1262 LoRa held deselected & reset LOW (**zero LoRa RF activity**).

---

## Step 1: Build the `.bin` File (Two Beginner Options)

### Option A — Build in VS Code + PlatformIO (2 minutes)
1. Install **Visual Studio Code** and the **PlatformIO IDE** extension.
2. Unzip `INTERmesh-TDeckPlus-Launcher-v2.zip` and open the folder in VS Code.
3. Click the **Build (✓)** checkmark in the bottom blue PlatformIO bar.
4. Your Launcher-ready `.bin` is automatically exported to:
   ```
   dist/INTERmesh-TDeckPlus-Launcher.bin
   ```

### Option B — Build in the Cloud (Zero Software Install via GitHub Actions)
1. Upload this folder to a new GitHub repository.
2. Open the **Actions** tab → click **Build INTERmesh Launcher .bin (T-Deck Plus)** → click **Run workflow**.
3. Download `INTERmesh-TDeckPlus-Launcher.bin` from the completed build's **Artifacts** section.

---

## Step 2: Flash via bmorcelli/Launcher WebUI (IP Login)

1. Power on your T-Deck Plus and press **Enter / Click** on the **bmorcelli/Launcher** boot splash to open Launcher.
2. Open **WUI (Web User Interface)** in Launcher and connect to Wi-Fi (or Launcher's AP).
3. On your phone or PC browser, open the **IP address** shown on the T-Deck screen and **log in** with your Launcher WebUI credentials.
4. Go to **OTA Update / File Upload**, select `INTERmesh-TDeckPlus-Launcher.bin`, and click **Install / Start Update**.
   - *(Alternatively, copy `INTERmesh-TDeckPlus-Launcher.bin` to your FAT32 microSD card, open **SD** in Launcher, select the `.bin`, and tap **Install**.)*
5. When flashing finishes, the T-Deck Plus reboots directly into the **INTERmesh** splash screen and plays your startup sound!

---

## Step 3: Using the File System with Launcher's WebUI

On first boot, INTERmesh creates `/INTERmesh/` on your microSD card containing:
- `/INTERmesh/config.json` — Edit your Wi-Fi SSID, password, Display Name, and Reticulum TCP server (`rns.ratspeak.org:4242` or your own Ratspeak Core IP) right inside **Launcher's WUI File Editor**, or via the **Setup** tab on the T-Deck!
- `/INTERmesh/startup.mp3` — Replace this MP3 anytime via Launcher's WUI to change your startup sound (falls back to the embedded startup sound if removed).
- `/INTERmesh/chatlog.txt` — Automatic persistent chat history log.

---

## Optional: Full End-to-End Encrypted LXMF with Ratspeak Core & Messenger
To enable full Ed25519/X25519 encrypted LXMF delivery wire-compatible with **Ratspeak Core** and **Ratspeak Messenger**:
1. Copy the precompiled ESP32-S3 archives (`librs_reticulum_lite.a` and `librs_lxmf_lite.a`) from `ratspeak/ratspeak-handheld` into `lib/ratspeak_lite/`.
2. Uncomment `-DUSE_RATSPEAK_LITE_FFI=1` in `platformio.ini` and rebuild `dist/INTERmesh-TDeckPlus-Launcher.bin`.
