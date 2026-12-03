#pragma once
/*
 * 板子的螢幕、觸控腳位與參數。板子由 menuconfig 的 GOLF_BOARD 選擇（用 tools/idf_board.sh）。
 * 面板初始化在各自的檔案：ui_panel_jd9165.c（Guition）、ui_panel_ws4b.c（Waveshare 4B）。
 * 加新板子時：這裡加一段腳位，另外加一個 ui_panel_*.c。
 */
#include "esp_err.h"
#include "esp_lcd_types.h"
#include "esp_lcd_touch.h"
#include "sdkconfig.h"

#if CONFIG_GOLF_BOARD_WAVESHARE_4B
/*
 * Waveshare ESP32-P4-WIFI6-Touch-LCD-4B（4 吋 720x720 MIPI-DSI，JD9365DA 或 ST7703 ＋ GT911 觸控）。
 * 腳位來源：原廠 BSP waveshare/esp32_p4_wifi6_touch_lcd_4b 3.0.1（2026-12-03 讀取）。
 */
#define UI_BOARD_NAME          "Waveshare 4B"
#define UI_LCD_H_RES           720
#define UI_LCD_V_RES           720
#define UI_LCD_RST_GPIO        27
#define UI_LCD_BL_GPIO         26
#define UI_LCD_BL_ACTIVE_LOW   1      /* PWM 反相：佔空比越低越亮（同原廠 BSP 的 output_invert） */
#define UI_LCD_BL_PWM_HZ       5000   /* 同原廠 BSP */
/* 晶片內建 LDO 第 4 路給板上的 3.3 V（面板與 TF 卡）；原廠 BSP 開螢幕前先開它。 */
#define UI_BOARD_VO4_MV        3300
#else
/*
 * Guition JC1060P470（7 吋 1024x600 MIPI-DSI JD9165 ＋ GT911 觸控）。
 * 腳位來源：廠商板子定義 github.com/Guition-JC/Guition
 *   components/board/guition_boards/jc1060p470/board_pins.h（2026-11-22 讀取）。
 */
#define UI_BOARD_NAME          "Guition JC1060P470"
#define UI_LCD_H_RES           1024
#define UI_LCD_V_RES           600
/* 重置是 GPIO0，不是廠商 board_pins.h 寫的 GPIO27。2026-11-22 實測：拉低 GPIO0 後面板
 * 暫存器回到預設值，拉低 GPIO27 沒有變化；出廠程式傳給驅動的也是 0。 */
#define UI_LCD_RST_GPIO        0
#define UI_LCD_BL_GPIO         23     /* 高電位亮 */
#define UI_LCD_BL_ACTIVE_LOW   0
#define UI_LCD_BL_PWM_HZ       20000  /* 同出廠程式；高於人耳可聽範圍 */
#define UI_BOARD_VO4_MV        0      /* 這塊板子的第 4 路由 TF 卡自己開（tfcard.c） */
#endif

/* 兩塊板子相同 */
#define UI_LCD_DSI_LDO_CHAN   3    /* MIPI D-PHY 電源：P4 內建 LDO 第 3 路 */
#define UI_LCD_DSI_LDO_MV     2500
#define UI_BOARD_VO4_CHAN     4
#define UI_TOUCH_I2C_PORT     0
#define UI_TOUCH_SDA_GPIO     7
#define UI_TOUCH_SCL_GPIO     8

typedef struct {
    esp_lcd_panel_io_handle_t io;
    esp_lcd_panel_handle_t panel;
    esp_lcd_touch_handle_t touch;  /* 觸控初始化失敗時為 NULL，畫面照常顯示 */
} ui_board_t;

/* 開 D-PHY 電源、初始化 DSI 面板與觸控。背光保持關閉。 */
esp_err_t ui_board_init(ui_board_t *out);

/* 背光亮度 0–100。 */
esp_err_t ui_board_set_backlight(int percent);

/* 各板子的面板初始化（ui_panel_*.c）。D-PHY 電源已經開好；成功時填 out->io、out->panel 並開顯示。 */
esp_err_t ui_panel_init(ui_board_t *out);
const char *ui_panel_name(void);
/* 讀面板的識別碼與狀態暫存器並印在 log（除錯主控台的 L）。面板沒有回應時印錯誤。 */
void ui_panel_log_status(void);
