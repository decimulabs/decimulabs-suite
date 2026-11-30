/* psgvoz.c — driver de notas del PSG (ver psgvoz.h). Sin libc: el pow() se arma a mano. */
#include "psgvoz.h"

enum { ST_OFF, ST_ATT, ST_DEC, ST_SUS, ST_REL };

static double exp2i(double x) {           /* 2^x para x entre -12 y 12, alcanza con esto */
  double r = 1.0, f; int i = (int)x; if (x < 0 && i != x) i--;
  f = x - i;
  if (i > 0) while (i--) r *= 2.0; else while (i++ < 0) r *= 0.5;
  /* 2^f con f en [0,1): serie corta, error < 1e-6 */
  { double t = f * 0.6931471805599453, s = 1.0, k = 1.0; int n; for (n = 1; n < 10; n++) { k *= t / n; s += k; } r *= s; }
  return r;
}

static int periodFor(PSGVoz *z, int note) {
  double f = 440.0 * exp2i((note - 69 + 12 * z->p[PV_OCT] + z->bend) / 12.0);
  int per = (int)(3579545.0 / (32.0 * f) + 0.5);
  if (per < 1) per = 1; if (per > 1023) per = 1023;
  return per;
}

static void writeTone(PSGVoz *z, int c, int per) {
  sn76489_write(z->chip, 0x80 | c << 5 | (per & 15));
  sn76489_write(z->chip, (per >> 4) & 0x3F);
}

static void writeVol(PSGVoz *z, int c, int att) {
  if (att < 0) att = 0; if (att > 15) att = 15;
  if (z->lastVol[c] == att) return;
  z->lastVol[c] = att;
  sn76489_write(z->chip, 0x90 | c << 5 | att);
}

void psgvoz_init(PSGVoz *z, PSG *chip, double rate) {
  int i; unsigned char *b = (unsigned char *)z;
  for (i = 0; i < (int)sizeof *z; i++) b[i] = 0;
  z->chip = chip; z->spf = (rate > 0 ? rate : 48000) / 60.0; z->frame = z->spf;
  z->p[PV_VOL] = 2; z->p[PV_ATT] = 0; z->p[PV_DEC] = 3; z->p[PV_SUS] = 4; z->p[PV_REL] = 2; z->p[PV_NDEC] = 1;
  for (i = 0; i < 3; i++) { z->v[i].note = -1; z->v[i].env = 15; }
  z->nEnv = 15;
  for (i = 0; i < 4; i++) { z->lastVol[i] = -1; writeVol(z, i, 15); }
}

void psgvoz_set(PSGVoz *z, int k, int val) {
  if (k < 0 || k >= PV_COUNT) return;
  z->p[k] = val;
  if (k == PV_OCT) { int c; for (c = 0; c < 3; c++) if (z->v[c].note >= 0) writeTone(z, c, periodFor(z, z->v[c].note)); }
}

void psgvoz_note_on(PSGVoz *z, int note) {
  int c, pick = -1; unsigned best = ~0u;
  for (c = 0; c < 3; c++) if (z->v[c].note == note) pick = c;
  if (pick < 0) for (c = 0; c < 3; c++) if (z->v[c].stage == ST_OFF && z->v[c].stamp < best) { best = z->v[c].stamp; pick = c; }
  if (pick < 0) { best = ~0u; for (c = 0; c < 3; c++) if (z->v[c].stage == ST_REL && z->v[c].stamp < best) { best = z->v[c].stamp; pick = c; } }
  if (pick < 0) { best = ~0u; for (c = 0; c < 3; c++) if (z->v[c].stamp < best) { best = z->v[c].stamp; pick = c; } }
  z->v[pick].note = note; z->v[pick].stamp = ++z->stamp; z->v[pick].cnt = 0;
  if (z->p[PV_ATT] > 0) { z->v[pick].stage = ST_ATT; z->v[pick].env = 15; }
  else { z->v[pick].stage = ST_DEC; z->v[pick].env = 0; }
  writeTone(z, pick, periodFor(z, note));
  writeVol(z, pick, z->p[PV_VOL] + z->v[pick].env);
  if (z->p[PV_NOISE]) {
    int nf = z->p[PV_NRATE] & 3;
    sn76489_write(z->chip, 0xE0 | (z->p[PV_NOISE] == 1 ? 4 : 0) | nf);
    z->nEnv = 0; z->nCnt = 0;
    writeVol(z, 3, z->p[PV_VOL]);
  }
}

void psgvoz_note_off(PSGVoz *z, int note) {
  int c;
  for (c = 0; c < 3; c++) if (z->v[c].note == note && z->v[c].stage != ST_OFF && z->v[c].stage != ST_REL) {
    z->v[c].stage = ST_REL; z->v[c].cnt = 0; z->v[c].stamp = ++z->stamp;
    if (z->p[PV_REL] == 0) { z->v[c].env = 15; z->v[c].stage = ST_OFF; z->v[c].note = -1; writeVol(z, c, 15); }
  }
}

void psgvoz_all_off(PSGVoz *z) {
  int c; for (c = 0; c < 3; c++) { z->v[c].stage = ST_OFF; z->v[c].note = -1; z->v[c].env = 15; writeVol(z, c, 15); }
  z->nEnv = 15; writeVol(z, 3, 15);
}

void psgvoz_bend(PSGVoz *z, float s) {
  int c; z->bend = s;
  for (c = 0; c < 3; c++) if (z->v[c].note >= 0) writeTone(z, c, periodFor(z, z->v[c].note));
}

/* un paso cada `rate` cuadros (0 = de golpe) */
static int step(int *cnt, int rate) { if (rate <= 0) return 15; if (++*cnt >= rate) { *cnt = 0; return 1; } return 0; }

static void frameTick(PSGVoz *z) {
  int c;
  for (c = 0; c < 3; c++) {
    PVoz *v = &z->v[c]; int s;
    switch (v->stage) {
      case ST_ATT: if ((s = step(&v->cnt, z->p[PV_ATT])) && (v->env -= s) <= 0) { v->env = 0; v->stage = ST_DEC; v->cnt = 0; } break;
      case ST_DEC: if (v->env >= z->p[PV_SUS]) { v->stage = ST_SUS; break; }
                   if ((s = step(&v->cnt, z->p[PV_DEC])) && (v->env += s) >= z->p[PV_SUS]) { v->env = z->p[PV_SUS]; v->stage = ST_SUS; } break;
      case ST_REL: if ((s = step(&v->cnt, z->p[PV_REL])) && (v->env += s) >= 15) { v->env = 15; v->stage = ST_OFF; v->note = -1; } break;
      default: break;
    }
    writeVol(z, c, v->stage == ST_OFF ? 15 : z->p[PV_VOL] + v->env);
  }
  if (z->nEnv < 15) { int s = step(&z->nCnt, z->p[PV_NDEC]); z->nEnv += s; if (z->nEnv > 15) z->nEnv = 15; }
  writeVol(z, 3, z->nEnv >= 15 ? 15 : z->p[PV_VOL] + z->nEnv);
}

void psgvoz_advance(PSGVoz *z, int n) {
  z->frame -= n;
  while (z->frame <= 0) { z->frame += z->spf; frameTick(z); }
}
