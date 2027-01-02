idf_component_register(
    SRCS "main.c" "ui.c" "ui_parts.c" "ui_home.c" "ui_stats.c" "ui_books.c" "ui_browse.c" "ui_order.c" "ui_settings.c" "ui_theme.c"
         "ui_pictures.c" "ui_sound.c" "ui_files.c" "ui_share.c" "share.c" "http.c" "web/page.S" "ui_reader.c" "stats.c" "theme.c" "covers.c" "picture.c" "sound.c" "book.c" "library.c" "order.c" "store.c" "gfx.c" "hal/board.c" "hal/wifi.c"
         "../third_party/qrcodegen/qrcodegen.c"
         "epub/epub.c" "epub/epub_css.c" "epub/epub_raster.c" "epub/epub_png.c"
         "epub/epub_svg.c" "epub/pjpg_detail.c" "epub/pjpg_preview.c"
    INCLUDE_DIRS "." "hal" "epub" "../third_party/qrcodegen"
    PRIV_REQUIRES esp_driver_gpio esp_driver_i2c esp_driver_i2s esp_driver_ledc esp_driver_spi esp_driver_sdspi
                  esp_adc esp_app_format esp_timer esp_rom fatfs sdmmc
                  esp_wifi esp_netif esp_event lwip pthread)
set_source_files_properties("web/page.S" PROPERTIES COMPILE_OPTIONS "-Wa,-I${CMAKE_CURRENT_SOURCE_DIR}/web"
                                       OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/page.html.gz")
# Text is cut to fit its buffer on purpose all over the interface.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wno-format-truncation)
