#include "ui_board.h"

#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_touch_gt911.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"

static const char *TAG = "ui_board";

#define BL_LEDC_TIMER   LEDC_TIMER_1
#define BL_LEDC_CHANNEL LEDC_CHANNEL_1
#define BL_DUTY_BITS    LEDC_TIMER_10_BIT
#define BL_DUTY_MAX     ((1 << 10) - 1)
#define TOUCH_PROBE_MS   100

static esp_err_t backlight_init(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = BL_DUTY_BITS,
        .timer_num = BL_LEDC_TIMER,
        .freq_hz = UI_LCD_BL_PWM_HZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer), TAG, "backlight timer");
    const ledc_channel_config_t channel = {
        .gpio_num = UI_LCD_BL_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = BL_LEDC_CHANNEL,
        .timer_sel = BL_LEDC_TIMER,
        .duty = 0,
        .flags.output_invert = UI_LCD_BL_ACTIVE_LOW,  /* 佔空比 0 一律是「不亮」 */
    };
    return ledc_channel_config(&channel);
}

esp_err_t ui_board_set_backlight(int percent)
{
    if (percent < 0) {
        percent = 0;
    } else if (percent > 100) {
        percent = 100;
    }
    ESP_RETURN_ON_ERROR(
        ledc_set_duty(LEDC_LOW_SPEED_MODE, BL_LEDC_CHANNEL, (uint32_t)(BL_DUTY_MAX * percent / 100)),
        TAG, "backlight duty");
    return ledc_update_duty(LEDC_LOW_SPEED_MODE, BL_LEDC_CHANNEL);
}

/* MIPI D-PHY 電源，以及（有需要的板子）板上 3.3 V。 */
static esp_err_t power_init(void)
{
    esp_ldo_channel_handle_t ldo = NULL;
    const esp_ldo_channel_config_t phy_cfg = {
        .chan_id = UI_LCD_DSI_LDO_CHAN,
        .voltage_mv = UI_LCD_DSI_LDO_MV,
    };
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&phy_cfg, &ldo), TAG, "D-PHY LDO");
#if UI_BOARD_VO4_MV > 0
    const esp_ldo_channel_config_t vo4_cfg = {
        .chan_id = UI_BOARD_VO4_CHAN,
        .voltage_mv = UI_BOARD_VO4_MV,
    };
    ESP_RETURN_ON_ERROR(esp_ldo_acquire_channel(&vo4_cfg, &ldo), TAG, "VO4 LDO");
#endif
    return ESP_OK;
}

static esp_err_t touch_init(esp_lcd_touch_handle_t *out)
{
    i2c_master_bus_handle_t bus = NULL;
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = UI_TOUCH_I2C_PORT,
        .sda_io_num = UI_TOUCH_SDA_GPIO,
        .scl_io_num = UI_TOUCH_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus), TAG, "touch i2c bus");

    /* GT911 的位址由重置時 INT 腳的電位決定；沒有接 INT 的板子兩個位址都可能出現 */
    esp_lcd_panel_io_handle_t io = NULL;
    esp_lcd_panel_io_i2c_config_t io_cfg = ESP_LCD_TOUCH_IO_I2C_GT911_CONFIG();
    if (i2c_master_probe(bus, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS, TOUCH_PROBE_MS) != ESP_OK &&
        i2c_master_probe(bus, ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP, TOUCH_PROBE_MS) == ESP_OK) {
        io_cfg.dev_addr = ESP_LCD_TOUCH_IO_I2C_GT911_ADDRESS_BACKUP;
    }
    ESP_LOGI(TAG, "touch GT911 at 0x%02X", (unsigned)io_cfg.dev_addr);
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_cfg, &io), TAG, "touch io");

    const esp_lcd_touch_config_t cfg = {
        .x_max = UI_LCD_H_RES,
        .y_max = UI_LCD_V_RES,
        .rst_gpio_num = GPIO_NUM_NC,  /* 兩塊板子都不用 RST、INT：觸控用輪詢讀取 */
        .int_gpio_num = GPIO_NUM_NC,
    };
    return esp_lcd_touch_new_i2c_gt911(io, &cfg, out);
}

esp_err_t ui_board_init(ui_board_t *out)
{
    if (out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    *out = (ui_board_t){0};
    ESP_RETURN_ON_ERROR(backlight_init(), TAG, "backlight");
    ESP_RETURN_ON_ERROR(power_init(), TAG, "power");
    ESP_RETURN_ON_ERROR(ui_panel_init(out), TAG, "panel init");
    ESP_LOGI(TAG, "%s: panel %s %dx%d ready", UI_BOARD_NAME, ui_panel_name(), UI_LCD_H_RES,
             UI_LCD_V_RES);

    const esp_err_t err = touch_init(&out->touch);
    if (err != ESP_OK) {
        /* 流程靠掃碼器，不靠觸控：觸控壞了照常開機 */
        ESP_LOGW(TAG, "touch GT911 not available: %s", esp_err_to_name(err));
        out->touch = NULL;
    }
    return ESP_OK;
}
