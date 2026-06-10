/*
 * sprite_packer.c - 精灵图打包工具
 *
 * 读取多个 32x32 PNG 图片，按 4x4 网格排列合并成一张大图，
 * 输出 BMP 格式的精灵表和对应的坐标映射 JSON 文件。
 *
 * 用法: ./sprite_packer -o output.bmp input1.png input2.png ...
 *
 * 依赖: libpng, zlib
 * 编译: gcc -o sprite_packer src/sprite_packer.c -lpng -lz -lm
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <png.h>

/* ── 常量 ──────────────────────────────────────── */
#define SPRITE_W      32
#define SPRITE_H      32
#define GRID_COLS      4
#define GRID_ROWS      4
#define MAX_SPRITES   (GRID_COLS * GRID_ROWS)   /* 16 */
#define SHEET_W       (SPRITE_W * GRID_COLS)    /* 128 */
#define SHEET_H       (SPRITE_H * GRID_ROWS)    /* 128 */

/* ── 数据结构 ──────────────────────────────────── */
typedef struct {
    uint8_t r, g, b, a;
} Pixel;

typedef struct {
    char filename[512];
    int  grid_x;     /* 列号 0..3 */
    int  grid_y;     /* 行号 0..3 */
} SpriteEntry;

/* ── 全局精灵表缓冲区 (RGBA) ───────────────────── */
static Pixel sheet[SHEET_H][SHEET_W];

/* ── 读取单个 32x32 PNG ───────────────────────── */
static int read_png(const char *path, Pixel *out)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "错误: 无法打开文件 %s\n", path);
        return -1;
    }

    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING,
                                             NULL, NULL, NULL);
    if (!png) { fclose(fp); return -1; }

    png_infop info = png_create_info_struct(png);
    if (!info) {
        png_destroy_read_struct(&png, NULL, NULL);
        fclose(fp);
        return -1;
    }

    if (setjmp(png_jmpbuf(png))) {
        png_destroy_read_struct(&png, &info, NULL);
        fclose(fp);
        return -1;
    }

    png_init_io(png, fp);
    png_read_info(png, info);

    int w = (int)png_get_image_width(png, info);
    int h = (int)png_get_image_height(png, info);

    if (w != SPRITE_W || h != SPRITE_H) {
        fprintf(stderr, "警告: %s 尺寸 %dx%d，将缩放至 %dx%d\n",
                path, w, h, SPRITE_W, SPRITE_H);
    }

    png_byte color_type = png_get_color_type(png, info);
    png_byte bit_depth  = png_get_bit_depth(png, info);

    /* 统一转换为 RGBA 8-bit */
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

    /* 读取像素 */
    png_bytep *row_ptrs = malloc(sizeof(png_bytep) * h);
    png_byte *raw = malloc(w * h * 4);
    for (int y = 0; y < h; y++)
        row_ptrs[y] = raw + y * w * 4;

    png_read_image(png, row_ptrs);

    /* 如果尺寸不匹配，做最近邻缩放 */
    if (w == SPRITE_W && h == SPRITE_H) {
        for (int i = 0; i < SPRITE_W * SPRITE_H; i++) {
            out[i].r = raw[i * 4 + 0];
            out[i].g = raw[i * 4 + 1];
            out[i].b = raw[i * 4 + 2];
            out[i].a = raw[i * 4 + 3];
        }
    } else {
        for (int sy = 0; sy < SPRITE_H; sy++) {
            for (int sx = 0; sx < SPRITE_W; sx++) {
                int src_x = sx * w / SPRITE_W;
                int src_y = sy * h / SPRITE_H;
                int src_i = (src_y * w + src_x) * 4;
                int dst_i = sy * SPRITE_W + sx;
                out[dst_i].r = raw[src_i + 0];
                out[dst_i].g = raw[src_i + 1];
                out[dst_i].b = raw[src_i + 2];
                out[dst_i].a = raw[src_i + 3];
            }
        }
    }

    free(raw);
    free(row_ptrs);
    png_destroy_read_struct(&png, &info, NULL);
    fclose(fp);
    return 0;
}

/* ── 将精灵贴到 sheet 上 ──────────────────────── */
static void blit_sprite(const Pixel *sprite, int gx, int gy)
{
    int ox = gx * SPRITE_W;
    int oy = gy * SPRITE_H;
    for (int y = 0; y < SPRITE_H; y++) {
        for (int x = 0; x < SPRITE_W; x++) {
            const Pixel *src = &sprite[y * SPRITE_W + x];
            Pixel *dst = &sheet[oy + y][ox + x];

            /* Alpha 混合 */
            if (src->a == 255) {
                *dst = *src;
            } else if (src->a > 0) {
                uint16_t sa = src->a;
                uint16_t da = 255 - sa;
                dst->r = (uint8_t)((src->r * sa + dst->r * da) / 255);
                dst->g = (uint8_t)((src->g * sa + dst->g * da) / 255);
                dst->b = (uint8_t)((src->b * sa + dst->b * da) / 255);
                dst->a = 255;
            }
        }
    }
}

