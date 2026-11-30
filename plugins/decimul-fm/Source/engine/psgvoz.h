/* psgvoz.h — toca notas en el PSG como lo hacían los juegos: un "driver" que 60 veces por segundo
   cambia el volumen de cada canal (envolvente por software) y reparte las notas en los 3 canales
   de tono; el canal de ruido da un golpe por nota (platillo o caja). Lo comparten la web, el VST
   y la netbook. */
#ifndef PSGVOZ_H
#define PSGVOZ_H
#include "sn76489.h"
#ifdef __cplusplus
extern "C" {
#endif

enum { PV_VOL, PV_OCT, PV_ATT, PV_DEC, PV_SUS, PV_REL, PV_NOISE, PV_NDEC, PV_NRATE, PV_COUNT };
/* PV_VOL 0..15 (0 = más fuerte) · PV_OCT -2..2 · PV_ATT/PV_DEC/PV_REL cuadros por paso de volumen 0..15
   · PV_SUS 0..15 (atenuación mientras se mantiene) · PV_NOISE 0 sin ruido, 1 blanco, 2 periódico
   · PV_NDEC cuadros por paso de la caída del ruido 0..15 · PV_NRATE 0..3 (agudo..grave; 3 = sigue al canal 3) */

typedef struct { int note, stage, env, cnt; unsigned stamp; } PVoz;

typedef struct {
  PSG *chip;
  int p[PV_COUNT];
  PVoz v[3];
  int nEnv, nCnt;          /* golpe de ruido */
  float bend;              /* semitonos */
  double frame, spf;       /* muestras hasta el próximo cuadro, muestras por cuadro */
  unsigned stamp;
  int lastVol[4];
} PSGVoz;

void psgvoz_init(PSGVoz *z, PSG *chip, double outRate);
void psgvoz_set(PSGVoz *z, int param, int value);
void psgvoz_note_on(PSGVoz *z, int note);
void psgvoz_note_off(PSGVoz *z, int note);
void psgvoz_all_off(PSGVoz *z);
void psgvoz_bend(PSGVoz *z, float semitones);
/* Avanza n muestras: cuando pasa un cuadro (1/60 s) actualiza volúmenes. Llamarla antes de mezclar el PSG. */
void psgvoz_advance(PSGVoz *z, int n);

#ifdef __cplusplus
}
#endif
#endif
