#include "tdeck_hw.h"
#include "tdeck_pins.h"
#include "boot_logo.h"
#include "startup_sound.h"
#include "fs_storage.h"
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <LittleFS.h>
#include <driver/i2s.h>
#include <math.h>

#include <AudioFileSourcePROGMEM.h>
#include <AudioFileSourceFS.h>
#include <AudioGeneratorMP3.h>
#include <AudioOutputI2S.h>

LGFX_TDeckPlus tft;

static HardwareSerial gpsSerial(1);
static TinyGPSPlus gpsParser;
static bool sdMounted  = false;
static bool audioReady = false;

// Trackball ISR accumulators
static volatile int16_t tbStepAccum  = 0;
static volatile bool tbClickedFlag   = false;
static volatile uint32_t tbLastClickMs = 0;

static void IRAM_ATTR isrTbUp()    { tbStepAccum--; }
static void IRAM_ATTR isrTbLeft()  { tbStepAccum--; }
static void IRAM_ATTR isrTbDown()  { tbStepAccum++; }
static void IRAM_ATTR isrTbRight() { tbStepAccum++; }
static void IRAM_ATTR isrTbClick() {
    uint32_t now = millis();
    if (now - tbLastClickMs > 180) {
        tbClickedFlag = true;
        tbLastClickMs = now;
    }
}

