/* shim.c - just enough of aurora_app.h for the PC, so the game can be run
 * headless: the screens are plain arrays, time is one frame per app_loop(),
 * and input comes from a hook the test harness sets. Included by harness.c. */
#include <aurora_app.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

/* The screens in the SDK's own layout: 3 bytes (B, G, R) a pixel, by column,
 * turned: pixel (x, y) is at ((x * 240) + (239 - y)) * 3. */
static uint8_t g_fbmem[2][SCREEN_TOP_WIDTH * SCREEN_HEIGHT * 3];
static uint32_t fb_get(int s, int x, int y) {
  const uint8_t *p = g_fbmem[s] + ((x * SCREEN_HEIGHT) + (SCREEN_HEIGHT - 1 - y)) * 3;
  return ((uint32_t)p[2] << 16) | ((uint32_t)p[1] << 8) | p[0];
}
static void fb_set(int s, int x, int y, uint32_t c) {
  uint8_t *p = g_fbmem[s] + ((x * SCREEN_HEIGHT) + (SCREEN_HEIGHT - 1 - y)) * 3;
  p[0] = (uint8_t)c;
  p[1] = (uint8_t)(c >> 8);
  p[2] = (uint8_t)(c >> 16);
}
uint8_t *gfx_framebuffer(Screen s) { return g_fbmem[s]; }
void gfx_mark(Screen s) { (void)s; }
static uint64_t g_micros;
static int g_frame;
static bool g_quit;
static uint32_t g_keys_down, g_keys_held;
static bool g_touch_down, g_touch_held;
static int g_touch_x, g_touch_y;
static int g_snd_log[64], g_snd_n;

/* The test sets this: called at the top of each app_loop(); false stops. */
static bool (*g_hook)(int frame);

bool app_loop(void) {
  g_micros += 16667;
  g_frame++;
  g_keys_down = g_keys_held = 0;
  g_touch_down = false;
  if (g_hook && !g_hook(g_frame))
    return false;
  return !g_quit;
}
void app_quit(void) { g_quit = true; }
const char *app_dir(void) { return "/tmp/flappybird_host"; }

uint32_t hid_keys_down(void) { return g_keys_down; }
uint32_t hid_keys_held(void) { return g_keys_held; }
bool hid_touch_down(void) { return g_touch_down; }
bool hid_touch_held(void) { return g_touch_held; }
int hid_touch_x(void) { return g_touch_x; }
int hid_touch_y(void) { return g_touch_y; }

uint64_t sys_micros(void) { return g_micros; }

bool snd_available(void) { return true; }
int snd_load(const char *path) {
  FILE *f = fopen(path, "rb");
  if (!f)
    return -1;
  fclose(f);
  return 1;
}
static int g_snd_handle_log;
void snd_play(int sound) {
  g_snd_handle_log = sound;
  if (g_snd_n < 64)
    g_snd_log[g_snd_n++] = sound;
}

bool fs_exists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}
bool fs_mkdir(const char *path) {
  mkdir(path, 0777);
  return true;
}
bool fs_write_file(const char *path, const void *data, size_t size) {
  FILE *f = fopen(path, "wb");
  if (!f)
    return false;
  fwrite(data, 1, size, f);
  fclose(f);
  return true;
}

int gfx_width(Screen s) { return s == SCREEN_BOTTOM ? SCREEN_BOTTOM_WIDTH : SCREEN_TOP_WIDTH; }

void gfx_rect(Screen s, int x, int y, int w, int h, uint32_t color) {
  int sw = gfx_width(s);
  for (int j = y < 0 ? 0 : y; j < y + h && j < SCREEN_HEIGHT; j++)
    for (int i = x < 0 ? 0 : x; i < x + w && i < sw; i++)
      fb_set(s, i, j, color);
}

static uint32_t mix(uint32_t over, uint32_t under, int a) {
  int a8 = a + (a >> 7), inv = 256 - a8;
  uint32_t r = (((over >> 16) & 255) * a8 + ((under >> 16) & 255) * inv) >> 8;
  uint32_t g = (((over >> 8) & 255) * a8 + ((under >> 8) & 255) * inv) >> 8;
  uint32_t b = ((over & 255) * a8 + (under & 255) * inv) >> 8;
  return (r << 16) | (g << 8) | b;
}

