// Blockhollow: a 3D block-building game for DS/DSi (libnds)
#include <nds.h>
#include <fat.h>
#include <stdio.h>
#include <string.h>

#define W 64
#define H 14
#define D 64
#define VIEW 10
#define MAXQ 1450   // DS vertex RAM holds about 1500 quads
#define SAVE "/blockhollow.sav"

static u8 world[W][H][D];
static int tex[6];
static float px = 32.5f, py = H, pz = 32.5f, vy;
static int yaw, pitch, sel = 1, quads;
static int tx = -1, ty, tz, ex = -1, ey, ez;

static int get(int x, int y, int z) {
  if (y < 0) return 3;
  if (x < 0 || x >= W || y >= H || z < 0 || z >= D) return 0;
  return world[x][y][z];
}
static void set(int x, int y, int z, int b) {
  if (x >= 0 && x < W && y > 0 && y < H && z >= 0 && z < D) world[x][y][z] = b;
}

static int noise(int x, int z) {
  u32 n = x * 374761393u + z * 668265263u;
  n = (n ^ (n >> 13)) * 1274126177u;
  return (n >> 16) & 255;
}
static int height(int x, int z) {
  int gx = x >> 3, gz = z >> 3, fx = x & 7, fz = z & 7;
  int a = noise(gx, gz) * (8 - fx) + noise(gx + 1, gz) * fx;
  int b = noise(gx, gz + 1) * (8 - fx) + noise(gx + 1, gz + 1) * fx;
  return 3 + ((a * (8 - fz) + b * fz) >> 6) * 6 / 256;
}
static void generate(void) {
  memset(world, 0, sizeof(world));
  for (int x = 0; x < W; x++)
    for (int z = 0; z < D; z++) {
      int h = height(x, z);
      for (int y = 0; y < h; y++)
        world[x][y][z] = y == h - 1 ? 1 : y > h - 4 ? 2 : 3;
    }
  for (int x = 3; x < W - 3; x += 5)      // blossom trees
    for (int z = 3; z < D - 3; z += 5) {
      if (noise(x + 99, z + 7) > 50) continue;
      int h = height(x, z);
      for (int y = h + 2; y < h + 5; y++)
        for (int i = -1; i <= 1; i++)
          for (int k = -1; k <= 1; k++) set(x + i, y, z + k, 5);
      for (int y = h; y < h + 3; y++) set(x, y, z, 4);
    }
}

static void makeTextures(void) {
  static const u8 col[5][3] = {{7,22,14},{21,12,8},{13,15,19},{16,11,8},{27,14,21}};
  static u16 p[256];
  glGenTextures(6, tex);
  for (int t = 0; t < 6; t++) {
    for (int i = 0; i < 256; i++) {
      int x = i & 15, y = i >> 4, n = noise(x + t * 31, y) % 7 - 3;
      // texture 5 is the side of a moss block: moss dripping over clay
      const u8 *c = col[t < 5 ? t : (y < 3 + (noise(x, 9) & 3) ? 0 : 1)];
      if (t == 3 && !(x & 3)) n -= 4;
      p[i] = RGB15(c[0] + n, c[1] + n, c[2] + n) | BIT(15);
    }
    DC_FlushRange(p, sizeof(p));
    glBindTexture(0, tex[t]);
    glTexImage2D(0, 0, GL_RGBA, TEXTURE_SIZE_16, TEXTURE_SIZE_16, 0, TEXGEN_TEXCOORD, p);
  }
}

static void draw(float fx, float fz) {
  static const s8 nrm[6][3] = {{-1,0,0},{1,0,0},{0,-1,0},{0,1,0},{0,0,-1},{0,0,1}};
  static const u8 shade[6] = {23,23,15,31,19,19};
  static const u8 vtx[6][4][3] = {
    {{0,1,0},{0,0,0},{0,0,1},{0,1,1}}, {{1,1,1},{1,0,1},{1,0,0},{1,1,0}},
    {{0,0,1},{0,0,0},{1,0,0},{1,0,1}}, {{0,1,0},{0,1,1},{1,1,1},{1,1,0}},
    {{1,1,0},{1,0,0},{0,0,0},{0,1,0}}, {{0,1,1},{0,0,1},{1,0,1},{1,1,1}}};
  static const u8 uv[4][2] = {{0,0},{0,16},{16,16},{16,0}};
  int cam[3] = {px * 256, (py + 1.5f) * 256, pz * 256};
  int bx = px, bz = pz;
  quads = 0;
  for (int r = 0; r <= VIEW; r++)          // nearest rings first
    for (int i = -r; i <= r; i++)
      for (int k = -r; k <= r; k += (i == -r || i == r) ? 1 : 2 * r) {
        float dot = i * fx + k * fz, side = k * fx - i * fz;
        if (r > 2 && (side > dot + 3 || -side > dot + 3)) continue;
        int x = bx + i, z = bz + k;
        if (x < 0 || x >= W || z < 0 || z >= D) continue;
        for (int y = H - 1; y >= 0; y--) {
          int b = world[x][y][z];
          if (!b) continue;
          int o[3] = {x * 256, y * 256, z * 256};
          for (int f = 0; f < 6; f++) {
            int a = f / 2;
            int front = (f & 1) ? cam[a] > o[a] + 256 : cam[a] < o[a];
            if (!front || get(x + nrm[f][0], y + nrm[f][1], z + nrm[f][2])) continue;
            if (quads >= MAXQ) return;
            quads++;
            glBindTexture(0, tex[b != 1 ? b - 1 : f == 3 ? 0 : f == 2 ? 1 : 5]);
            int s = shade[f];
            glColor(x == tx && y == ty && z == tz ? RGB15(31,31,6) : RGB15(s,s,s));
            glBegin(GL_QUADS);
            for (int v = 0; v < 4; v++) {
              glTexCoord2t16(inttot16(uv[v][0]), inttot16(uv[v][1]));
              glVertex3v16((o[0] + vtx[f][v][0] * 256 - cam[0]) * 8,
                           (o[1] + vtx[f][v][1] * 256 - cam[1]) * 8,
                           (o[2] + vtx[f][v][2] * 256 - cam[2]) * 8);
            }
            glEnd();
          }
        }
      }
}

