#pragma once
// Waveshare ESP32-S3-Touch-AMOLED-1.75
#define PIN_LCD_CS   12
#define PIN_LCD_RST  39
#define PIN_LCD_SCLK 38
#define PIN_LCD_D0   4
#define PIN_LCD_D1   5
#define PIN_LCD_D2   6
#define PIN_LCD_D3   7
#define LCD_W        466
#define LCD_H        466
#define PIN_I2C_SDA  15
#define PIN_I2C_SCL  14
#define PIN_TP_INT   11
#define PIN_TP_RST   40

// 8-pin header, USB end first (as printed): VBUS, GND, 3V3, TXD(43), RXD(44), IO16, IO17, IO18
#define PIN_K_TX     17  // to ISO 9141 Click RX
#define PIN_K_RX     18  // from ISO 9141 Click TX (Click VCC SEL = 3V3)
#define PIN_VSENSE   16  // 0-25 V voltage sensor output
