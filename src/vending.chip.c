// Vending Machine Makanan 2x2 - Wokwi custom chip
//
// Model visual: mesin vending berkaca (rak bernomor, panel keypad di kanan,
// laci pengambilan di bawah) dengan isi 2 baris x 2 kolom = 4 slot:
//
//        [ 11 ] [ 12 ]
//        [ 21 ] [ 22 ]
//
// Simulasi harga: tiap slot punya harga (tampil di label rak), mesin menyimpan kredit,
// uang masuk lewat slider "insertMoney" atau pin COIN, slot dipilih lewat slider
// "selectSlot" atau pin SEL.. . Kredit kurang -> ditolak, kredit cukup -> motor berputar
// 1 putaran, produk jatuh ke laci, kredit berkurang sebesar harga.
//
// Pin masuk (tombol ke GND = aktif, chip memakai pull-up):
//   SEL11, SEL12, SEL21, SEL22 : tombol pilih slot (tepi turun)
//   COIN                       : pulsa penerima koin, tiap tepi turun menambah "coinValue" rupiah
// Pin masuk (MCU -> chip, HIGH = aktif):
//   MOT11, MOT12, MOT21, MOT22 : memutar motor spiral langsung (melewati logika harga)
// Pin keluar (chip -> MCU):
//   DROP : sensor optik, pulsa HIGH ~300 ms saat produk jatuh
//   TAKE : HIGH selama masih ada produk di laci (sampai diambil)
//
// Atribut (diagram.json -> "attrs"):
//   price11, price12, price21, price22 : harga tiap slot dalam rupiah (default 3000, 4000, 5000, 6000)
//   stock11 .. stock22                 : stok awal tiap slot (0..8, default 4)
//   item11  .. item22                  : jenis makanan (0=keripik, 1=biskuit, 2=cokelat, 3=mi cup)
//   coinValue                          : nilai satu pulsa COIN (default 1000)
//   spinMs                             : lama motor untuk 1 putaran / 1 produk (default 1200)

#include "wokwi-api.h"
#include <stdlib.h>

#define W 240
#define H 400
#define NSLOTS 4
#define MAX_STOCK 8
#define TICK_MS 50
#define DROP_PULSE_MS 300
#define MSG_MS 2000
#define MAX_CREDIT 99999u

/* Piksel framebuffer = RGBA (byte R,G,B,A). Makro ini menerima 0xRRGGBB. */
#define HEX(v) (0xff000000u | (((uint32_t)(v) & 0xffu) << 16) | ((uint32_t)(v) & 0xff00u) | (((uint32_t)(v) >> 16) & 0xffu))

#define C_BG        HEX(0xffffff)
#define C_BODY      HEX(0x161616)
#define C_GLASS     HEX(0x070707)
#define C_GLASS_BD  HEX(0x3a3a3a)
#define C_SILVER    HEX(0xd8d8d8)
#define C_SILVER_HI HEX(0xefefef)
#define C_LEG       HEX(0x1b1b1b)
#define C_STRIP     HEX(0x262626)
#define C_STRIP_HI  HEX(0x4d4d4d)
#define C_PIP_ON    HEX(0x43d65b)
#define C_PIP_OFF   HEX(0x3b3b3b)
#define C_RED       HEX(0xff4d4d)
#define C_WHITE     HEX(0xf2f2f2)
#define C_BLACK     HEX(0x000000)
#define C_LCD_BG    HEX(0x07210a)
#define C_LCD_FG    HEX(0x7dff5a)
#define C_GREEN     HEX(0x7ed321)
#define C_AMBER     HEX(0xf5a623)
#define C_LAMP_RED  HEX(0xe53935)
#define C_BLUE      HEX(0x2f9bff)
#define C_PRICE     HEX(0xffc94d)

enum { MSG_NONE = 0, MSG_HABIS, MSG_KURANG, MSG_KEMBALI };

