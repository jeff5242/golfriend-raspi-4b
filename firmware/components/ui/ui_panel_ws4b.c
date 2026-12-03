#include <string.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_lcd_jd9365.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st7703.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ui_board.h"
#include "ui_panel_jd9365_720_cmds.h"

static const char *TAG = "ui_panel";

/*
 * Waveshare 4B 出貨時有兩種 4 吋 720x720 面板：JD9365DA（型號 8904ANT）與 ST7703。
 * 兩種的初始化指令與時序都不同，送錯時有背光、沒有畫面。
 * 原廠程式（waveshareteam/waveshare_boards 的 setup_device.c）開機時讀面板識別碼再決定，
 * 這裡照同樣的做法。2026-12-03 實測：Jeff 手上這一塊回報 93 65 04，是 JD9365DA。
 *
 * 注意：按 reset 鍵或重新燒錄不會讓面板斷電，面板會留著上一個程式寫的設定。
 * 所以「換了程式後畫面正常」不代表初始化指令是對的，必須重新插電再確認一次。
 */

/* MIPI DCS 標準暫存器 */
#define DCS_READ_ID          0x04
#define DCS_READ_POWER_MODE  0x0A  /* bit4 = 已離開睡眠，bit2 = 顯示開啟；正常是 0x1C 或 0x9C */
#define DCS_READ_DISP_STATUS 0x09

#define PANEL_ID_LEN         3
#define PANEL_DSI_LANES      2
#define PANEL_DSI_LANE_MBPS  480   /* 兩種面板相同（原廠 board_peripherals.yaml） */
#define PANEL_RESET_HIGH_MS  5
#define PANEL_RESET_LOW_MS   10
#define PANEL_RESET_WAIT_MS  120   /* 重置放開後要等這麼久才讀得到識別碼 */

/* JD9365DA 的時序（原廠 set_jd9365_720_square_timing）。
 * 像素時脈用 240/7 MHz：P4 可以精確產生；寫 36 MHz 時 IDF 的時序補償會讓前廊變成無效值。 */
#define JD9365_DPI_CLOCK_MHZ (240.0f / 7.0f)
#define JD9365_HSYNC_BACK    30
#define JD9365_HSYNC_PULSE   24
#define JD9365_HSYNC_FRONT   30
#define JD9365_VSYNC_BACK    16
#define JD9365_VSYNC_PULSE   2
#define JD9365_VSYNC_FRONT   12

static const uint8_t ID_ST7703[PANEL_ID_LEN] = {0x38, 0x21, 0x1F};
static const uint8_t ID_JD9365[PANEL_ID_LEN] = {0x93, 0x65, 0x04};

static esp_lcd_panel_io_handle_t s_io;
static const char *s_name = "unknown";

/* 面板驅動要到建立之後才重置；識別碼要先重置才讀得到，所以這裡自己拉一次重置腳 */
static esp_err_t reset_for_probe(void)
{
    const gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << UI_LCD_RST_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&cfg), TAG, "reset gpio");
    gpio_set_level(UI_LCD_RST_GPIO, 1);
    vTaskDelay(pdMS_TO_TICKS(PANEL_RESET_HIGH_MS));
    gpio_set_level(UI_LCD_RST_GPIO, 0);
    vTaskDelay(pdMS_TO_TICKS(PANEL_RESET_LOW_MS));
    gpio_set_level(UI_LCD_RST_GPIO, 1);
    vTaskDelay(pdMS_TO_TICKS(PANEL_RESET_WAIT_MS));
    return ESP_OK;
}

static esp_err_t new_jd9365(esp_lcd_dsi_bus_handle_t dsi, const esp_lcd_panel_dev_config_t *base,
                            ui_board_t *out)
{
    const esp_lcd_dpi_panel_config_t dpi_cfg = {
        .virtual_channel = 0,
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = JD9365_DPI_CLOCK_MHZ,
        .pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565,
        .num_fbs = 2,  /* 兩張畫面記憶體：畫完整張再切換，換頁不會看到畫到一半 */
        .video_timing = {
            .h_size = UI_LCD_H_RES,
            .v_size = UI_LCD_V_RES,
            .hsync_back_porch = JD9365_HSYNC_BACK,
            .hsync_pulse_width = JD9365_HSYNC_PULSE,
            .hsync_front_porch = JD9365_HSYNC_FRONT,
            .vsync_back_porch = JD9365_VSYNC_BACK,
            .vsync_pulse_width = JD9365_VSYNC_PULSE,
            .vsync_front_porch = JD9365_VSYNC_FRONT,
        },
        .flags = {.use_dma2d = true},
    };
    jd9365_vendor_config_t vendor_cfg = {
        .init_cmds = ui_panel_jd9365_720_cmds,
        .init_cmds_size = sizeof(ui_panel_jd9365_720_cmds) / sizeof(ui_panel_jd9365_720_cmds[0]),
        .mipi_config = {.dsi_bus = dsi, .dpi_config = &dpi_cfg, .lane_num = PANEL_DSI_LANES},
    };
    esp_lcd_panel_dev_config_t dev_cfg = *base;
    dev_cfg.vendor_config = &vendor_cfg;
    s_name = "JD9365DA";
    return esp_lcd_new_panel_jd9365(out->io, &dev_cfg, &out->panel);
}

