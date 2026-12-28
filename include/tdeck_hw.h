#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <TinyGPSPlus.h>

class LGFX_TDeckPlus : public lgfx::LGFX_Device {
    lgfx::Panel_ST7789 _panel;
    lgfx::Bus_SPI      _bus;
    lgfx::Light_PWM    _light;
    lgfx::Touch_GT911  _touch;

public:
    LGFX_TDeckPlus();
};

struct GpsStatus {
    bool hasFix       = false;
    uint32_t sats     = 0;
    double lat        = 0.0;
    double lon        = 0.0;
    double altMeters  = 0.0;
    String utcTime    = "--:--:--";
    uint32_t charsRx  = 0;
};

struct TrackballDelta {
    int16_t steps = 0;
    bool clicked  = false;
};

extern LGFX_TDeckPlus tft;

void hwInitEarlyPowerAndSPI();
void hwInitDisplayAndInputs(uint8_t brightness);
void hwShowBootSplash(const char* statusMsg, uint8_t progressPct);
void hwPlayStartupSound(bool muted);
void hwInitGPS();
void hwInitAudio();
bool hwInitSDCard();

void hwSetBrightness(uint8_t level);
char hwPollKeyboard();
TrackballDelta hwConsumeTrackball();
void hwUpdateGPS(GpsStatus& out);
float hwReadBatteryVoltage();
int hwBatteryPercent(float volts);
void hwPlayChime(bool muted);
bool hwIsSdMounted();
