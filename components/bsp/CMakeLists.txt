# Direct panel, buttons, speaker and optional fuel gauge.
idf_component_register(
    SRCS "src/bsp_i2c.c"
         "src/bsp_display.c"
         "src/bsp_display_rounding.c"
         "src/bsp_button.c"
         "src/bsp_battery.c"
         "src/bsp_audio.c"
         "src/bsp_es8311_sleep_check.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_driver_i2c esp_lcd button esp_adc
    PRIV_REQUIRES esp_timer esp_driver_i2s esp_codec_dev
)