static void aim(float dx, float dy, float dz) {
  int lx = -1, ly = 0, lz = 0;
  tx = ex = -1;
  for (float d = 0; d < 5; d += 0.1f) {
    float x = px + dx * d, y = py + 1.5f + dy * d, z = pz + dz * d;
    if (x < 0 || y < 0 || z < 0) return;
    if (get(x, y, z)) { tx = x; ty = y; tz = z; ex = lx; ey = ly; ez = lz; return; }
    lx = x; ly = y; lz = z;
  }
}

static int solid(float x, float y, float z) {
  return x < 0 || z < 0 || x >= W || z >= D || get(x, y, z);
}
static int hit(float x, float y, float z) {
  for (int i = 0; i < 4; i++) {
    float a = x + (i & 1 ? .25f : -.25f), b = z + (i & 2 ? .25f : -.25f);
    if (solid(a, y, b) || solid(a, y + 1, b) || solid(a, y + 1.7f, b)) return 1;
  }
  return 0;
}
static void walk(float mx, float mz) {
  if (!hit(px + mx, py, pz + mz)) { px += mx; pz += mz; }
  else if (vy == 0 && py < H && !hit(px + mx, py + 1.01f, pz + mz)) {  // auto-climb
    py += 1.01f; px += mx; pz += mz;
  }
}

int main(void) {
  videoSetMode(MODE_0_3D);
  vramSetBankA(VRAM_A_TEXTURE);
  consoleDemoInit();
  glInit();
  glEnable(GL_TEXTURE_2D);
  glEnable(GL_ANTIALIAS);
  glClearColor(17, 21, 31, 31);
  glClearPolyID(63);
  glClearDepth(0x7FFF);
  glViewport(0, 0, 255, 191);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  gluPerspective(70, 256.0 / 192.0, 0.05, 20);
  makeTextures();

  int sd = fatInitDefault();
  FILE *in = sd ? fopen(SAVE, "rb") : NULL;
  if (!in || fread(world, 1, sizeof(world), in) != sizeof(world)) generate();
  if (in) fclose(in);

  const char *names[] = {"MOSS", "CLAY", "SLATE", "WOOD", "BLOOM"};
  touchPosition t;
  int lx = -1, ly = 0, saved = 0;
  while (1) {
    scanKeys();
    int held = keysHeld(), down = keysDown();
    yaw += (!!(held & KEY_A) - !!(held & KEY_Y)) * 300;
    pitch += (!!(held & KEY_X) - !!(held & KEY_B)) * 220;
    if (held & KEY_TOUCH) {
      touchRead(&t);
      if (t.py >= 160) {
        if (down & KEY_TOUCH) sel = t.px * 5 / 256 + 1;
        lx = -1;
      } else {
        if (!(down & KEY_TOUCH) && lx >= 0) { yaw += (t.px - lx) * 80; pitch -= (t.py - ly) * 80; }
        lx = t.px; ly = t.py;
      }
    }
    if (down & KEY_SELECT) sel = sel % 5 + 1;
    pitch = pitch > 7000 ? 7000 : pitch < -7000 ? -7000 : pitch;

    float s = sinLerp(yaw) / 4096.0f, c = cosLerp(yaw) / 4096.0f;
    vy -= .012f;
    if (vy < -.4f) vy = -.4f;
    if (!hit(px, py + vy, pz)) py += vy;
    else { if (vy < 0) py = (int)py; vy = 0; }
    int f = !!(held & KEY_UP) - !!(held & KEY_DOWN);
    int r = !!(held & KEY_RIGHT) - !!(held & KEY_LEFT);
    walk((f * s + r * c) * .08f, 0);
    walk(0, (r * s - f * c) * .08f);

    float cp = cosLerp(pitch) / 4096.0f;
    aim(s * cp, sinLerp(pitch) / 4096.0f, -c * cp);
    if ((down & KEY_L) && tx >= 0) set(tx, ty, tz, 0);
    if ((down & KEY_R) && ex >= 0 && !get(ex, ey, ez)) {
      set(ex, ey, ez, sel);
      if (hit(px, py, pz)) set(ex, ey, ez, 0);   // don't build inside yourself
    }
    if ((down & KEY_START) && sd) {
      FILE *out = fopen(SAVE, "wb");
      if (out) {
        if (fwrite(world, 1, sizeof(world), out) == sizeof(world)) saved = 120;
        fclose(out);
      }
    }

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotateXi(-pitch);
    glRotateYi(yaw);
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE);
    draw(s, -c);
    glFlush(0);

    iprintf("\x1b[0;0HBLOCKHOLLOW\n\nD-pad: move\nABXY or stylus: look\nL: break   R: place\nSELECT: block   START: save\n\nFaces: %4d\n%s",
            quads, saved ? "SAVED " : sd ? "      " : "NO SD ");
    if (saved) saved--;
    iprintf("\x1b[22;0H");
    for (int i = 0; i < 5; i++) iprintf("%c%-5s", sel == i + 1 ? '>' : ' ', names[i]);
    swiWaitForVBlank();
  }
}
