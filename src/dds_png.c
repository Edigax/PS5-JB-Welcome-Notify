/*
 * Lightweight pure-C DDS (BGRA/RGBA, DXT1/BC1, DXT3/BC2, DXT5/BC3) to PNG
 * converter with zero external library dependencies.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dds_png.h"

#define DDS_MAGIC 0x20534444U /* "DDS " */
#define FOURCC_DXT1 0x31545844U
#define FOURCC_DXT3 0x33545844U
#define FOURCC_DXT5 0x35545844U
#define FOURCC_DX10 0x30315844U

#define DDPF_FOURCC 0x00000004U
#define DDPF_RGB    0x00000040U

#define MAX_DIM 1024U
#define MAX_DDS_BYTES (8U * 1024U * 1024U)

static uint32_t read_le32(const uint8_t *p) {
    return ((uint32_t)p[0]) | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t read_le16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static void write_be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)((v >> 24) & 0xff);
    p[1] = (uint8_t)((v >> 16) & 0xff);
    p[2] = (uint8_t)((v >> 8) & 0xff);
    p[3] = (uint8_t)(v & 0xff);
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t len) {
    crc ^= 0xffffffffU;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1U);
            crc = (crc >> 1) ^ (0xedb88320U & mask);
        }
    }
    return crc ^ 0xffffffffU;
}

static uint8_t extract_masked_channel(uint32_t pixel, uint32_t mask, uint8_t fallback) {
    if (mask == 0) {
        return fallback;
    }
    unsigned shift = 0;
    while (((mask >> shift) & 1U) == 0 && shift < 32) {
        shift++;
    }
    uint32_t norm_mask = mask >> shift;
    uint32_t val = (pixel & mask) >> shift;
    if (norm_mask == 0) {
        return fallback;
    }
    return (uint8_t)((val * 255U + norm_mask / 2U) / norm_mask);
}

static void rgb565_to_rgb888(uint16_t c, uint8_t *r, uint8_t *g, uint8_t *b) {
    uint32_t r5 = (c >> 11) & 0x1fU;
    uint32_t g6 = (c >> 5) & 0x3fU;
    uint32_t b5 = c & 0x1fU;
    *r = (uint8_t)((r5 << 3) | (r5 >> 2));
    *g = (uint8_t)((g6 << 2) | (g6 >> 4));
    *b = (uint8_t)((b5 << 3) | (b5 >> 2));
}

static void decode_bc_color_block(const uint8_t *blk, int allow_1bit_alpha,
                                  uint8_t colors[4][4], uint32_t *out_idx) {
    uint16_t c0 = read_le16(blk);
    uint16_t c1 = read_le16(blk + 2);
    *out_idx = read_le32(blk + 4);

    rgb565_to_rgb888(c0, &colors[0][0], &colors[0][1], &colors[0][2]);
    rgb565_to_rgb888(c1, &colors[1][0], &colors[1][1], &colors[1][2]);
    colors[0][3] = 255;
    colors[1][3] = 255;

    if (!allow_1bit_alpha || c0 > c1) {
        for (int ch = 0; ch < 3; ch++) {
            colors[2][ch] = (uint8_t)((2 * colors[0][ch] + colors[1][ch]) / 3);
            colors[3][ch] = (uint8_t)((colors[0][ch] + 2 * colors[1][ch]) / 3);
        }
        colors[2][3] = 255;
        colors[3][3] = 255;
    } else {
        for (int ch = 0; ch < 3; ch++) {
            colors[2][ch] = (uint8_t)((colors[0][ch] + colors[1][ch]) / 2);
            colors[3][ch] = 0;
        }
        colors[2][3] = 255;
        colors[3][3] = 0;
    }
}

