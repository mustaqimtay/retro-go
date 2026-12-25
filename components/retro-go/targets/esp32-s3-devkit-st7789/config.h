// =====================================================================================================
// ESP32-S3-DevKitC-1 + 2.4"/2.8" ST7789V 240x320 SPI TFT (landscape 320x240), games on microSD only.
//
// This is a SEPARATE target from `esp32-s3-devkit` (which drives an ILI9341 and keeps games in the
// internal "vfs" flash partition). Do not merge the two: see docs/README.md in this folder.
// Build with:  python rg_tool.py --target esp32-s3-devkit-st7789 build
// =====================================================================================================

// Target definition
#define RG_TARGET_NAME             "ESP32-S3-DEVKIT-ST7789"

// Storage
// microSD ONLY (SPI3, pins below). The internal "vfs" flash partition is NOT mounted by this target,
// so ROMs left in internal flash by the `esp32-s3-devkit` build are invisible here (but not erased).
// To fall back to internal flash when no card mounts, uncomment RG_STORAGE_FLASH_PARTITION.
#define RG_STORAGE_ROOT             "/sd"
#define RG_STORAGE_SDSPI_HOST       SPI3_HOST
#define RG_STORAGE_SDSPI_SPEED      SDMMC_FREQ_DEFAULT
// #define RG_STORAGE_FLASH_PARTITION  "vfs"

// No-buttons helper (see launcher/main/main.c): on first boot, start a GBC game from this folder,
// preferring a name containing RG_LAUNCHER_AUTOSTART_MATCH. Runs once (marker /sd/retro-go/config/autostart.done).
// Comment both lines out once buttons are wired.
#define RG_LAUNCHER_AUTOSTART_DIR   RG_STORAGE_ROOT "/roms/gbc"
#define RG_LAUNCHER_AUTOSTART_MATCH "Pokemon - Crystal"

// Audio
#define RG_AUDIO_USE_INT_DAC        0   // 0 = Disable, 1 = GPIO25, 2 = GPIO26, 3 = Both
#define RG_AUDIO_USE_EXT_DAC        1   // 0 = Disable, 1 = Enable

// Video
// ST7789V native resolution is 240x320 portrait; MADCTL MV swaps it to 320x240 landscape.
// The shared ili9341.h driver already sends SWRESET, COLMOD 0x55 (RGB565), SLPOUT and DISPON,
// and writes MADCTL from RG_SCREEN_ROTATION / RG_SCREEN_RGB_BGR below. Only panel tuning goes in INIT.
#define RG_SCREEN_DRIVER            0   // 0 = ILI9341/ST7789
#define RG_SCREEN_HOST              SPI2_HOST
#define RG_SCREEN_SPEED             SPI_MASTER_FREQ_40M // ST7789V is rated ~62 MHz; 80M usually glitches
#define RG_SCREEN_BACKLIGHT         1
#define RG_SCREEN_WIDTH             320
#define RG_SCREEN_HEIGHT            240
#define RG_SCREEN_ROTATE            0
#define RG_SCREEN_VISIBLE_AREA      {0, 0, 0, 0}
#define RG_SCREEN_SAFE_AREA         {0, 0, 0, 0}
// MADCTL = (RG_SCREEN_RGB_BGR ? 0x08 : 0) | (RG_SCREEN_ROTATION << 5)
//   5 -> 0xA0 (MY|MV): landscape, same orientation as the old ILI9341 build (SD slot up).
//   3 -> 0x60 (MX|MV): landscape rotated 180 degrees. Picture mirrored? try 1 or 7.
// Red and blue swapped? set RG_SCREEN_RGB_BGR to 1.
#define RG_SCREEN_ROTATION          5
#define RG_SCREEN_RGB_BGR           0
#define RG_SCREEN_INIT()                                                                                   \
    ILI9341_CMD(0xB2, 0x0C, 0x0C, 0x00, 0x33, 0x33); /* Porch control */                                   \
    ILI9341_CMD(0xB7, 0x35);                         /* Gate control (VGH 13.26V, VGL -10.43V) */          \
    ILI9341_CMD(0xBB, 0x19);                         /* VCOM setting */                                    \
    ILI9341_CMD(0xC0, 0x2C);                         /* LCM control */                                     \
    ILI9341_CMD(0xC2, 0x01);                         /* VDV and VRH command enable */                      \
    ILI9341_CMD(0xC3, 0x12);                         /* VRH set */                                         \
    ILI9341_CMD(0xC4, 0x20);                         /* VDV set */                                         \
    ILI9341_CMD(0xC6, 0x0F);                         /* Frame rate 60 Hz (0x01 = 111 Hz) */                \
    ILI9341_CMD(0xD0, 0xA4, 0xA1);                   /* Power control 1 */                                 \
    ILI9341_CMD(0xE0, 0xD0, 0x04, 0x0D, 0x11, 0x13, 0x2B, 0x3F, 0x54, 0x4C, 0x18, 0x0D, 0x0B, 0x1F, 0x23); \
    ILI9341_CMD(0xE1, 0xD0, 0x04, 0x0C, 0x11, 0x13, 0x2C, 0x3F, 0x44, 0x51, 0x2F, 0x1F, 0x1F, 0x20, 0x23); \
    ILI9341_CMD(0x20);                               /* Inversion OFF: this panel showed negative colors with 0x21 (2026-12-21). Some ST7789V panels need 0x21 */
