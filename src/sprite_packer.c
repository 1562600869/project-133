/*
 * sprite_packer.c - Sprite Sheet Packing Tool
 *
 * Reads multiple 32x32 PNG images, arranges them in a 4x4 grid,
 * outputs a BMP sprite sheet and a JSON coordinate mapping file.
 *
 * Usage: ./sprite_packer <output_bmp> <output_json> <input1.png> [input2.png ...]
 *
 * Compile: gcc -o sprite_packer sprite_packer.c -I/opt/homebrew/include -L/opt/homebrew/lib -lpng -lz
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <png.h>

#define SPRITE_W 32
#define SPRITE_H 32
#define GRID_COLS 4
#define GRID_ROWS 4
#define MAX_SPRITES (GRID_COLS * GRID_ROWS)
#define SHEET_W (SPRITE_W * GRID_COLS)
#define SHEET_H (SPRITE_H * GRID_ROWS)

/* RGBA pixel */
typedef struct {
    uint8_t r, g, b, a;
} Pixel;

/* Read a 32x32 PNG file into an RGBA pixel buffer. Returns 0 on success. */
static int read_png(const char *filename, Pixel pixels[SPRITE_H][SPRITE_W]) {
    FILE *fp = fopen(filename, "rb");
    if (!fp) {
        fprintf(stderr, "Error: cannot open '%s'\n", filename);
        return -1;
    }

    uint8_t header[8];
    fread(header, 1, 8, fp);
    if (png_sig_cmp(header, 0, 8)) {
        fprintf(stderr, "Error: '%s' is not a valid PNG file\n", filename);
        fclose(fp);
        return -1;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, NULL, NULL, NULL);
    if (!png) { fclose(fp); return -1; }

    png_infop info = png_create_info_struct(png);
    if (!info) { png_destroy_read_struct(&png, NULL, NULL); fclose(fp); return -1; }

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return -1;
    }

    png_init_io(png, fp);
    png_set_sig_bytes(png, 8);
    png_read_info(png, info);

    int width = png_get_image_width(png, info);
    int height = png_get_image_height(png, info);
    png_byte color_type = png_get_color_type(png, info);
    png_byte bit_depth = png_get_bit_depth(png, info);

    if (width != SPRITE_W || height != SPRITE_H) {
        fprintf(stderr, "Error: '%s' is %dx%d, expected %dx%d\n",
                filename, width, height, SPRITE_W, SPRITE_H);
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return -1;
    }

    /* Convert to 8-bit RGBA regardless of source format */
    if (bit_depth == 16)
        png_set_strip_16(png);
    if (color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_palette_to_rgb(png);
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8)
        png_set_expand_gray_1_2_4_to_8(png);
    if (png_get_valid(png, info, PNG_INFO_tRNS))
        png_set_tRNS_to_alpha(png);
    if (color_type == PNG_COLOR_TYPE_RGB ||
        color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_PALETTE)
        png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    if (color_type == PNG_COLOR_TYPE_GRAY ||
        color_type == PNG_COLOR_TYPE_GRAY_ALPHA)
        png_set_gray_to_rgb(png);

    png_read_update_info(png, info);

    png_bytep rows[SPRITE_H];
    for (int y = 0; y < SPRITE_H; y++)
        rows[y] = (png_bytep)&pixels[y][0];

    png_read_image(png, rows);
    png_read_end(png, NULL);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return 0;
}

/* Write the sprite sheet as a 24-bit BMP file (alpha composited over white). */
static int write_bmp(const char *filename, Pixel sheet[SHEET_H][SHEET_W]) {
    int row_bytes = SHEET_W * 3;
    int padding = (4 - (row_bytes % 4)) % 4;
    int row_stride = row_bytes + padding;
    int pixel_data_size = row_stride * SHEET_H;
    int file_size = 54 + pixel_data_size;

    FILE *fp = fopen(filename, "wb");
    if (!fp) {
        fprintf(stderr, "Error: cannot create '%s'\n", filename);
        return -1;
    }

    /* BMP File Header (14 bytes) */
    uint8_t bmp_header[14] = {0};
    bmp_header[0] = 'B';
    bmp_header[1] = 'M';
    bmp_header[2] = (uint8_t)(file_size);
    bmp_header[3] = (uint8_t)(file_size >> 8);
    bmp_header[4] = (uint8_t)(file_size >> 16);
    bmp_header[5] = (uint8_t)(file_size >> 24);
    bmp_header[10] = 54; /* offset to pixel data */

    /* DIB Header - BITMAPINFOHEADER (40 bytes) */
    uint8_t dib_header[40] = {0};
    dib_header[0] = 40; /* header size */
    dib_header[4] = (uint8_t)(SHEET_W);
    dib_header[5] = (uint8_t)(SHEET_W >> 8);
    dib_header[6] = (uint8_t)(SHEET_W >> 16);
    dib_header[7] = (uint8_t)(SHEET_W >> 24);
    dib_header[8] = (uint8_t)(SHEET_H);
    dib_header[9] = (uint8_t)(SHEET_H >> 8);
    dib_header[10] = (uint8_t)(SHEET_H >> 16);
    dib_header[11] = (uint8_t)(SHEET_H >> 24);
    dib_header[12] = 1;  /* planes */
    dib_header[14] = 24; /* bits per pixel */

    fwrite(bmp_header, 1, 14, fp);
    fwrite(dib_header, 1, 40, fp);

    /* BMP stores rows bottom-to-top */
    uint8_t pad_bytes[3] = {0};
    for (int y = SHEET_H - 1; y >= 0; y--) {
        for (int x = 0; x < SHEET_W; x++) {
            Pixel p = sheet[y][x];
            /* Alpha-composite over white background */
            uint8_t a = p.a;
            uint8_t bgr[3];
            bgr[0] = (uint8_t)((p.b * a + 255 * (255 - a)) / 255); /* B */
            bgr[1] = (uint8_t)((p.g * a + 255 * (255 - a)) / 255); /* G */
            bgr[2] = (uint8_t)((p.r * a + 255 * (255 - a)) / 255); /* R */
            fwrite(bgr, 1, 3, fp);
        }
        if (padding > 0)
            fwrite(pad_bytes, 1, padding, fp);
    }

    fclose(fp);
    return 0;
}