static void decode_bc3_alpha(const uint8_t *blk, uint8_t out_alpha[16]) {
    uint8_t a0 = blk[0];
    uint8_t a1 = blk[1];
    uint8_t table[8];
    table[0] = a0;
    table[1] = a1;

    if (a0 > a1) {
        for (int i = 1; i <= 6; i++) {
            table[1 + i] = (uint8_t)(((7 - i) * a0 + i * a1) / 7);
        }
    } else {
        for (int i = 1; i <= 4; i++) {
            table[1 + i] = (uint8_t)(((5 - i) * a0 + i * a1) / 5);
        }
        table[6] = 0;
        table[7] = 255;
    }

    uint64_t bits = 0;
    for (int i = 0; i < 6; i++) {
        bits |= ((uint64_t)blk[2 + i]) << (8 * i);
    }
    for (int p = 0; p < 16; p++) {
        out_alpha[p] = table[(bits >> (3 * p)) & 7U];
    }
}

static int decode_dxt(const uint8_t *src, size_t src_len, uint32_t w, uint32_t h,
                      int mode, uint8_t *rgba) {
    /* mode: 1 = DXT1, 3 = DXT3, 5 = DXT5 */
    size_t block_bytes = (mode == 1) ? 8U : 16U;
    uint32_t bw = (w + 3U) / 4U;
    uint32_t bh = (h + 3U) / 4U;
    size_t needed = (size_t)bw * (size_t)bh * block_bytes;
    if (src_len < needed) {
        return -1;
    }

    for (uint32_t by = 0; by < bh; by++) {
        for (uint32_t bx = 0; bx < bw; bx++) {
            const uint8_t *blk = src + ((size_t)by * bw + bx) * block_bytes;
            const uint8_t *color_blk = (mode == 1) ? blk : (blk + 8);
            uint8_t colors[4][4];
            uint8_t dxt5_alpha[16];
            uint32_t c_idx = 0;

            decode_bc_color_block(color_blk, mode == 1, colors, &c_idx);
            if (mode == 5) {
                decode_bc3_alpha(blk, dxt5_alpha);
            }

            for (uint32_t py = 0; py < 4; py++) {
                uint32_t y = by * 4 + py;
                if (y >= h) continue;
                for (uint32_t px = 0; px < 4; px++) {
                    uint32_t x = bx * 4 + px;
                    if (x >= w) continue;

                    uint32_t p = py * 4 + px;
                    uint32_t ci = (c_idx >> (2 * p)) & 3U;
                    uint8_t *dst = rgba + ((size_t)y * w + x) * 4U;
                    dst[0] = colors[ci][0];
                    dst[1] = colors[ci][1];
                    dst[2] = colors[ci][2];

                    if (mode == 1) {
                        dst[3] = colors[ci][3];
                    } else if (mode == 3) {
                        uint8_t nib = (blk[p / 2] >> (4 * (p & 1U))) & 0x0fU;
                        dst[3] = (uint8_t)(nib * 17U);
                    } else {
                        dst[3] = dxt5_alpha[p];
                    }
                }
            }
        }
    }
    return 0;
}

static int decode_uncompressed_32(const uint8_t *src, size_t src_len,
                                  uint32_t w, uint32_t h,
                                  uint32_t r_mask, uint32_t g_mask,
                                  uint32_t b_mask, uint32_t a_mask,
                                  uint8_t *rgba) {
    size_t pixels = (size_t)w * (size_t)h;
    if (src_len < pixels * 4U) {
        return -1;
    }
    for (size_t i = 0; i < pixels; i++) {
        uint32_t px = read_le32(src + i * 4U);
        rgba[i * 4U + 0] = extract_masked_channel(px, r_mask, 0);
        rgba[i * 4U + 1] = extract_masked_channel(px, g_mask, 0);
        rgba[i * 4U + 2] = extract_masked_channel(px, b_mask, 0);
        rgba[i * 4U + 3] = extract_masked_channel(px, a_mask, 255);
    }
    return 0;
}