#define RG_SCREEN_DEINIT() \
    lcd_set_backlight(0);  \
    ILI9341_CMD(0x01);


// Input
// Normally open buttons wired between GPIO and GND.
#define RG_GAMEPAD_GPIO_MAP {\
    {RG_KEY_UP,     .num = GPIO_NUM_6,  .pullup = 1, .level = 0},\
    {RG_KEY_RIGHT,  .num = GPIO_NUM_7,  .pullup = 1, .level = 0},\
    {RG_KEY_DOWN,   .num = GPIO_NUM_8,  .pullup = 1, .level = 0},\
    {RG_KEY_LEFT,   .num = GPIO_NUM_18, .pullup = 1, .level = 0},\
    {RG_KEY_A,      .num = GPIO_NUM_15, .pullup = 1, .level = 0},\
    {RG_KEY_B,      .num = GPIO_NUM_5,  .pullup = 1, .level = 0},\
    {RG_KEY_SELECT, .num = GPIO_NUM_16, .pullup = 1, .level = 0},\
    {RG_KEY_START,  .num = GPIO_NUM_17, .pullup = 1, .level = 0},\
}
#define RG_GAMEPAD_VIRT_MAP {\
    {RG_KEY_MENU,   .src = RG_KEY_SELECT | RG_KEY_START},\
    {RG_KEY_OPTION, .src = RG_KEY_SELECT | RG_KEY_A},\
}

// Battery
// No battery meter: 3x AA alkaline feeds the DevKit 5V pin directly, with no divider on GPIO4.
// #define RG_BATTERY_DRIVER           1
// #define RG_BATTERY_ADC_UNIT         ADC_UNIT_1
// #define RG_BATTERY_ADC_CHANNEL      ADC_CHANNEL_3
// #define RG_BATTERY_CALC_PERCENT(raw) (((raw) * 2.f - 3300.f) / (4500.f - 3300.f) * 100.f)
// #define RG_BATTERY_CALC_VOLTAGE(raw) ((raw) * 2.f * 0.001f)


// Status LED
#define RG_GPIO_LED                 GPIO_NUM_38

// SPI display (same wires as the esp32-s3-devkit ILI9341 build)
#define RG_GPIO_LCD_MISO            GPIO_NUM_NC
#define RG_GPIO_LCD_MOSI            GPIO_NUM_12
#define RG_GPIO_LCD_CLK             GPIO_NUM_48
#define RG_GPIO_LCD_CS              GPIO_NUM_14
#define RG_GPIO_LCD_DC              GPIO_NUM_47
#define RG_GPIO_LCD_BCKL            GPIO_NUM_39
#define RG_GPIO_LCD_RST             GPIO_NUM_3

// TFT module microSD slot (separate SPI bus)
#define RG_GPIO_SDSPI_MISO          GPIO_NUM_9
#define RG_GPIO_SDSPI_MOSI          GPIO_NUM_11
#define RG_GPIO_SDSPI_CLK           GPIO_NUM_13
#define RG_GPIO_SDSPI_CS            GPIO_NUM_10

// External I2S DAC
#define RG_GPIO_SND_I2S_BCK         41
#define RG_GPIO_SND_I2S_WS          42
#define RG_GPIO_SND_I2S_DATA        40
