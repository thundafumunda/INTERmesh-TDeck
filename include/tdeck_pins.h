#pragma once

// =============================================================================
// Verified LilyGO T-Deck Plus (ESP32-S3FN16R8) Pin Definitions
// =============================================================================

// Peripheral Power Rail — MUST be set HIGH at boot (especially on battery!)
#define TDECK_POWERON_PIN      10

// Battery Voltage Monitor (ADC, 1:2 voltage divider)
#define TDECK_BAT_ADC_PIN      4

// Shared SPI Bus (TFT + microSD + SX1262 LoRa)
// IMPORTANT: Pull ALL THREE CS pins HIGH before starting any SPI peripheral.
#define TDECK_SPI_SCK          40
#define TDECK_SPI_MISO         38
#define TDECK_SPI_MOSI         41

#define TDECK_TFT_CS           12
#define TDECK_TFT_DC           11
#define TDECK_TFT_BL           42

#define TDECK_SD_CS            39

// SX1262 LoRa Radio (Kept DISABLED / CS HIGH in TCP-Only mode)
#define TDECK_LORA_CS          9
#define TDECK_LORA_RST         17
#define TDECK_LORA_BUSY        13
#define TDECK_LORA_DIO1        45

// I2C Bus (GT911 Capacitive Touch + ESP32-C3 QWERTY Keyboard)
#define TDECK_I2C_SDA          18
#define TDECK_I2C_SCL          8
#define TDECK_KB_ADDR          0x55
#define TDECK_KB_INT           46
#define TDECK_TOUCH_INT        16

// Trackball (Directional Hall Sensors + Center BOOT/Click Button)
#define TDECK_TB_UP            3
#define TDECK_TB_RIGHT         2
#define TDECK_TB_DOWN          15
#define TDECK_TB_LEFT          1
#define TDECK_TB_CLICK         0

// Onboard GPS Module (T-Deck Plus MIA-M10Q / L76K)
#define TDECK_GPS_TX           43
#define TDECK_GPS_RX           44
#define TDECK_GPS_BAUD         9600

// Speaker (MAX98357A I2S Output)
#define TDECK_I2S_WS           5
#define TDECK_I2S_BCK          7
#define TDECK_I2S_DOUT         6

// Microphone Array (ES7210 Codec — reserved for future voice notes)
#define TDECK_MIC_MCLK         48
#define TDECK_MIC_LRCK         21
#define TDECK_MIC_SCK          47
#define TDECK_MIC_DATA         14