static int write_png_chunk(FILE *fp, const char tag[4], const uint8_t *data, uint32_t len) {
    uint8_t len_be[4];
    uint8_t crc_be[4];
    uint32_t crc = crc32_update(0, (const uint8_t *)tag, 4);
    if (len > 0) {
        crc = crc32_update(crc, data, len);
    }
    write_be32(len_be, len);
    write_be32(crc_be, crc);

    if (fwrite(len_be, 1, 4, fp) != 4 ||
        fwrite(tag, 1, 4, fp) != 4 ||
        (len > 0 && fwrite(data, 1, len, fp) != len) ||
        fwrite(crc_be, 1, 4, fp) != 4) {
        return -1;
    }
    return 0;
}

static int write_rgba_png(const char *path, uint32_t w, uint32_t h, const uint8_t *rgba) {
    static const uint8_t png_sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    size_t row_bytes = 1U + (size_t)w * 4U;
    size_t raw_size = row_bytes * (size_t)h;
    size_t max_blocks = (raw_size + 65534U) / 65535U;
    if (max_blocks == 0) max_blocks = 1;
    size_t zlib_size = 2U + raw_size + max_blocks * 5U + 4U;

    uint8_t *zlib_buf = (uint8_t *)malloc(zlib_size);
    uint8_t *raw = (uint8_t *)malloc(raw_size);
    if (!zlib_buf || !raw) {
        free(zlib_buf);
        free(raw);
        return -1;
    }

    for (uint32_t y = 0; y < h; y++) {
        uint8_t *dst_row = raw + (size_t)y * row_bytes;
        dst_row[0] = 0; /* filter type 0 (None) */
        memcpy(dst_row + 1, rgba + (size_t)y * w * 4U, (size_t)w * 4U);
    }

    /* Adler-32 over raw scanlines */
    uint32_t s1 = 1U;
    uint32_t s2 = 0U;
    for (size_t i = 0; i < raw_size; i++) {
        s1 = (s1 + raw[i]) % 65521U;
        s2 = (s2 + s1) % 65521U;
    }
    uint32_t adler = (s2 << 16) | s1;

    size_t zi = 0;
    zlib_buf[zi++] = 0x78;
    zlib_buf[zi++] = 0x01;

    size_t pos = 0;
    while (pos < raw_size) {
        size_t chunk = raw_size - pos;
        if (chunk > 65535U) chunk = 65535U;
        uint8_t final = (pos + chunk >= raw_size) ? 1 : 0;
        uint16_t clen = (uint16_t)chunk;
        uint16_t nlen = (uint16_t)~clen;
        zlib_buf[zi++] = final;
        zlib_buf[zi++] = (uint8_t)(clen & 0xff);
        zlib_buf[zi++] = (uint8_t)(clen >> 8);
        zlib_buf[zi++] = (uint8_t)(nlen & 0xff);
        zlib_buf[zi++] = (uint8_t)(nlen >> 8);
        memcpy(zlib_buf + zi, raw + pos, chunk);
        zi += chunk;
        pos += chunk;
    }
    write_be32(zlib_buf + zi, adler);
    zi += 4;
    free(raw);

    FILE *fp = fopen(path, "wb");
    if (!fp) {
        free(zlib_buf);
        return -1;
    }

    uint8_t ihdr[13];
    write_be32(ihdr + 0, w);
    write_be32(ihdr + 4, h);
    ihdr[8] = 8;  /* bit depth */
    ihdr[9] = 6;  /* RGBA */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* standard filter */
    ihdr[12] = 0; /* non-interlaced */

    int rc = 0;
    if (fwrite(png_sig, 1, 8, fp) != 8 ||
        write_png_chunk(fp, "IHDR", ihdr, sizeof(ihdr)) != 0 ||
        write_png_chunk(fp, "IDAT", zlib_buf, (uint32_t)zi) != 0 ||
        write_png_chunk(fp, "IEND", NULL, 0) != 0) {
        rc = -1;
    }

    fclose(fp);
    free(zlib_buf);
    return rc;
}

