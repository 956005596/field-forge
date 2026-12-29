#ifndef FF_PNG_H
#define FF_PNG_H

#include <stdint.h>

// Pure-C PNG encoding/decoding via system zlib
int ff_write_png_rgba(const char* path, const uint8_t* rgba, int w, int h);
int ff_write_png_rgba_fast(const char* path, const uint8_t* rgba, int w, int h);
int ff_write_png_rgb(const char* path, const uint8_t* rgb, int w, int h);
uint8_t* ff_read_png_rgba(const char* path, int* out_w, int* out_h);

// Pure-C 2D RGBA image manipulation
void ff_blit_rgba(uint8_t* dst, int dw, int dh, const uint8_t* src, int sw, int sh, int dx, int dy, int alpha_blend);
uint8_t* ff_resize_rgba_bilinear(const uint8_t* src, int sw, int sh, int dw, int dh);
uint8_t* ff_resize_rgba_nearest(const uint8_t* src, int sw, int sh, int dw, int dh);

void ff_fill_rect(uint8_t* img, int w, int h, int x0, int y0, int x1, int y1, const uint8_t rgba[4], int blend);
void ff_stroke_rect(uint8_t* img, int w, int h, int x0, int y0, int x1, int y1, int thick, const uint8_t rgba[4]);
void ff_draw_line(uint8_t* img, int w, int h, float x0, float y0, float x1, float y1, const uint8_t rgba[4]);
void ff_fill_convex_poly(uint8_t* img, int w, int h, const float* xs, const float* ys, int n, const uint8_t fill[4], const uint8_t edge[4]);

void ff_draw_text(uint8_t* img, int w, int h, int x, int y, const char* text, const uint8_t rgba[4], int scale);
void ff_draw_label(uint8_t* img, int w, int h, int x, int y, const char* text, const uint8_t fg[4], const uint8_t bg[4]);

#endif // FF_PNG_H
