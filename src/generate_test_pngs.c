/*
 * generate_test_pngs.c - Generate test 32x32 PNG sprites for testing
 *
 * Creates 16 simple colored PNG files to test the sprite packer.
 *
 * Compile: gcc -o generate_test_pngs generate_test_pngs.c -I/opt/homebrew/include -L/opt/homebrew/lib -lpng -lz
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <png.h>

#define SIZE 32

static int write_test_png(const char *filename, uint8_t r, uint8_t g, uint8_t b, int pattern) {
    FILE *fp = fopen(filename, "wb");
    if (!fp) return -1;

    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    png_infop info = png_create_info_struct(png);

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_write_struct(&png, &info);
        fclose(fp);
        return -1;
    }

    png_init_io(png, fp);
    png_set_IHDR(png, info, SIZE, SIZE, 8, PNG_COLOR_TYPE_RGBA,
                 PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                 PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);

    uint8_t row[SIZE * 4];
    for (int y = 0; y < SIZE; y++) {
        for (int x = 0; x < SIZE; x++) {
            int idx = x * 4;
            int draw = 0;
            switch (pattern) {
                case 0: /* solid fill */
                    draw = 1;
                    break;
                case 1: /* checkerboard */
                    draw = ((x / 4) + (y / 4)) % 2 == 0;
                    break;
                case 2: /* diagonal stripes */
                    draw = ((x + y) / 4) % 2 == 0;
                    break;
                case 3: /* border */
                    draw = (x < 2 || x >= SIZE - 2 || y < 2 || y >= SIZE - 2);
                    break;
                case 4: /* circle */
                    {
                        int cx = x - SIZE/2, cy = y - SIZE/2;
                        draw = (cx*cx + cy*cy) < (SIZE/2 - 2) * (SIZE/2 - 2);
                    }
                    break;
                default: /* cross */
                    draw = (abs(x - SIZE/2) < 4 || abs(y - SIZE/2) < 4);
                    break;
            }
            if (draw) {
                row[idx]   = r;
                row[idx+1] = g;
                row[idx+2] = b;
                row[idx+3] = 255;
            } else {
                row[idx]   = 240;
                row[idx+1] = 240;
                row[idx+2] = 240;
                row[idx+3] = 255;
            }
        }
        png_bytep rp = row;
        png_write_rows(png, &rp, 1);
    }

    png_write_end(png, NULL);
    png_destroy_write_struct(&png, &info);
    fclose(fp);
    return 0;
}

int main(void) {
    struct { uint8_t r, g, b; int pattern; const char *name; } sprites[16] = {
        {255,   0,   0, 0, "test_00_red.png"},
        {  0, 255,   0, 0, "test_01_green.png"},
        {  0,   0, 255, 0, "test_02_blue.png"},
        {255, 255,   0, 0, "test_03_yellow.png"},
        {255,   0, 255, 1, "test_04_magenta.png"},
        {  0, 255, 255, 1, "test_05_cyan.png"},
        {255, 128,   0, 1, "test_06_orange.png"},
        {128,   0, 255, 1, "test_07_purple.png"},
        {255,   0,   0, 2, "test_08_red_diag.png"},
        {  0, 200,   0, 2, "test_09_green_diag.png"},
        {  0,   0, 200, 2, "test_10_blue_diag.png"},
        {200, 200,   0, 2, "test_11_yellow_diag.png"},
        {255,   0,   0, 3, "test_12_red_border.png"},
        {  0, 255,   0, 4, "test_13_green_circle.png"},
        {  0,   0, 255, 5, "test_14_blue_cross.png"},
        {128, 128, 128, 3, "test_15_gray_border.png"},
    };

    printf("Generating 16 test PNG sprites (32x32)...\n");
    for (int i = 0; i < 16; i++) {
        printf("  Creating %s\n", sprites[i].name);
        if (write_test_png(sprites[i].name, sprites[i].r, sprites[i].g, sprites[i].b, sprites[i].pattern) != 0) {
            fprintf(stderr, "Failed to create %s\n", sprites[i].name);
            return 1;
        }
    }
    printf("Done! Created 16 test PNG files.\n");
    return 0;
}
