#include <Arduino.h>
#include "tdeck_pins.h"
#include "app_config.h"
#include "fs_storage.h"
#include "tdeck_hw.h"
#include "reticulum_transport.h"
#include "ui_wadastyle.h"

static AppConfig appCfg;
static GpsStatus gpsStatus;
static float     batVolts  = 4.0f;
static int       batPct    = 100;
static uint32_t  lastBatMs = 0;

void setup() {
    Serial.begin(115200);

    // 1. Power up peripheral rail & isolate shared SPI bus (SX1262 LoRa kept disabled)
    hwInitEarlyPowerAndSPI();

    // 2. Initialize Display, Touch, QWERTY Keyboard, Trackball & show INTERmesh boot logo
    hwInitDisplayAndInputs(appCfg.brightness);
    hwShowBootSplash("Mounting File System...", 20);

    // 3. Mount SD Card (/INTERmesh) & LittleFS safely under bmorcelli/Launcher
    bool sdOk = hwInitSDCard();
    fsInit(sdOk);

    // 4. Load settings from /INTERmesh/config.json (or LittleFS / NVS) and apply brightness
    configLoad(appCfg);
    hwSetBrightness(appCfg.brightness);
    fsEnsureDefaultAssets(appCfg);

    // 5. Play attached INTERmesh startup sound MP3 (from SD/LittleFS override or embedded)
    hwShowBootSplash("Playing Startup Audio...", 50);
    hwPlayStartupSound(appCfg.audioMuted);

    // 6. Initialize GPS & lightweight notification chime audio driver
    hwShowBootSplash("Starting GPS & Audio...", 75);
    hwInitGPS();
    hwInitAudio();

    // 7. Start Reticulum TCP + Ratspeak BLE Peer Transport (No LoRa)
    hwShowBootSplash("Starting Reticulum TCP + BLE...", 95);
    transport.begin(appCfg);

    // 8. Launch WadaMesh-inspired INTERmesh LVGL interface
    uiInit(&appCfg);

    batVolts = hwReadBatteryVoltage();
    batPct   = hwBatteryPercent(batVolts);
}

void loop() {
    hwUpdateGPS(gpsStatus);
    transport.loop();

    if (transport.consumeNewIncomingAlert()) {
        hwPlayChime(appCfg.audioMuted);
    }

    if (millis() - lastBatMs > 3000) {
        lastBatMs = millis();
        batVolts  = hwReadBatteryVoltage();
        batPct    = hwBatteryPercent(batVolts);
    }

    uiTick(gpsStatus, batVolts, batPct);
    delay(5);
}