/* ── 写入 BMP (24-bit BGRA + Alpha 通道 → 32-bit) ── */
static int write_bmp(const char *path)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        fprintf(stderr, "错误: 无法创建 BMP 文件 %s\n", path);
        return -1;
    }

    int row_bytes = SHEET_W * 4;  /* 32-bit BGRA */
    int pixel_offset = 54;
    int file_size = pixel_offset + row_bytes * SHEET_H;

    /* BMP 文件头 (14 bytes) */
    uint8_t file_header[14] = {0};
    file_header[0] = 'B';
    file_header[1] = 'M';
    *(uint32_t *)&file_header[2]  = (uint32_t)file_size;
    *(uint32_t *)&file_header[10] = (uint32_t)pixel_offset;

    /* DIB 头 (BITMAPINFOHEADER, 40 bytes) */
    uint8_t dib_header[40] = {0};
    *(uint32_t *)&dib_header[0]  = 40;
    *(int32_t  *)&dib_header[4]  = SHEET_W;
    *(int32_t  *)&dib_header[8]  = SHEET_H;   /* 正值 = 自底向上 */
    *(uint16_t *)&dib_header[12] = 1;          /* planes */
    *(uint16_t *)&dib_header[14] = 32;         /* bits per pixel */
    *(uint32_t *)&dib_header[16] = 0;          /* 无压缩 */
    *(uint32_t *)&dib_header[20] = (uint32_t)(row_bytes * SHEET_H);
    *(int32_t  *)&dib_header[24] = 2835;       /* 72 DPI */
    *(int32_t  *)&dib_header[28] = 2835;

    fwrite(file_header, 1, 14, fp);
    fwrite(dib_header,  1, 40, fp);

    /* BMP 自底向上存储 */
    uint8_t *row_buf = malloc(row_bytes);
    for (int y = SHEET_H - 1; y >= 0; y--) {
        for (int x = 0; x < SHEET_W; x++) {
            row_buf[x * 4 + 0] = sheet[y][x].b;  /* B */
            row_buf[x * 4 + 1] = sheet[y][x].g;  /* G */
            row_buf[x * 4 + 2] = sheet[y][x].r;  /* R */
            row_buf[x * 4 + 3] = sheet[y][x].a;  /* A */
        }
        fwrite(row_buf, 1, row_bytes, fp);
    }

    free(row_buf);
    fclose(fp);
    return 0;
}

/* ── 写入 JSON 映射文件 ────────────────────────── */
static int write_json(const char *path, const SpriteEntry *entries, int count)
{
    FILE *fp = fopen(path, "w");
    if (!fp) {
        fprintf(stderr, "错误: 无法创建 JSON 文件 %s\n", path);
        return -1;
    }

    fprintf(fp, "{\n");
    fprintf(fp, "  \"spritesheet\": {\n");
    fprintf(fp, "    \"width\": %d,\n", SHEET_W);
    fprintf(fp, "    \"height\": %d,\n", SHEET_H);
    fprintf(fp, "    \"sprite_width\": %d,\n", SPRITE_W);
    fprintf(fp, "    \"sprite_height\": %d,\n", SPRITE_H);
    fprintf(fp, "    \"grid_cols\": %d,\n", GRID_COLS);
    fprintf(fp, "    \"grid_rows\": %d\n", GRID_ROWS);
    fprintf(fp, "  },\n");
    fprintf(fp, "  \"sprites\": [\n");

    for (int i = 0; i < count; i++) {
        const SpriteEntry *e = &entries[i];
        int px = e->grid_x * SPRITE_W;
        int py = e->grid_y * SPRITE_H;

        fprintf(fp, "    {\n");
        fprintf(fp, "      \"name\": \"%s\",\n", e->filename);
        fprintf(fp, "      \"x\": %d,\n", px);
        fprintf(fp, "      \"y\": %d,\n", py);
        fprintf(fp, "      \"width\": %d,\n", SPRITE_W);
        fprintf(fp, "      \"height\": %d\n", SPRITE_H);
        fprintf(fp, "    }%s\n", (i < count - 1) ? "," : "");
    }

    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");

    fclose(fp);
    return 0;
}