LGFX_TDeckPlus::LGFX_TDeckPlus() {
    {
        auto cfg = _bus.config();
        cfg.spi_host    = SPI2_HOST;
        cfg.spi_mode    = 0;
        cfg.freq_write  = 40000000;
        cfg.freq_read   = 16000000;
        cfg.spi_3wire   = false;
        cfg.use_lock    = true;
        cfg.dma_channel = SPI_DMA_CH_AUTO;
        cfg.pin_sclk    = TDECK_SPI_SCK;
        cfg.pin_mosi    = TDECK_SPI_MOSI;
        cfg.pin_miso    = TDECK_SPI_MISO;
        cfg.pin_dc      = TDECK_TFT_DC;
        _bus.config(cfg);
        _panel.setBus(&_bus);
    }
    {
        auto cfg = _panel.config();
        cfg.pin_cs           = TDECK_TFT_CS;
        cfg.pin_rst          = -1;
        cfg.pin_busy         = -1;
        cfg.memory_width     = 240;
        cfg.memory_height    = 320;
        cfg.panel_width      = 240;
        cfg.panel_height     = 320;
        cfg.offset_x         = 0;
        cfg.offset_y         = 0;
        cfg.offset_rotation  = 0;
        cfg.dummy_read_pixel = 8;
        cfg.dummy_read_bits  = 1;
        cfg.readable         = false;
        cfg.invert           = true;
        cfg.rgb_order        = false;
        cfg.dlen_16bit       = false;
        cfg.bus_shared       = true;
        _panel.config(cfg);
    }
    {
        auto cfg = _light.config();
        cfg.pin_bl      = TDECK_TFT_BL;
        cfg.invert      = false;
        cfg.freq        = 12000;
        cfg.pwm_channel = 7;
        _light.config(cfg);
        _panel.setLight(&_light);
    }
    {
        auto cfg = _touch.config();
        cfg.i2c_port   = 0;
        cfg.i2c_addr   = 0x5D; // GT911 default on T-Deck Plus
        cfg.pin_sda    = TDECK_I2C_SDA;
        cfg.pin_scl    = TDECK_I2C_SCL;
        cfg.pin_int    = TDECK_TOUCH_INT;
        cfg.pin_rst    = -1;
        cfg.freq       = 400000;
        cfg.x_min      = 0;
        cfg.x_max      = 239;
        cfg.y_min      = 0;
        cfg.y_max      = 319;
        cfg.bus_shared = true;
        _touch.config(cfg);
        _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
}

void hwInitEarlyPowerAndSPI() {
    // 1. Power on all T-Deck Plus peripherals (required when running on battery)
    pinMode(TDECK_POWERON_PIN, OUTPUT);
    digitalWrite(TDECK_POWERON_PIN, HIGH);
    delay(400);

    // 2. Pull ALL shared SPI chip-selects HIGH before touching the bus
    pinMode(TDECK_TFT_CS, OUTPUT);
    digitalWrite(TDECK_TFT_CS, HIGH);
    pinMode(TDECK_SD_CS, OUTPUT);
    digitalWrite(TDECK_SD_CS, HIGH);
    pinMode(TDECK_LORA_CS, OUTPUT);
    digitalWrite(TDECK_LORA_CS, HIGH);

    // 3. Hold SX1262 LoRa chip cleanly idle/disabled (TCP + BLE ONLY, NO LoRa)
    pinMode(TDECK_LORA_RST, OUTPUT);
    digitalWrite(TDECK_LORA_RST, LOW);
}

void hwInitDisplayAndInputs(uint8_t brightness) {
    Wire.begin(TDECK_I2C_SDA, TDECK_I2C_SCL, 400000);
    pinMode(TDECK_KB_INT, INPUT_PULLUP);

    // Shared SPI2 bus for ST7789 TFT + microSD
    SPI.begin(TDECK_SPI_SCK, TDECK_SPI_MISO, TDECK_SPI_MOSI);

    tft.init();
    tft.setRotation(1); // 320x240 landscape
    tft.setBrightness(brightness);
    tft.fillScreen(tft.color565(0x1A, 0x16, 0x2C));

    // Trackball directional interrupts + center click
    pinMode(TDECK_TB_UP, INPUT_PULLUP);
    pinMode(TDECK_TB_DOWN, INPUT_PULLUP);
    pinMode(TDECK_TB_LEFT, INPUT_PULLUP);
    pinMode(TDECK_TB_RIGHT, INPUT_PULLUP);
    pinMode(TDECK_TB_CLICK, INPUT_PULLUP);

    attachInterrupt(digitalPinToInterrupt(TDECK_TB_UP),    isrTbUp,    FALLING);
    attachInterrupt(digitalPinToInterrupt(TDECK_TB_DOWN),  isrTbDown,  FALLING);
    attachInterrupt(digitalPinToInterrupt(TDECK_TB_LEFT),  isrTbLeft,  FALLING);
    attachInterrupt(digitalPinToInterrupt(TDECK_TB_RIGHT), isrTbRight, FALLING);
    attachInterrupt(digitalPinToInterrupt(TDECK_TB_CLICK), isrTbClick, FALLING);

    analogReadResolution(12);
    pinMode(TDECK_BAT_ADC_PIN, INPUT);
}

void hwShowBootSplash(const char* statusMsg, uint8_t progressPct) {
    static bool logoDrawn = false;
    const uint16_t bgCol   = tft.color565(0x1A, 0x16, 0x2C);
    const uint16_t cyanCol = tft.color565(0x4F, 0xF6, 0xFB);
    const uint16_t barBg   = tft.color565(0x2D, 0x27, 0x4A);

    if (!logoDrawn) {
        tft.fillScreen(bgCol);
        int x = (320 - BOOT_LOGO_WIDTH) / 2;
        int y = 6;
        tft.pushImage(x, y, BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT,
                      (const lgfx::rgb565_t*)BOOT_LOGO_RGB565);
        logoDrawn = true;
    }

    // Progress bar + crisp status line at bottom of splash screen
    tft.fillRect(20, 212, 280, 24, bgCol);
    tft.fillRoundRect(50, 214, 220, 6, 3, barBg);
    int fillW = (220 * (int)progressPct) / 100;
    if (fillW > 0) {
        tft.fillRoundRect(50, 214, fillW, 6, 3, cyanCol);
    }

    tft.setTextColor(cyanCol, bgCol);
    tft.setTextDatum(TC_DATUM);
    tft.setTextSize(1);
    tft.drawString(statusMsg, 160, 224);
}

void hwPlayStartupSound(bool muted) {
    if (muted) return;

    AudioFileSource* src = nullptr;
    if (fsHasSdStartupMp3()) {
        src = new AudioFileSourceFS(SD, INTERMESH_SD_SOUND);
    } else if (fsHasLfsStartupMp3()) {
        src = new AudioFileSourceFS(LittleFS, INTERMESH_LFS_SOUND);
    } else {
        src = new AudioFileSourcePROGMEM(STARTUP_SOUND_MP3, STARTUP_SOUND_MP3_LEN);
    }

    AudioOutputI2S* out = new AudioOutputI2S(0, AudioOutputI2S::EXTERNAL_I2S);
    out->SetPinout(TDECK_I2S_BCK, TDECK_I2S_WS, TDECK_I2S_DOUT);
    out->SetOutputModeMono(true);
    out->SetGain(0.75f);

    AudioGeneratorMP3* mp3 = new AudioGeneratorMP3();
    if (mp3->begin(src, out)) {
        uint32_t startMs = millis();
        while (mp3->isRunning() && (millis() - startMs < 6000)) {
            if (!mp3->loop()) {
                mp3->stop();
            }
            yield();
        }
    }

    delete mp3;
    delete out;
    delete src;
}

void hwInitGPS() {
    gpsSerial.begin(TDECK_GPS_BAUD, SERIAL_8N1, TDECK_GPS_RX, TDECK_GPS_TX);
}

void hwInitAudio() {
    if (audioReady) return;
    i2s_config_t i2s_cfg = {};
    i2s_cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX);
    i2s_cfg.sample_rate = 16000;
    i2s_cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    i2s_cfg.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
    i2s_cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    i2s_cfg.intr_alloc_flags = 0;
    i2s_cfg.dma_buf_count = 4;
    i2s_cfg.dma_buf_len = 128;
    i2s_cfg.use_apll = false;

    i2s_pin_config_t pin_cfg = {};
    pin_cfg.bck_io_num = TDECK_I2S_BCK;
    pin_cfg.ws_io_num = TDECK_I2S_WS;
    pin_cfg.data_out_num = TDECK_I2S_DOUT;
    pin_cfg.data_in_num = I2S_PIN_NO_CHANGE;

    if (i2s_driver_install(I2S_NUM_0, &i2s_cfg, 0, nullptr) == ESP_OK) {
        i2s_set_pin(I2S_NUM_0, &pin_cfg);
        i2s_zero_dma_buffer(I2S_NUM_0);
        audioReady = true;
    }
}

