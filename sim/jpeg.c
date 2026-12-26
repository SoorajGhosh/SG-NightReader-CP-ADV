// Stands in for the ESP32's ROM JPEG decoder.
#include "epub_raster.h"
#include <stdio.h>
#include <stdlib.h>
#include <jpeglib.h>
pjpg_status epub_baseline_reduced(pjpg_read_fn read, void *source, const pjpg_crop *crop, unsigned shift,
                                  pjpg_tile_fn tile, void *output, pjpg_info *info, unsigned *decoded) {
    static uint8_t data[4 << 20];
    size_t n = read(source, data, sizeof(data));
    struct jpeg_decompress_struct d; struct jpeg_error_mgr e; d.err = jpeg_std_error(&e);
    jpeg_create_decompress(&d); jpeg_mem_src(&d, data, n); jpeg_read_header(&d, TRUE);
    if (d.num_components == 1) { jpeg_destroy_decompress(&d); return PJPG_UNSUPPORTED; }
    d.scale_num = 1; d.scale_denom = 1 << shift; d.out_color_space = JCS_RGB; jpeg_start_decompress(&d);
    *info = (pjpg_info){d.image_width, d.image_height, d.output_width, d.output_height, n, 0};
    uint8_t *row = malloc(d.output_width * 3);
    while (d.output_scanline < d.output_height) { unsigned y = d.output_scanline; jpeg_read_scanlines(&d, &row, 1); tile(output, 0, y, d.output_width, 1, row); }
    free(row); jpeg_finish_decompress(&d); jpeg_destroy_decompress(&d); return PJPG_OK;
}
pjpg_status epub_baseline_decode(pjpg_read_fn r, void *s, const pjpg_crop *c, pjpg_tile_fn t, void *o, pjpg_info *i, unsigned *d) { return epub_baseline_reduced(r, s, c, 0, t, o, i, d); }