/* ── 从路径中提取文件名 ────────────────────────── */
static const char *basename_of(const char *path)
{
    const char *p = strrchr(path, '/');
    if (p) return p + 1;
#ifdef _WIN32
    p = strrchr(path, '\\');
    if (p) return p + 1;
#endif
    return path;
}

/* ── 打印使用帮助 ──────────────────────────────── */
static void usage(const char *prog)
{
    fprintf(stderr,
        "精灵图打包工具 v1.0\n"
        "\n"
        "用法: %s [选项] <input1.png> [input2.png ...]\n"
        "\n"
        "选项:\n"
        "  -o <file>   输出 BMP 文件名 (默认: spritesheet.bmp)\n"
        "  -j <file>   输出 JSON 文件名 (默认: spritesheet.json)\n"
        "  -h          显示帮助信息\n"
        "\n"
        "说明:\n"
        "  读取多个 32x32 像素的 PNG 图片，按 4x4 网格排列\n"
        "  合并成一张 128x128 的 BMP 精灵表，并输出坐标映射 JSON。\n"
        "  最多支持 %d 个精灵。\n"
        "\n"
        "示例:\n"
        "  %s -o hero.bmp walk1.png walk2.png walk3.png walk4.png\n",
        prog, MAX_SPRITES, prog);
}

/* ── main ──────────────────────────────────────── */
int main(int argc, char *argv[])
{
    const char *out_bmp  = "spritesheet.bmp";
    const char *out_json = "spritesheet.json";
    const char *inputs[MAX_SPRITES];
    int input_count = 0;

    /* 解析参数 */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            out_bmp = argv[++i];
            /* 自动推导 JSON 文件名 */
            static char json_buf[512];
            const char *dot = strrchr(out_bmp, '.');
            if (dot) {
                size_t base_len = (size_t)(dot - out_bmp);
                if (base_len < sizeof(json_buf) - 6) {
                    memcpy(json_buf, out_bmp, base_len);
                    strcpy(json_buf + base_len, ".json");
                    out_json = json_buf;
                }
            }
        } else if (strcmp(argv[i], "-j") == 0 && i + 1 < argc) {
            out_json = argv[++i];
        } else if (argv[i][0] != '-') {
            if (input_count >= MAX_SPRITES) {
                fprintf(stderr, "警告: 已达最大精灵数 %d，忽略 %s\n",
                        MAX_SPRITES, argv[i]);
                continue;
            }
            inputs[input_count++] = argv[i];
        } else {
            fprintf(stderr, "未知选项: %s\n", argv[i]);
            usage(argv[0]);
            return 1;
        }
    }

    if (input_count == 0) {
        fprintf(stderr, "错误: 未指定输入文件\n\n");
        usage(argv[0]);
        return 1;
    }

    printf("精灵图打包工具\n");
    printf("输入文件: %d 个\n", input_count);
    printf("输出 BMP:  %s\n", out_bmp);
    printf("输出 JSON: %s\n", out_json);
    printf("\n");

    /* 初始化 sheet 为透明 */
    memset(sheet, 0, sizeof(sheet));

    SpriteEntry entries[MAX_SPRITES];
    Pixel sprite_buf[SPRITE_W * SPRITE_H];
    int success_count = 0;

    for (int i = 0; i < input_count; i++) {
        printf("[%d/%d] 读取 %s ... ", i + 1, input_count, inputs[i]);

        if (read_png(inputs[i], sprite_buf) != 0) {
            printf("失败!\n");
            continue;
        }

        int gx = i % GRID_COLS;
        int gy = i / GRID_COLS;

        blit_sprite(sprite_buf, gx, gy);

        strncpy(entries[success_count].filename,
                basename_of(inputs[i]),
                sizeof(entries[success_count].filename) - 1);
        entries[success_count].filename[sizeof(entries[success_count].filename) - 1] = '\0';
        entries[success_count].grid_x = gx;
        entries[success_count].grid_y = gy;
        success_count++;

        printf("OK (位置: %d,%d)\n", gx, gy);
    }

    if (success_count == 0) {
        fprintf(stderr, "\n错误: 没有成功读取任何图片\n");
        return 1;
    }

    /* 写入 BMP */
    printf("\n写入精灵表 %s (%dx%d) ... ", out_bmp, SHEET_W, SHEET_H);
    if (write_bmp(out_bmp) != 0) {
        printf("失败!\n");
        return 1;
    }
    printf("OK\n");

    /* 写入 JSON */
    printf("写入映射文件 %s ... ", out_json);
    if (write_json(out_json, entries, success_count) != 0) {
        printf("失败!\n");
        return 1;
    }
    printf("OK\n");

    printf("\n完成! 共打包 %d 个精灵\n", success_count);
    return 0;
}