/* Write JSON coordinate mapping file. */
static int write_json(const char *filename, const char *filenames[], int count) {
    FILE *fp = fopen(filename, "w");
    if (!fp) {
        fprintf(stderr, "Error: cannot create '%s'\n", filename);
        return -1;
    }

    fprintf(fp, "{\n");
    fprintf(fp, "  \"sprite_width\": %d,\n", SPRITE_W);
    fprintf(fp, "  \"sprite_height\": %d,\n", SPRITE_H);
    fprintf(fp, "  \"sheet_width\": %d,\n", SHEET_W);
    fprintf(fp, "  \"sheet_height\": %d,\n", SHEET_H);
    fprintf(fp, "  \"grid_cols\": %d,\n", GRID_COLS);
    fprintf(fp, "  \"grid_rows\": %d,\n", GRID_ROWS);
    fprintf(fp, "  \"sprites\": [\n");

    for (int i = 0; i < count; i++) {
        int col = i % GRID_COLS;
        int row = i / GRID_COLS;
        int x = col * SPRITE_W;
        int y = row * SPRITE_H;

        /* Extract just the filename from the path */
        const char *base = strrchr(filenames[i], '/');
        base = base ? base + 1 : filenames[i];

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"index\": %d,\n", i);
        fprintf(fp, "      \"name\": \"%s\",\n", base);
        fprintf(fp, "      \"x\": %d,\n", x);
        fprintf(fp, "      \"y\": %d,\n", y);
        fprintf(fp, "      \"width\": %d,\n", SPRITE_W);
        fprintf(fp, "      \"height\": %d\n", SPRITE_H);
        fprintf(fp, "    }%s\n", (i < count - 1) ? "," : "");
    }

    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");

    fclose(fp);
    return 0;
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage: %s <output.bmp> <output.json> <input1.png> [input2.png ...]\n", argv[0]);
        fprintf(stderr, "\nReads 32x32 PNG sprites and packs them into a 4x4 grid BMP sprite sheet.\n");
        fprintf(stderr, "Maximum %d sprites (4x4 grid).\n", MAX_SPRITES);
        return 1;
    }

    const char *output_bmp = argv[1];
    const char *output_json = argv[2];
    int sprite_count = argc - 3;
    const char **sprite_files = (const char **)&argv[3];

    if (sprite_count > MAX_SPRITES) {
        fprintf(stderr, "Warning: only the first %d of %d sprites will be used (4x4 grid limit).\n",
                MAX_SPRITES, sprite_count);
        sprite_count = MAX_SPRITES;
    }

    printf("Packing %d sprite(s) into a %dx%d sprite sheet...\n",
           sprite_count, SHEET_W, SHEET_H);

    /* Allocate sprite sheet (initialized to transparent/white) */
    Pixel (*sheet)[SHEET_W] = calloc(SHEET_H, sizeof(Pixel[SHEET_W]));
    if (!sheet) {
        fprintf(stderr, "Error: memory allocation failed\n");
        return 1;
    }

    /* Initialize to white with full alpha */
    for (int y = 0; y < SHEET_H; y++)
        for (int x = 0; x < SHEET_W; x++) {
            sheet[y][x].r = 255;
            sheet[y][x].g = 255;
            sheet[y][x].b = 255;
            sheet[y][x].a = 255;
        }

    /* Read each sprite and place it in the grid */
    Pixel sprite[SPRITE_H][SPRITE_W];
    for (int i = 0; i < sprite_count; i++) {
        printf("  [%2d] Reading %s\n", i, sprite_files[i]);

        if (read_png(sprite_files[i], sprite) != 0) {
            fprintf(stderr, "Failed to read sprite '%s', skipping.\n", sprite_files[i]);
            continue;
        }

        int col = i % GRID_COLS;
        int row = i / GRID_COLS;
        int ox = col * SPRITE_W;
        int oy = row * SPRITE_H;

        for (int y = 0; y < SPRITE_H; y++)
            for (int x = 0; x < SPRITE_W; x++)
                sheet[oy + y][ox + x] = sprite[y][x];
    }

    /* Write BMP output */
    printf("Writing BMP: %s\n", output_bmp);
    if (write_bmp(output_bmp, sheet) != 0) {
        free(sheet);
        return 1;
    }

    /* Write JSON output */
    printf("Writing JSON: %s\n", output_json);
    if (write_json(output_json, sprite_files, sprite_count) != 0) {
        free(sheet);
        return 1;
    }

    free(sheet);
    printf("Done! Packed %d sprites into %s with mapping in %s\n",
           sprite_count, output_bmp, output_json);
    return 0;
}
