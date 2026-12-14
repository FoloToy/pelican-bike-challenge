idf_component_register(
    SRCS "main.c" "settings.c" "settings_view.c" "settings_runtime.c"
         "speaker.c" "ride.c" "scene.c"
    INCLUDE_DIRS "."
    PRIV_INCLUDE_DIRS "../components/bsp/src"
    REQUIRES bsp esp_lcd esp_timer esp_hw_support esp_system nvs_flash
)