/* 時序、初始化指令用原廠驅動 waveshare/esp_lcd_st7703 的預設值（38 MHz）。
 * 沒有這種面板的板子可以測，這條路徑未驗證。 */
static esp_err_t new_st7703(esp_lcd_dsi_bus_handle_t dsi, const esp_lcd_panel_dev_config_t *base,
                            ui_board_t *out)
{
    esp_lcd_dpi_panel_config_t dpi_cfg =
        ST7703_720_720_PANEL_60HZ_DPI_CONFIG(LCD_COLOR_PIXEL_FORMAT_RGB565);
    dpi_cfg.num_fbs = 2;
    st7703_vendor_config_t vendor_cfg = {
        .flags = {.use_mipi_interface = 1},
        .mipi_config = {.dsi_bus = dsi, .dpi_config = &dpi_cfg},
    };
    esp_lcd_panel_dev_config_t dev_cfg = *base;
    dev_cfg.vendor_config = &vendor_cfg;
    s_name = "ST7703";
    return esp_lcd_new_panel_st7703(out->io, &dev_cfg, &out->panel);
}

esp_err_t ui_panel_init(ui_board_t *out)
{
    esp_lcd_dsi_bus_handle_t dsi = NULL;
    const esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id = 0,
        .num_data_lanes = PANEL_DSI_LANES,
        /* v3 晶片只能用 XTAL 這一組時脈來源；舊名 MIPI_DSI_PHY_CLK_SRC_DEFAULT 是 v1 的 PLL_F20M，
         * 在 v3.2 上 esp_lcd_new_dsi_bus 會 abort（2026-12-03 實測） */
        .phy_clk_src = MIPI_DSI_PHY_PLLREF_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps = PANEL_DSI_LANE_MBPS,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_cfg, &dsi), TAG, "DSI bus");

    const esp_lcd_dbi_io_config_t dbi_cfg = {
        .virtual_channel = 0,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(dsi, &dbi_cfg, &out->io), TAG, "DBI io");

    ESP_RETURN_ON_ERROR(reset_for_probe(), TAG, "panel reset");
    uint8_t id[PANEL_ID_LEN] = {0};
    ESP_RETURN_ON_ERROR(esp_lcd_panel_io_rx_param(out->io, DCS_READ_ID, id, sizeof id), TAG,
                        "read panel id");
    ESP_LOGI(TAG, "panel id %02X %02X %02X", id[0], id[1], id[2]);

    const esp_lcd_panel_dev_config_t dev_cfg = {
        .reset_gpio_num = UI_LCD_RST_GPIO,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    if (memcmp(id, ID_JD9365, sizeof id) == 0) {
        ESP_RETURN_ON_ERROR(new_jd9365(dsi, &dev_cfg, out), TAG, "JD9365 panel");
    } else if (memcmp(id, ID_ST7703, sizeof id) == 0) {
        ESP_RETURN_ON_ERROR(new_st7703(dsi, &dev_cfg, out), TAG, "ST7703 panel");
    } else {
        /* 不認得的面板不得亂送初始化指令 */
        ESP_LOGE(TAG, "unknown panel id, display stays off");
        return ESP_ERR_NOT_SUPPORTED;
    }
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(out->panel), TAG, "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(out->panel), TAG, "panel init");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(out->panel, true), TAG, "display on");
    s_io = out->io;
    ui_panel_log_status();
    return ESP_OK;
}

void ui_panel_log_status(void)
{
    if (s_io == NULL) {
        return;
    }
    uint8_t id[PANEL_ID_LEN] = {0};
    uint8_t mode = 0;
    const esp_err_t e1 = esp_lcd_panel_io_rx_param(s_io, DCS_READ_ID, id, sizeof id);
    const esp_err_t e2 = esp_lcd_panel_io_rx_param(s_io, DCS_READ_POWER_MODE, &mode, 1);
    ESP_LOGI(TAG, "%s id %02X %02X %02X (%s), power mode 0x%02X (%s)", s_name, id[0], id[1], id[2],
             esp_err_to_name(e1), mode, esp_err_to_name(e2));
}

const char *ui_panel_name(void)
{
    return s_name;
}
