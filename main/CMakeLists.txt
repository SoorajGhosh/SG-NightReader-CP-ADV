idf_component_register(
    SRCS "main.c" "ui.c" "book.c" "library.c" "store.c" "gfx.c" "hal/board.c"
         "epub/epub.c" "epub/epub_css.c" "epub/epub_raster.c" "epub/epub_png.c"
         "epub/epub_svg.c" "epub/pjpg_detail.c" "epub/pjpg_preview.c"
    INCLUDE_DIRS "." "hal" "epub"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_driver_spi esp_driver_sdspi
                  esp_adc esp_app_format esp_timer esp_rom fatfs sdmmc)
