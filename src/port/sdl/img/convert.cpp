#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <zlib.h>

static uint32_t be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8)  | (uint32_t)p[3];
}

static uint8_t paeth(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = abs(p - (int)a), pb = abs(p - (int)b), pc = abs(p - (int)c);
    if (pa <= pb && pa <= pc) return a;
    return (pb <= pc) ? b : c;
}

static int decode_png_rgba(const char *path, uint32_t *out_w, uint32_t *out_h, uint8_t **out_rgba) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;

    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    rewind(f);
    if (sz < 24) { fclose(f); return 0; }

    uint8_t *file = (uint8_t *)malloc((size_t)sz);
    if (!file || fread(file, 1, (size_t)sz, f) != (size_t)sz) {
        free(file); fclose(f); return 0;
    }
    fclose(f);

    static const uint8_t sig[8] = {137,80,78,71,13,10,26,10};
    if (memcmp(file, sig, 8) != 0) { free(file); return 0; }

    size_t pos = 8;
    uint32_t w = 0, h = 0;
    uint8_t bit_depth = 0, color_type = 0, interlace = 0;
    int got_ihdr = 0;
    uint8_t *pal = NULL;
    size_t pal_len = 0;
    uint8_t *idat = NULL;
    size_t idat_len = 0;

    while (pos + 12 <= (size_t)sz) {
        uint32_t len = be32(file + pos);
        const uint8_t *type = file + pos + 4;
        if (pos + 12 + (size_t)len > (size_t)sz) { free(idat); free(file); return 0; }
        const uint8_t *data = file + pos + 8;

        if (memcmp(type, "IHDR", 4) == 0 && len >= 13) {
            w = be32(data); h = be32(data + 4);
            bit_depth = data[8]; color_type = data[9]; interlace = data[12];
            got_ihdr = 1;
        } else if (memcmp(type, "PLTE", 4) == 0) {
            pal = (uint8_t *)data; pal_len = len;
        } else if (memcmp(type, "IDAT", 4) == 0) {
            uint8_t *tmp = (uint8_t *)realloc(idat, idat_len + len);
            if (!tmp) { free(idat); free(file); return 0; }
            idat = tmp;
            memcpy(idat + idat_len, data, len);
            idat_len += len;
        } else if (memcmp(type, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + (size_t)len;
    }

    if (!got_ihdr || interlace != 0 || bit_depth != 8 || w == 0 || h == 0 || !idat) {
        free(idat); free(file); return 0;
    }

    int ch = (color_type == 6) ? 4 : (color_type == 2) ? 3 : (color_type == 3 || color_type == 0) ? 1 : 0;
    if (!ch) { free(idat); free(file); return 0; }

    size_t stride = (size_t)w * (size_t)ch;
    size_t raw_cap = (size_t)h * (stride + 1);
    uint8_t *raw = (uint8_t *)malloc(raw_cap);
    uint8_t *recon = (uint8_t *)malloc((size_t)h * stride);
    uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!raw || !recon || !rgba) {
        free(rgba); free(recon); free(raw); free(idat); free(file); return 0;
    }

    uLongf raw_len = (uLongf)raw_cap;
    if (uncompress(raw, &raw_len, idat, (uLong)idat_len) != Z_OK) {
        free(rgba); free(recon); free(raw); free(idat); free(file); return 0;
    }

    for (uint32_t y = 0; y < h; y++) {
        uint8_t filter = raw[y * (stride + 1)];
        const uint8_t *src = raw + y * (stride + 1) + 1;
        uint8_t *dst = recon + y * stride;
        const uint8_t *prev = (y > 0) ? recon + (y - 1) * stride : NULL;

        for (size_t i = 0; i < stride; i++) {
            uint8_t a = (i >= (size_t)ch) ? dst[i - (size_t)ch] : 0;
            uint8_t b = prev ? prev[i] : 0;
            uint8_t c = (prev && i >= (size_t)ch) ? prev[i - (size_t)ch] : 0;
            uint8_t x = src[i];
            if (filter == 0) dst[i] = x;
            else if (filter == 1) dst[i] = (uint8_t)(x + a);
            else if (filter == 2) dst[i] = (uint8_t)(x + b);
            else if (filter == 3) dst[i] = (uint8_t)(x + ((int)a + (int)b) / 2);
            else if (filter == 4) dst[i] = (uint8_t)(x + paeth(a, b, c));
            else { free(rgba); free(recon); free(raw); free(idat); free(file); return 0; }
        }
    }

    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t *o = rgba + ((size_t)y * w + x) * 4;
            const uint8_t *p = recon + ((size_t)y * w + x) * (size_t)ch;
            if (color_type == 6) { o[0]=p[0]; o[1]=p[1]; o[2]=p[2]; o[3]=p[3]; }
            else if (color_type == 2) { o[0]=p[0]; o[1]=p[1]; o[2]=p[2]; o[3]=255; }
            else if (color_type == 3) {
                uint8_t pi = p[0];
                o[0] = ((size_t)pi*3+2 < pal_len) ? pal[pi*3+0] : 0;
                o[1] = ((size_t)pi*3+2 < pal_len) ? pal[pi*3+1] : 0;
                o[2] = ((size_t)pi*3+2 < pal_len) ? pal[pi*3+2] : 0;
                o[3] = 255;
            } else { o[0]=o[1]=o[2]=p[0]; o[3]=255; }
        }
    }

    free(raw); free(recon); free(idat); free(file);
    *out_w = w; *out_h = h; *out_rgba = rgba;
    return 1;
}

int main(int argc, char **argv) {
    const char *in_png = (argc > 1) ? argv[1] : "frontend_menu.png";
    const char *out_h  = (argc > 2) ? argv[2] : "../frontend_menu.h";

    uint32_t w = 0, h = 0;
    uint8_t *rgba = NULL;
    if (!decode_png_rgba(in_png, &w, &h, &rgba)) {
        fprintf(stderr, "Error decodificando %s\n", in_png);
        return 1;
    }

    const uint32_t DW = 320, DH = 240;
    FILE *out = fopen(out_h, "w");
    if (!out) { perror("fopen"); free(rgba); return 1; }

    fprintf(out, "#ifndef FRONTEND_MENU_H\n#define FRONTEND_MENU_H\n\n");
    fprintf(out, "static unsigned char menu_bmp[%u] = {\n", DW * DH);

    for (uint32_t y = 0; y < DH; y++) {
        uint32_t sy = (y * h) / DH;
        for (uint32_t x = 0; x < DW; x++) {
            uint32_t sx = (x * w) / DW;
            const uint8_t *p = rgba + ((size_t)sy * w + sx) * 4;
            uint8_t idx = (uint8_t)(((p[0] >> 5) << 5) | ((p[1] >> 5) << 2) | (p[2] >> 6));
            size_t i = (size_t)y * DW + x;
            if (i % 16 == 0) fprintf(out, "    ");
            fprintf(out, "0x%02X%s%s", idx, (i + 1 < DW * DH) ? "," : "",
                    ((i + 1) % 16 == 0 || i + 1 == DW * DH) ? "\n" : " ");
        }
    }

    fprintf(out, "};\n\n#endif\n");
    fclose(out);
    free(rgba);
    printf("Listo: %s (%ux%u -> %ux%u)\n", out_h, w, h, DW, DH);
    return 0;
}
