# 面板驅動與內建待機圖依板子選擇（menuconfig 的 GOLF_BOARD）
if(CONFIG_GOLF_BOARD_WAVESHARE_4B)
    set(ui_panel_src "ui_panel_ws4b.c")
    set(ui_standby_jpg "assets/standby_720x720.jpg")
else()
    set(ui_panel_src "ui_panel_jd9165.c")
    set(ui_standby_jpg "assets/standby.jpg")
endif()

idf_component_register(SRCS "ui.c" "ui_board.c" "${ui_panel_src}" "ui_image.c" "ui_debug.c" "ui_input.c" "ui_scan.c" "ui_wifi.c"
                            "fonts/ui_font_tc_24.c" "fonts/ui_font_tc_32.c" "fonts/ui_font_tc_56.c"
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "."
                       EMBED_FILES "${ui_standby_jpg}"
                       REQUIRES esp_lcd esp_driver_i2c esp_driver_ledc esp_driver_gpio esp_hw_support
                                esp_driver_jpeg esp_mm hal standby_store)