bool hwInitSDCard() {
    sdMounted = SD.begin(TDECK_SD_CS, SPI, 10000000);
    return sdMounted;
}

bool hwIsSdMounted() { return sdMounted; }

void hwSetBrightness(uint8_t level) {
    if (level < 20) level = 20;
    tft.setBrightness(level);
}

char hwPollKeyboard() {
    Wire.requestFrom((uint8_t)TDECK_KB_ADDR, (uint8_t)1);
    if (Wire.available()) {
        char c = (char)Wire.read();
        if (c != 0x00 && c != (char)0xFF) {
            return c;
        }
    }
    return 0;
}

TrackballDelta hwConsumeTrackball() {
    TrackballDelta d;
    noInterrupts();
    d.steps = tbStepAccum;
    tbStepAccum = 0;
    d.clicked = tbClickedFlag;
    tbClickedFlag = false;
    interrupts();
    return d;
}

void hwUpdateGPS(GpsStatus& out) {
    while (gpsSerial.available() > 0) {
        gpsParser.encode(gpsSerial.read());
        out.charsRx++;
    }
    out.hasFix = gpsParser.location.isValid();
    out.sats   = gpsParser.satellites.isValid() ? gpsParser.satellites.value() : 0;
    if (out.hasFix) {
        out.lat = gpsParser.location.lat();
        out.lon = gpsParser.location.lng();
    }
    if (gpsParser.altitude.isValid()) {
        out.altMeters = gpsParser.altitude.meters();
    }
    if (gpsParser.time.isValid()) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d UTC",
                 gpsParser.time.hour(), gpsParser.time.minute(), gpsParser.time.second());
        out.utcTime = buf;
    }
}

float hwReadBatteryVoltage() {
    uint32_t mv = analogReadMilliVolts(TDECK_BAT_ADC_PIN);
    return (mv * 2.0f) / 1000.0f;
}

int hwBatteryPercent(float volts) {
    if (volts >= 4.18f) return 100;
    if (volts <= 3.30f) return 0;
    return (int)((volts - 3.30f) / (4.18f - 3.30f) * 100.0f);
}

void hwPlayChime(bool muted) {
    if (muted || !audioReady) return;
    int16_t samples[128];
    const float freqs[2] = { 880.0f, 1318.5f };
    for (int tone = 0; tone < 2; tone++) {
        for (int blk = 0; blk < 6; blk++) {
            for (int i = 0; i < 128; i++) {
                float t = (blk * 128 + i) / 16000.0f;
                samples[i] = (int16_t)(sinf(2.0f * PI * freqs[tone] * t) * 4200.0f);
            }
            size_t written = 0;
            i2s_write(I2S_NUM_0, samples, sizeof(samples), &written, 20);
        }
    }
    i2s_zero_dma_buffer(I2S_NUM_0);
}