typedef struct {
  pin_t mot[NSLOTS];
  pin_t sel[NSLOTS];
  pin_t coin;
  pin_t drop;
  pin_t take;

  buffer_t fb;
  uint32_t w, h;

  uint32_t a_spin, a_coin_value;
  uint32_t a_restock, a_take, a_money, a_select;
  uint32_t prev_restock, prev_take, prev_money, prev_select;

  uint8_t init_stock[NSLOTS];
  uint8_t stock[NSLOTS];
  uint8_t item[NSLOTS];
  uint32_t price[NSLOTS];

  uint32_t credit; /* uang yang sudah masuk dan belum terpakai (rupiah) */

  bool motor_on[NSLOTS];
  bool auto_on[NSLOTS]; /* motor dinyalakan oleh pembelian internal (1 putaran) */
  uint32_t progress[NSLOTS]; /* ms motor berputar sejak putaran terakhir */
  uint32_t phase[NSLOTS];

  int tray_item; /* jenis makanan terakhir di laci, -1 = kosong */
  uint32_t tray_count;
  uint32_t drop_ms;

  uint32_t msg_ms; /* pesan sementara di LCD (HABIS / KURANG / KEMBALI) */
  int msg_kind;
  int msg_slot;
  uint32_t msg_val;

  char lcd1[12], lcd2[12];
  uint32_t lcd_lamp;

  bool dirty_slot[NSLOTS];
  bool dirty_coil[NSLOTS];
  bool dirty_flap;
} chip_t;

static const char *LABELS[NSLOTS] = {"11", "12", "21", "22"};

/* ------------------------------------------------------------------ */
/* Util string kecil (tanpa stdio)                                     */
/* ------------------------------------------------------------------ */

static void u2s(uint32_t v, char *out) {
  char tmp[12];
  int n = 0;
  do {
    tmp[n++] = (char)('0' + v % 10u);
    v /= 10u;
  } while (v && n < 11);
  for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
  out[n] = 0;
}

static void scpy(char *dst, const char *src) {
  int i = 0;
  while (src[i] && i < 11) { dst[i] = src[i]; i++; }
  dst[i] = 0;
}

static bool seq(const char *a, const char *b) {
  int i = 0;
  while (a[i] && a[i] == b[i]) i++;
  return a[i] == b[i];
}

/* ------------------------------------------------------------------ */
/* Primitif gambar                                                     */
/* ------------------------------------------------------------------ */

static uint32_t g_line[W];

static void fill_rect(chip_t *c, int x, int y, int w, int h, uint32_t color) {
  int maxw = (int)c->w < W ? (int)c->w : W;
  int maxh = (int)c->h < H ? (int)c->h : H;
  if (x < 0) { w += x; x = 0; }
  if (y < 0) { h += y; y = 0; }
  if (x + w > maxw) w = maxw - x;
  if (y + h > maxh) h = maxh - y;
  if (w <= 0 || h <= 0) return;
  for (int i = 0; i < w; i++) g_line[i] = color;
  for (int row = y; row < y + h; row++) {
    buffer_write(c->fb, (uint32_t)(row * (int)c->w + x) * 4u, (uint8_t *)g_line, (uint32_t)w * 4u);
  }
}

/* Font 3x5: tiap glyph = 5 baris, 3 bit per baris (bit 2 = kolom kiri). */
static const uint8_t FONT_DIGIT[10][5] = {
  {7, 5, 5, 5, 7}, /* 0 */
  {2, 6, 2, 2, 7}, /* 1 */
  {7, 1, 7, 4, 7}, /* 2 */
  {7, 1, 7, 1, 7}, /* 3 */
  {5, 5, 7, 1, 1}, /* 4 */
  {7, 4, 7, 1, 7}, /* 5 */
  {7, 4, 7, 5, 7}, /* 6 */
  {7, 1, 1, 1, 1}, /* 7 */
  {7, 5, 7, 5, 7}, /* 8 */
  {7, 5, 7, 1, 7}, /* 9 */
};

