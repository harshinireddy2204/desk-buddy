// config.h: every pin, size and tuning number in one place.
#pragma once

#define ZORO_VERSION "v4.0"

// --- Display (CO5300 AMOLED over QSPI) ---
#define LCD_SDIO0   4
#define LCD_SDIO1   5
#define LCD_SDIO2   6
#define LCD_SDIO3   7
#define LCD_SCLK   38
#define LCD_CS     12
#define LCD_RESET  39
#define LCD_W     466
#define LCD_H     466
#define LCD_ROTATION 1          // how the board sits in Zoro's head

// --- Shared I2C bus: touch, IMU, power chip, RTC, audio codecs ---
#define I2C_SDA   15
#define I2C_SCL   14
#define TOUCH_INT 11            // also wakes Zoro from deep sleep
#define TOUCH_RST 40

// --- Audio (ES8311 speaker codec + ES7210 microphone chip) ---
#define I2S_MCK   42
#define I2S_BCK    9
#define I2S_WS    45
#define I2S_DOUT   8            // ESP32 -> speaker
#define I2S_DIN   10            // microphones -> ESP32
#define AMP_EN    46            // speaker amplifier on/off
#define BOOT_BTN   0            // BOOT button = push to talk

// Everything Zoro plays or hears runs at 24 kHz: exactly OpenAI's rate, so the
// voice and the microphones never need converting (conversion adds hiss).
#define AUDIO_RATE 24000

// --- Home: change these three lines if you live somewhere else ---
// ZORO_TZ is a POSIX time zone, ZORO_TZ_URL the same zone's name with / as %2F.
// The weather position is set on the settings page.
#define ZORO_PLACE  "Lowell, Massachusetts, USA"
#define ZORO_TZ_URL "America%2FNew_York"
#define ZORO_TZ "EST5EDT,M3.2.0,M11.1.0"

// --- Behaviour ---
#define SLEEP_AFTER_MS   (5UL * 60 * 1000)   // deep sleep on battery when idle
#define NIGHT_FROM_HOUR  22                  // screen dims 22:00 .. 07:00
#define NIGHT_TO_HOUR     7
#define LOW_BATTERY_PCT  20
