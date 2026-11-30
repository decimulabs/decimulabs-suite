/* sn76489.c — PSG de la Mega Drive. Sin libc (anda igual en WebAssembly, el VST y la netbook).
   Reloj: 3 579 545 Hz / 16 = 223 722 cambios por segundo. Cada muestra de salida promedia los
   cambios que caen adentro (así las notas agudas no ensucian con alias). */
#include "sn76489.h"

#define PSG_TICKS 223721.5625

/* 2 dB por paso; el 15 es silencio. Nivel máximo por canal pensado para que, como en la consola,
   el PSG quede un poco por debajo del FM. */
static const float VOL[16] = {
  0.1600f, 0.1271f, 0.1010f, 0.0802f, 0.0637f, 0.0506f, 0.0402f, 0.0319f,
  0.0254f, 0.0201f, 0.0160f, 0.0127f, 0.0101f, 0.0080f, 0.0064f, 0.0f };

void sn76489_reset(PSG *p, double rate) {
  int i; unsigned char *b = (unsigned char *)p;
  for (i = 0; i < (int)sizeof *p; i++) b[i] = 0;
  for (i = 0; i < 4; i++) { p->vol[i] = 15; p->out[i] = 1; }
  p->lfsr = 0x8000; p->outRate = rate > 0 ? rate : 48000; p->gain = 1.0f;
}

void sn76489_write(PSG *p, int d) {
  int r;
  d &= 0xFF;
  if (d & 0x80) { p->latch = (d >> 4) & 7; r = p->latch;
    if (r & 1) p->vol[r >> 1] = d & 15;
    else if (r == 6) { p->period[3] = d & 7; p->lfsr = 0x8000; }
    else p->period[r >> 1] = (p->period[r >> 1] & 0x3F0) | (d & 15);
  } else { r = p->latch;
    if (r & 1) p->vol[r >> 1] = d & 15;
    else if (r == 6) { p->period[3] = d & 7; p->lfsr = 0x8000; }
    else p->period[r >> 1] = (p->period[r >> 1] & 15) | ((d & 0x3F) << 4);
  }
}

static void tick(PSG *p) {
  int c;
  for (c = 0; c < 3; c++) {
    if (--p->count[c] <= 0) { int per = p->period[c]; if (per < 1) per = 1; p->count[c] = per; p->out[c] = -p->out[c]; }
  }
  if (--p->count[3] <= 0) {
    int nf = p->period[3] & 3, per = nf == 3 ? p->period[2] : (0x10 << nf);
    if (per < 1) per = 1;
    p->count[3] = per;
    /* el ruido avanza una vez por ciclo completo (cada dos medias ondas) */
    p->out[3] ^= 2;
    if (p->out[3] & 2) {
      unsigned fb = (p->period[3] & 4) ? ((p->lfsr & 1) ^ ((p->lfsr >> 3) & 1)) : (p->lfsr & 1);
      p->lfsr = (p->lfsr >> 1) | (fb << 15);
    }
  }
}

void sn76489_mix(PSG *p, float *L, float *R, int n) {
  double step = PSG_TICKS / p->outRate; int i, c;
  if (p->vol[0] == 15 && p->vol[1] == 15 && p->vol[2] == 15 && p->vol[3] == 15) {
    /* en silencio igual avanza el reloj, para que el ruido y las fases sigan como en el chip */
    for (i = 0; i < n; i++) { p->tick += step; while (p->tick >= 1.0) { p->tick -= 1.0; tick(p); } }
    return;
  }
  for (i = 0; i < n; i++) {
    float acc = 0.0f; int k = 0;
    p->tick += step;
    while (p->tick >= 1.0) {
      float s = 0.0f;
      p->tick -= 1.0; tick(p);
      for (c = 0; c < 3; c++) s += (p->out[c] > 0 ? VOL[p->vol[c]] : -VOL[p->vol[c]]);
      s += (p->lfsr & 1) ? VOL[p->vol[3]] : -VOL[p->vol[3]];
      acc += s; k++;
    }
    if (k) acc /= (float)k;
    acc *= p->gain;
    L[i] += acc; R[i] += acc;
  }
}