static const uint8_t FONT_ALPHA[26][5] = {
  {2, 5, 7, 5, 5}, /* A */
  {6, 5, 6, 5, 6}, /* B */
  {3, 4, 4, 4, 3}, /* C */
  {6, 5, 5, 5, 6}, /* D */
  {7, 4, 6, 4, 7}, /* E */
  {7, 4, 6, 4, 4}, /* F */
  {3, 4, 5, 5, 3}, /* G */
  {5, 5, 7, 5, 5}, /* H */
  {7, 2, 2, 2, 7}, /* I */
  {1, 1, 1, 5, 2}, /* J */
  {5, 5, 6, 5, 5}, /* K */
  {4, 4, 4, 4, 7}, /* L */
  {5, 7, 7, 5, 5}, /* M */
  {6, 5, 5, 5, 5}, /* N */
  {2, 5, 5, 5, 2}, /* O */
  {6, 5, 6, 4, 4}, /* P */
  {2, 5, 5, 6, 3}, /* Q */
  {6, 5, 6, 5, 5}, /* R */
  {3, 4, 2, 1, 6}, /* S */
  {7, 2, 2, 2, 2}, /* T */
  {5, 5, 5, 5, 7}, /* U */
  {5, 5, 5, 5, 2}, /* V */
  {5, 5, 7, 7, 5}, /* W */
  {5, 5, 2, 5, 5}, /* X */
  {5, 5, 2, 2, 2}, /* Y */
  {7, 1, 2, 4, 7}, /* Z */
};

static const uint8_t *glyph(char ch) {
  static const uint8_t blank[5] = {0, 0, 0, 0, 0};
  static const uint8_t dash[5] = {0, 0, 7, 0, 0};
  static const uint8_t star[5] = {0, 5, 2, 5, 0};
  static const uint8_t hash[5] = {5, 7, 5, 7, 5};
  if (ch >= '0' && ch <= '9') return FONT_DIGIT[ch - '0'];
  if (ch >= 'A' && ch <= 'Z') return FONT_ALPHA[ch - 'A'];
  if (ch == '-') return dash;
  if (ch == '*') return star;
  if (ch == '#') return hash;
  return blank;
}

static void draw_char(chip_t *c, int x, int y, char ch, int s, uint32_t color) {
  const uint8_t *g = glyph(ch);
  for (int r = 0; r < 5; r++) {
    int col = 0;
    while (col < 3) {
      if (g[r] & (4 >> col)) {
        int start = col;
        while (col < 3 && (g[r] & (4 >> col))) col++;
        fill_rect(c, x + start * s, y + r * s, (col - start) * s, s, color);
      } else {
        col++;
      }
    }
  }
}

static int text_w(const char *t, int s) {
  int n = 0;
  while (t[n]) n++;
  return n ? n * 4 * s - s : 0;
}

static void draw_text(chip_t *c, int x, int y, const char *t, int s, uint32_t color) {
  for (int i = 0; t[i]; i++) draw_char(c, x + i * 4 * s, y, t[i], s, color);
}

static void draw_text_c(chip_t *c, int x, int w, int y, const char *t, int s, uint32_t color) {
  draw_text(c, x + (w - text_w(t, s)) / 2, y, t, s, color);
}

/* ------------------------------------------------------------------ */
/* Sprite makanan (grid 11 x 16 sel; 1 sel = k x k piksel)             */
/* ------------------------------------------------------------------ */

typedef struct {
  uint8_t x, y, w, h;
  uint32_t color;
} cell_rect_t;

/* 0 - keripik kentang */
static const cell_rect_t SPR_KERIPIK[] = {
  {0, 0, 11, 1, HEX(0xa81f1f)},
  {0, 1, 11, 14, HEX(0xd8312f)},
  {1, 2, 1, 12, HEX(0xef6360)},
  {0, 15, 11, 1, HEX(0xa81f1f)},
  {3, 4, 5, 1, HEX(0xffd54f)},
  {2, 5, 7, 6, HEX(0xffd54f)},
  {3, 11, 5, 1, HEX(0xffd54f)},
  {4, 6, 3, 1, HEX(0xe08a1e)},
  {3, 7, 5, 2, HEX(0xe08a1e)},
  {4, 9, 3, 1, HEX(0xe08a1e)},
};

/* 1 - biskuit */
static const cell_rect_t SPR_BISKUIT[] = {
  {0, 3, 11, 1, HEX(0x12408a)},
  {0, 4, 11, 11, HEX(0x1e66c1)},
  {1, 5, 2, 1, HEX(0x5aa0ee)},
  {0, 8, 11, 3, HEX(0xf5f5f5)},
  {4, 8, 3, 3, HEX(0x8d5524)},
  {5, 9, 1, 1, HEX(0xd9a76a)},
  {0, 15, 11, 1, HEX(0x12408a)},
};