int dds_convert_file_to_png(const char *dds_path, const char *png_path) {
    FILE *fp = fopen(dds_path, "rb");
    if (!fp) {
        return -1;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return -1;
    }
    long fsize = ftell(fp);
    if (fsize < 128 || (unsigned long)fsize > MAX_DDS_BYTES || fseek(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return -1;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)fsize);
    if (!buf) {
        fclose(fp);
        return -1;
    }
    if (fread(buf, 1, (size_t)fsize, fp) != (size_t)fsize) {
        free(buf);
        fclose(fp);
        return -1;
    }
    fclose(fp);

    if (read_le32(buf) != DDS_MAGIC || read_le32(buf + 4) != 124U) {
        free(buf);
        return -1;
    }

    uint32_t h = read_le32(buf + 12);
    uint32_t w = read_le32(buf + 16);
    if (w == 0 || h == 0 || w > MAX_DIM || h > MAX_DIM) {
        free(buf);
        return -1;
    }

    const uint8_t *ddspf = buf + 76;
    uint32_t pf_flags = read_le32(ddspf + 4);
    uint32_t fourcc = read_le32(ddspf + 8);
    uint32_t rgb_bits = read_le32(ddspf + 12);
    uint32_t r_mask = read_le32(ddspf + 16);
    uint32_t g_mask = read_le32(ddspf + 20);
    uint32_t b_mask = read_le32(ddspf + 24);
    uint32_t a_mask = read_le32(ddspf + 28);

    size_t data_off = 128U;
    uint32_t dxgi = 0;
    if ((pf_flags & DDPF_FOURCC) && fourcc == FOURCC_DX10) {
        if ((size_t)fsize < 148U) {
            free(buf);
            return -1;
        }
        dxgi = read_le32(buf + 128);
        data_off = 148U;
    }

    const uint8_t *pix = buf + data_off;
    size_t pix_len = (size_t)fsize - data_off;
    uint8_t *rgba = (uint8_t *)calloc((size_t)w * (size_t)h, 4U);
    if (!rgba) {
        free(buf);
        return -1;
    }

    int dec_rc = -1;
    if ((pf_flags & DDPF_FOURCC) && fourcc != FOURCC_DX10) {
        if (fourcc == FOURCC_DXT1) dec_rc = decode_dxt(pix, pix_len, w, h, 1, rgba);
        else if (fourcc == FOURCC_DXT3) dec_rc = decode_dxt(pix, pix_len, w, h, 3, rgba);
        else if (fourcc == FOURCC_DXT5) dec_rc = decode_dxt(pix, pix_len, w, h, 5, rgba);
    } else if (dxgi != 0) {
        if (dxgi == 70 || dxgi == 71 || dxgi == 72) dec_rc = decode_dxt(pix, pix_len, w, h, 1, rgba);
        else if (dxgi == 73 || dxgi == 74 || dxgi == 75) dec_rc = decode_dxt(pix, pix_len, w, h, 3, rgba);
        else if (dxgi == 76 || dxgi == 77 || dxgi == 78) dec_rc = decode_dxt(pix, pix_len, w, h, 5, rgba);
        else if (dxgi == 28 || dxgi == 29) dec_rc = decode_uncompressed_32(pix, pix_len, w, h, 0x000000ffU, 0x0000ff00U, 0x00ff0000U, 0xff000000U, rgba);
        else if (dxgi == 87 || dxgi == 88 || dxgi == 90 || dxgi == 91) dec_rc = decode_uncompressed_32(pix, pix_len, w, h, 0x00ff0000U, 0x0000ff00U, 0x000000ffU, (dxgi == 87 || dxgi == 91) ? 0xff000000U : 0U, rgba);
    } else if ((pf_flags & DDPF_RGB) && rgb_bits == 32U) {
        dec_rc = decode_uncompressed_32(pix, pix_len, w, h, r_mask, g_mask, b_mask, a_mask, rgba);
    }

    free(buf);
    if (dec_rc == 0) {
        dec_rc = write_rgba_png(png_path, w, h, rgba);
    }
    free(rgba);
    return dec_rc;
}
