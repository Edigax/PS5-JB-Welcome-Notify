#pragma once

/**
 * Decode a PlayStation DDS avatar (uncompressed 32-bit or DXT1/DXT3/DXT5)
 * at dds_path and write a standard RGBA PNG image to png_path.
 * Returns 0 on success, non-zero on error.
 */
int dds_convert_file_to_png(const char *dds_path, const char *png_path);