/* 2 - cokelat batang */
static const cell_rect_t SPR_COKELAT[] = {
  {1, 0, 9, 5, HEX(0xf0b323)},
  {1, 0, 9, 1, HEX(0xc58f0e)},
  {3, 2, 5, 2, HEX(0xc62828)},
  {1, 5, 9, 11, HEX(0x5b3a1d)},
  {4, 5, 1, 11, HEX(0x7a512b)},
  {7, 5, 1, 11, HEX(0x7a512b)},
  {1, 8, 9, 1, HEX(0x7a512b)},
  {1, 11, 9, 1, HEX(0x7a512b)},
  {1, 14, 9, 1, HEX(0x7a512b)},
};

/* 3 - mi cup */
static const cell_rect_t SPR_MICUP[] = {
  {1, 0, 9, 1, HEX(0xcfcfcf)},
  {0, 1, 11, 2, HEX(0xeeeeee)},
  {0, 3, 11, 4, HEX(0xef6c00)},
  {1, 7, 9, 4, HEX(0xef6c00)},
  {2, 11, 7, 4, HEX(0xef6c00)},
  {2, 15, 7, 1, HEX(0xb34e00)},
  {1, 8, 9, 2, HEX(0xffd54f)},
  {4, 4, 3, 2, HEX(0xffffff)},
};

#define NCELLS(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const struct {
  const cell_rect_t *r;
  int n;
} SPRITES[4] = {
  {SPR_KERIPIK, NCELLS(SPR_KERIPIK)},
  {SPR_BISKUIT, NCELLS(SPR_BISKUIT)},
  {SPR_COKELAT, NCELLS(SPR_COKELAT)},
  {SPR_MICUP, NCELLS(SPR_MICUP)},
};

static void draw_sprite(chip_t *c, int id, int ox, int oy, int k) {
  if (id < 0 || id > 3) return;
  for (int i = 0; i < SPRITES[id].n; i++) {
    const cell_rect_t *r = &SPRITES[id].r[i];
    fill_rect(c, ox + r->x * k, oy + r->y * k, r->w * k, r->h * k, r->color);
  }
}

/* ------------------------------------------------------------------ */
/* Bagian-bagian mesin                                                 */
/* ------------------------------------------------------------------ */

static int slot_x(int i) { return 20 + (i & 1) * 70; }
static int slot_y(int i) { return 24 + (i >> 1) * 108; }

/* Spiral (coil) di dasar slot, tampak depan. Bergeser saat motor berputar. */
static void draw_coil(chip_t *c, int i) {
  int sx = slot_x(i);
  int y0 = slot_y(i) + 80;
  bool on = c->motor_on[i];
  uint32_t wire = on ? HEX(0xe0e0e0) : HEX(0x8c8c8c);
  int off = on ? (int)((c->phase[i] * 3u) % 8u) : 0;

  fill_rect(c, sx + 9, y0, 52, 14, C_GLASS);
  fill_rect(c, sx + 9, y0, 52, 2, wire);
  fill_rect(c, sx + 9, y0 + 11, 52, 2, wire);
  for (int x = sx + 9 + off; x < sx + 61; x += 8) {
    int w = 2;
    if (x + w > sx + 61) w = sx + 61 - x;
    if (w > 0) fill_rect(c, x, y0 + 2, w, 9, wire);
  }
}