void gfx_rect_blend(Screen s, int x, int y, int w, int h, uint32_t color, int alpha) {
  int sw = gfx_width(s);
  if (alpha > 255)
    alpha = 255;
  for (int j = y < 0 ? 0 : y; j < y + h && j < SCREEN_HEIGHT; j++)
    for (int i = x < 0 ? 0 : x; i < x + w && i < sw; i++)
      fb_set(s, i, j, mix(color, fb_get(s, i, j), alpha));
}

void gfx_round_rect(Screen s, int x, int y, int w, int h, int r, uint32_t color) {
  int sw = gfx_width(s);
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) {
      int cx = i < r ? r - 1 - i : i >= w - r ? i - (w - r) : -1;
      int cy = j < r ? r - 1 - j : j >= h - r ? j - (h - r) : -1;
      int px = x + i, py = y + j;
      if (cx >= 0 && cy >= 0 && cx * cx + cy * cy > r * r - r)
        continue;
      if (px >= 0 && px < sw && py >= 0 && py < SCREEN_HEIGHT)
        fb_set(s, px, py, color);
    }
}

void gfx_triangle(Screen s, int x0, int y0, int x1, int y1, int x2, int y2, uint32_t color) {
  int sw = gfx_width(s);
  for (int y = 0; y < SCREEN_HEIGHT; y++)
    for (int x = 0; x < sw; x++) {
      int d0 = (x - x1) * (y0 - y1) - (x0 - x1) * (y - y1);
      int d1 = (x - x2) * (y1 - y2) - (x1 - x2) * (y - y2);
      int d2 = (x - x0) * (y2 - y0) - (x2 - x0) * (y - y0);
      bool neg = d0 < 0 || d1 < 0 || d2 < 0, pos = d0 > 0 || d1 > 0 || d2 > 0;
      if (!(neg && pos))
        fb_set(s, x, y, color);
    }
}

GfxImage *gfx_image_new(int w, int h) {
  GfxImage *im = malloc(sizeof(*im));
  im->w = w;
  im->h = h;
  im->pixels = calloc((size_t)w * h, 4);
  return im;
}
void gfx_image_free(GfxImage *im) {
  if (im) {
    free(im->pixels);
    free(im);
  }
}
void gfx_image_part(Screen s, const GfxImage *im, int sx, int sy, int sw, int sh, int x, int y) {
  int w = gfx_width(s);
  for (int j = 0; j < sh; j++)
    for (int i = 0; i < sw; i++) {
      int px = x + i, py = y + j, qx = sx + i, qy = sy + j;
      if (px < 0 || px >= w || py < 0 || py >= SCREEN_HEIGHT || qx < 0 || qx >= im->w || qy < 0 || qy >= im->h)
        continue;
      uint32_t v = im->pixels[qy * im->w + qx];
      int a = v >> 24;
      if (a)
        fb_set(s, px, py, a >= 255 ? (v & 0xFFFFFF) : mix(v & 0xFFFFFF, fb_get(s, px, py), a));
    }
}
void gfx_image(Screen s, const GfxImage *im, int x, int y) {
  gfx_image_part(s, im, 0, 0, im->w, im->h, x, y);
}

/* ---- screenshots: both screens in one PPM, top over bottom ---- */
static void dump_ppm(const char *path) {
  FILE *f = fopen(path, "wb");
  fprintf(f, "P6\n%d %d\n255\n", SCREEN_TOP_WIDTH, SCREEN_HEIGHT * 2 + 8);
  for (int y = 0; y < SCREEN_HEIGHT * 2 + 8; y++)
    for (int x = 0; x < SCREEN_TOP_WIDTH; x++) {
      uint32_t c = 0x202020;
      if (y < SCREEN_HEIGHT)
        c = fb_get(0, x, y);
      else if (y >= SCREEN_HEIGHT + 8 && x >= 40 && x < 360)
        c = fb_get(1, x - 40, y - SCREEN_HEIGHT - 8);
      fputc((c >> 16) & 255, f);
      fputc((c >> 8) & 255, f);
      fputc(c & 255, f);
    }
  fclose(f);
}

/* The OS fonts are not on the PC: text is a bar of the right width. */
int gfx_text_width(GfxFont font, const char *text) {
  (void)font;
  return (int)strlen(text) * 7;
}
int gfx_print(Screen s, int x, int y, GfxFont font, uint32_t color, const char *fmt, ...) {
  gfx_rect(s, x, y + 4, gfx_text_width(font, fmt), 6, color);
  return gfx_text_width(font, fmt);
}
