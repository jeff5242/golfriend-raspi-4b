#include "esp_check.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st7703.h"
#include "ui_board.h"

static const char *TAG = "ui_panel";

/*
 * Waveshare 4B 的面板是 ST7703（720x720）。原廠韌體備份裡有
 * 「Detected ST7703; selecting 720x720 initialization」與 esp_lcd_new_panel_st7703。
 * DSI 速率、像素時脈、時序、初始化指令全部用原廠驅動 waveshare/esp_lcd_st7703 的預設值
 * （ST7703_720_720_PANEL_60HZ_DPI_CONFIG：38 MHz、2 lane 480 Mbps），和原廠 BSP 相同。
 */
esp_err_t ui_panel_init(ui_board_t *out)
{
    esp_lcd_dsi_bus_handle_t dsi = NULL;
    const esp_lcd_dsi_bus_config_t bus_cfg = ST7703_PANEL_BUS_DSI_2CH_CONFIG();
    ESP_RETURN_ON_ERROR(esp_lcd_new_dsi_bus(&bus_cfg, &dsi), TAG, "DSI bus");

    const esp_lcd_dbi_io_config_t dbi_cfg = ST7703_PANEL_IO_DBI_CONFIG();
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_dbi(dsi, &dbi_cfg, &out->io), TAG, "DBI io");

    esp_lcd_dpi_panel_config_t dpi_cfg =
        ST7703_720_720_PANEL_60HZ_DPI_CONFIG(LCD_COLOR_PIXEL_FORMAT_RGB565);
    dpi_cfg.num_fbs = 2;  /* 兩張畫面記憶體：畫完整張再切換，換頁不會看到畫到一半 */

    st7703_vendor_config_t vendor_cfg = {
        .flags = {.use_mipi_interface = 1},
        .mipi_config = {.dsi_bus = dsi, .dpi_config = &dpi_cfg},
    };
    const esp_lcd_panel_dev_config_t dev_cfg = {
        .reset_gpio_num = UI_LCD_RST_GPIO,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
        .vendor_config = &vendor_cfg,
    };
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7703(out->io, &dev_cfg, &out->panel), TAG, "panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(out->panel), TAG, "panel reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(out->panel), TAG, "panel init");
    return esp_lcd_panel_disp_on_off(out->panel, true);
}

const char *ui_panel_name(void)
{
    return "ST7703";
}