/* Satu slot penuh: indikator stok, produk (atau HABIS), spiral, nomor slot dan harga. */
static void draw_slot(chip_t *c, int i) {
  int sx = slot_x(i);
  int sy = slot_y(i);
  char pbuf[12];

  fill_rect(c, sx + 1, sy, 68, 80, C_GLASS);
  for (int j = 0; j < MAX_STOCK; j++) {
    fill_rect(c, sx + 12 + j * 6, sy + 5, 4, 4, j < c->stock[i] ? C_PIP_ON : C_PIP_OFF);
  }
  if (c->stock[i] > 0) {
    draw_sprite(c, c->item[i], sx + 13, sy + 16, 4);
  } else {
    draw_text(c, sx + 16, sy + 40, "HABIS", 2, C_RED);
  }
  draw_coil(c, i);

  fill_rect(c, sx + 1, sy + 94, 68, 13, C_STRIP);
  fill_rect(c, sx + 1, sy + 94, 68, 1, C_STRIP_HI);
  draw_text(c, sx + 4, sy + 96, LABELS[i], 2, HEX(0xe6e6e6));
  u2s(c->price[i], pbuf);
  draw_text(c, sx + 66 - text_w(pbuf, 2), sy + 96, pbuf, 2, C_PRICE);
}

/* Layar LCD + lampu status di panel kanan. */
static void draw_lcd(chip_t *c, const char *l1, const char *l2, uint32_t lamp) {
  fill_rect(c, 168, 28, 58, 30, C_LCD_BG);
  draw_text_c(c, 168, 58, 31, l1, 2, C_LCD_FG);
  draw_text_c(c, 168, 58, 45, l2, 2, C_LCD_FG);

  fill_rect(c, 176, 194, 42, 38, lamp);
  draw_text_c(c, 176, 42, 198, "STATUS", 1, HEX(0x101010));
}

/* Laci pengambilan: tertutup saat kosong, terbuka dan menampilkan produk bila ada. */
static void draw_flap(chip_t *c) {
  fill_rect(c, 37, 272, 119, 48, C_BLACK);
  if (c->tray_count > 0 && c->tray_item >= 0) {
    fill_rect(c, 39, 274, 115, 44, HEX(0x0b0b0b));
    fill_rect(c, 41, 314, 111, 4, HEX(0x3a3a3a));
    draw_sprite(c, c->tray_item, 85, 282, 2);
    if (c->tray_count > 1) {
      char t[3] = {'X', (char)('0' + (c->tray_count > 9 ? 9 : c->tray_count)), 0};
      draw_text(c, 118, 290, t, 2, C_WHITE);
    }
  } else {
    fill_rect(c, 39, 274, 115, 44, HEX(0xd2d2d2));
    fill_rect(c, 39, 274, 115, 2, HEX(0xf0f0f0));
    fill_rect(c, 39, 316, 115, 2, HEX(0xb4b4b4));
  }
}

static void draw_static(chip_t *c) {
  /* latar, bayangan, kaki */
  fill_rect(c, 0, 0, W, H, C_BG);
  fill_rect(c, 14, 386, 212, 5, HEX(0xe8e8e8));
  fill_rect(c, 12, 358, 22, 28, C_LEG);
  fill_rect(c, 206, 358, 22, 28, C_LEG);

  /* badan: bagian atas hitam, garis perak, bagian bawah perak */
  fill_rect(c, 8, 6, 224, 256, C_BODY);
  fill_rect(c, 8, 262, 224, 3, HEX(0xc4c4c4));
  fill_rect(c, 8, 265, 224, 93, C_SILVER);
  fill_rect(c, 8, 265, 224, 1, C_SILVER_HI);

  /* gagang pintu + kaca */
  fill_rect(c, 11, 150, 5, 44, HEX(0x5a5a5a));
  fill_rect(c, 19, 23, 142, 217, C_GLASS_BD);
  fill_rect(c, 20, 24, 140, 215, C_GLASS);
  fill_rect(c, 89, 24, 2, 215, HEX(0x1a1a1a));

  /* panel kanan */
  fill_rect(c, 165, 21, 64, 220, HEX(0x3c3c3c));
  fill_rect(c, 166, 22, 62, 218, HEX(0x1f1f1f));

  /* bingkai LCD (isinya digambar di draw_status) */
  fill_rect(c, 167, 27, 60, 32, HEX(0x555555));

  /* logo */
  fill_rect(c, 170, 62, 54, 18, HEX(0x1b8a3a));
  draw_text_c(c, 170, 54, 66, "SNACK", 2, C_WHITE);

  /* keypad: hanya tombol 1 dan 2 yang aktif (kode slot 11, 12, 21, 22) */
  static const char KEYS[12] = {'1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '0', '#'};
  fill_rect(c, 170, 86, 54, 62, HEX(0x0e0e0e));
  for (int k = 0; k < 12; k++) {
    bool active = k < 2;
    int kx = 173 + (k % 3) * 17;
    int ky = 90 + (k / 3) * 14;
    char s[2] = {KEYS[k], 0};
    fill_rect(c, kx, ky, 14, 11, active ? HEX(0x1e6fe8) : HEX(0x1c2a44));
    draw_text(c, kx + 5, ky + 3, s, 1, active ? C_WHITE : HEX(0x5d6b86));
  }

  /* penerima uang */
  fill_rect(c, 170, 154, 54, 26, HEX(0x2b2b2b));
  fill_rect(c, 174, 158, 46, 8, HEX(0x2f7be0));
  draw_text_c(c, 174, 46, 159, "UANG", 1, C_WHITE);
  fill_rect(c, 176, 169, 42, 5, C_BLACK);
  fill_rect(c, 176, 174, 42, 1, HEX(0x4a4a4a));

  /* panel lampu status */
  fill_rect(c, 170, 186, 54, 52, HEX(0x1a1a1a));

  /* badan bawah: sekat, tulisan, lubang kembalian */
  fill_rect(c, 172, 265, 2, 93, HEX(0x222222));
  draw_text_c(c, 37, 119, 330, "MAKANAN", 2, HEX(0x6a6a6a));
  draw_text_c(c, 176, 52, 298, "KEMBALI", 1, HEX(0x777777));
  fill_rect(c, 190, 310, 24, 22, C_BLACK);
  fill_rect(c, 192, 312, 20, 18, HEX(0x1a1a1a));
}

/* ------------------------------------------------------------------ */
/* Logika mesin                                                        */
/* ------------------------------------------------------------------ */

static void restock(chip_t *c) {
  for (int i = 0; i < NSLOTS; i++) {
    c->stock[i] = c->init_stock[i];
    c->dirty_slot[i] = true;
  }
}

static void take_item(chip_t *c) {
  if (c->tray_count == 0) return;
  c->tray_count = 0;
  c->tray_item = -1;
  pin_write(c->take, LOW);
  c->dirty_flap = true;
}

static void show_msg(chip_t *c, int kind, int slot, uint32_t val) {
  c->msg_kind = kind;
  c->msg_slot = slot;
  c->msg_val = val;
  c->msg_ms = MSG_MS;
}

static void add_credit(chip_t *c, uint32_t amount) {
  c->credit += amount;
  if (c->credit > MAX_CREDIT) c->credit = MAX_CREDIT;
}

static void refund(chip_t *c) {
  if (c->credit == 0) return;
  show_msg(c, MSG_KEMBALI, 0, c->credit);
  c->credit = 0;
}

static bool any_auto(chip_t *c) {
  for (int i = 0; i < NSLOTS; i++) {
    if (c->auto_on[i]) return true;
  }
  return false;
}

/* Pembelian: cek stok, cek kredit, potong kredit, lalu motor berputar 1 putaran. */
static void select_slot(chip_t *c, int i) {
  if (any_auto(c)) return; /* masih memproses pembelian sebelumnya */
  if (c->stock[i] == 0) {
    show_msg(c, MSG_HABIS, i, 0);
    return;
  }
  if (c->credit < c->price[i]) {
    show_msg(c, MSG_KURANG, i, c->price[i] - c->credit);
    return;
  }
  c->credit -= c->price[i];
  c->auto_on[i] = true;
}

/* Produk jatuh: stok berkurang, sensor DROP berpulsa, produk masuk laci. */
static void dispense(chip_t *c, int i) {
  if (c->stock[i] == 0) return; /* spiral berputar kosong: tidak ada produk, DROP tidak aktif */
  c->stock[i]--;
  c->tray_item = c->item[i];
  c->tray_count++;
  c->drop_ms = DROP_PULSE_MS;
  pin_write(c->drop, HIGH);
  pin_write(c->take, HIGH);
  c->dirty_slot[i] = true;
  c->dirty_flap = true;
}

/* Tombol SELxx dan COIN (aktif rendah): dipanggil pada tepi turun. */
static void on_button(void *user_data, pin_t pin, uint32_t value) {
  chip_t *c = (chip_t *)user_data;
  (void)value;
  if (pin == c->coin) {
    add_credit(c, attr_read(c->a_coin_value));
    return;
  }
  for (int i = 0; i < NSLOTS; i++) {
    if (pin == c->sel[i]) {
      select_slot(c, i);
      return;
    }
  }
}

/* Teks LCD sesuai keadaan: pesan sementara > motor jalan > produk di laci > kredit. */
static void build_lcd(chip_t *c, char *l1, char *l2, uint32_t *lamp) {
  if (c->msg_ms > 0) {
    if (c->msg_kind == MSG_HABIS) {
      scpy(l1, "HABIS");
      scpy(l2, LABELS[c->msg_slot]);
      *lamp = C_LAMP_RED;
    } else if (c->msg_kind == MSG_KURANG) {
      scpy(l1, "KURANG");
      u2s(c->msg_val, l2);
      *lamp = C_LAMP_RED;
    } else {
      scpy(l1, "KEMBALI");
      u2s(c->msg_val, l2);
      *lamp = C_AMBER;
    }
    return;
  }
  for (int i = 0; i < NSLOTS; i++) {
    if (c->motor_on[i]) {
      scpy(l1, c->stock[i] ? "MOTOR" : "HABIS");
      scpy(l2, LABELS[i]);
      *lamp = c->stock[i] ? C_AMBER : C_LAMP_RED;
      return;
    }
  }
  if (c->tray_count > 0) {
    scpy(l1, "AMBIL");
    scpy(l2, "PRODUK");
    *lamp = C_BLUE;
    return;
  }
  scpy(l1, "KREDIT");
  u2s(c->credit, l2);
  *lamp = C_GREEN;
}

static void on_tick(void *user_data) {
  chip_t *c = (chip_t *)user_data;

  uint32_t v = attr_read(c->a_restock);
  if (v != c->prev_restock) { c->prev_restock = v; restock(c); }
  v = attr_read(c->a_take);
  if (v != c->prev_take) { c->prev_take = v; take_item(c); }

  /* slider uang: geser naik = uang masuk sebesar selisihnya, geser ke 0 = uang kembali */
  v = attr_read(c->a_money);
  if (v != c->prev_money) {
    if (v == 0) refund(c);
    else if (v > c->prev_money) add_credit(c, v - c->prev_money);
    c->prev_money = v;
  }
  /* slider pilih slot: nilai 1..4 = tekan tombol slot 11, 12, 21, 22 */
  v = attr_read(c->a_select);
  if (v != c->prev_select) {
    c->prev_select = v;
    if (v >= 1 && v <= NSLOTS) select_slot(c, (int)v - 1);
  }

  uint32_t spin = attr_read(c->a_spin);
  if (spin < 200) spin = 200;

  for (int i = 0; i < NSLOTS; i++) {
    bool pin_on = (pin_read(c->mot[i]) == HIGH);
    bool on = pin_on || c->auto_on[i];
    if (on != c->motor_on[i]) {
      c->motor_on[i] = on;
      c->dirty_coil[i] = true;
    }
    if (on) {
      c->phase[i]++;
      c->dirty_coil[i] = true;
      c->progress[i] += TICK_MS;
      if (c->progress[i] >= spin) {
        c->progress[i] -= spin;
        if (c->auto_on[i]) {
          c->auto_on[i] = false;
          if (c->stock[i] > 0) dispense(c, i);
          else add_credit(c, c->price[i]); /* kalau stok keburu habis, uang dikembalikan ke kredit */
          if (!pin_on) c->progress[i] = 0;
        } else {
          dispense(c, i);
        }
      }
    }
  }

  if (c->drop_ms > 0) {
    if (c->drop_ms > TICK_MS) {
      c->drop_ms -= TICK_MS;
    } else {
      c->drop_ms = 0;
      pin_write(c->drop, LOW);
    }
  }
  if (c->msg_ms > 0) {
    c->msg_ms = c->msg_ms > TICK_MS ? c->msg_ms - TICK_MS : 0;
  }

  for (int i = 0; i < NSLOTS; i++) {
    if (c->dirty_slot[i]) draw_slot(c, i);
    else if (c->dirty_coil[i]) draw_coil(c, i);
    c->dirty_slot[i] = false;
    c->dirty_coil[i] = false;
  }
  if (c->dirty_flap) {
    draw_flap(c);
    c->dirty_flap = false;
  }

  char l1[12], l2[12];
  uint32_t lamp = C_GREEN;
  build_lcd(c, l1, l2, &lamp);
  if (!seq(l1, c->lcd1) || !seq(l2, c->lcd2) || lamp != c->lcd_lamp) {
    scpy(c->lcd1, l1);
    scpy(c->lcd2, l2);
    c->lcd_lamp = lamp;
    draw_lcd(c, l1, l2, lamp);
  }
}

static uint32_t clamp_u32(uint32_t v, uint32_t hi) { return v > hi ? hi : v; }

void chip_init(void) {
  static const char *PIN_MOT[NSLOTS] = {"MOT11", "MOT12", "MOT21", "MOT22"};
  static const char *PIN_SEL[NSLOTS] = {"SEL11", "SEL12", "SEL21", "SEL22"};
  static const char *ATTR_STOCK[NSLOTS] = {"stock11", "stock12", "stock21", "stock22"};
  static const char *ATTR_ITEM[NSLOTS] = {"item11", "item12", "item21", "item22"};
  static const char *ATTR_PRICE[NSLOTS] = {"price11", "price12", "price21", "price22"};
  static const uint32_t DEFAULT_PRICE[NSLOTS] = {3000, 4000, 5000, 6000};

  chip_t *c = (chip_t *)calloc(1, sizeof(chip_t));

  const pin_watch_config_t watch = {
    .user_data = c,
    .edge = FALLING,
    .pin_change = on_button,
  };

  for (int i = 0; i < NSLOTS; i++) {
    c->mot[i] = pin_init(PIN_MOT[i], INPUT_PULLDOWN);
    c->sel[i] = pin_init(PIN_SEL[i], INPUT_PULLUP);
    pin_watch(c->sel[i], &watch);
    c->init_stock[i] = (uint8_t)clamp_u32(attr_read(attr_init(ATTR_STOCK[i], 4)), MAX_STOCK);
    c->item[i] = (uint8_t)(attr_read(attr_init(ATTR_ITEM[i], (uint32_t)i)) & 3u);
    c->price[i] = clamp_u32(attr_read(attr_init(ATTR_PRICE[i], DEFAULT_PRICE[i])), MAX_CREDIT);
    c->stock[i] = c->init_stock[i];
  }
  c->coin = pin_init("COIN", INPUT_PULLUP);
  pin_watch(c->coin, &watch);
  c->drop = pin_init("DROP", OUTPUT_LOW);
  c->take = pin_init("TAKE", OUTPUT_LOW);

  c->a_spin = attr_init("spinMs", 1200);
  c->a_coin_value = attr_init("coinValue", 1000);
  c->a_restock = attr_init("restock", 0);
  c->a_take = attr_init("takeItem", 0);
  c->a_money = attr_init("insertMoney", 0);
  c->a_select = attr_init("selectSlot", 0);
  c->prev_restock = attr_read(c->a_restock);
  c->prev_take = attr_read(c->a_take);
  c->prev_money = attr_read(c->a_money);
  c->prev_select = attr_read(c->a_select);

  c->tray_item = -1;
  c->fb = framebuffer_init(&c->w, &c->h);

  draw_static(c);
  for (int i = 0; i < NSLOTS; i++) draw_slot(c, i);
  draw_flap(c);
  {
    char l1[12], l2[12];
    uint32_t lamp = C_GREEN;
    build_lcd(c, l1, l2, &lamp);
    scpy(c->lcd1, l1);
    scpy(c->lcd2, l2);
    c->lcd_lamp = lamp;
    draw_lcd(c, l1, l2, lamp);
  }

  timer_config_t cfg = {
    .user_data = c,
    .callback = on_tick,
  };
  timer_t t = timer_init(&cfg);
  timer_start(t, TICK_MS * 1000, true);
}
