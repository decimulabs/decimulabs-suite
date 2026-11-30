/* sn76489.h — motor del chip PSG de la Mega Drive (SN76489 dentro del VDP), DecimuLabs.
   3 canales de onda cuadrada + 1 de ruido, 16 volúmenes de 2 dB. Se maneja como el chip real:
   escribiendo bytes al puerto (byte de "cerrojo" con el registro + byte de datos). */
#ifndef SN76489_H
#define SN76489_H
#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  int period[4];          /* 0..2: tono (10 bits); 3: registro de ruido (3 bits) */
  int vol[4];             /* 0 = al máximo, 15 = apagado */
  int count[4], out[4];   /* contadores internos y salida (+1/-1) de cada canal */
  unsigned lfsr;          /* registro del ruido (16 bits, el de Sega) */
  int latch;              /* último registro elegido (0..7) */
  double outRate, tick;   /* frecuencia de salida y fracción de ciclo pendiente */
  float gain;             /* volumen general (1 = el de la consola junto al FM) */
} PSG;

void sn76489_reset(PSG *p, double outRate);
void sn76489_write(PSG *p, int data);                    /* un byte al puerto, como el 68000/Z80 */
void sn76489_mix(PSG *p, float *L, float *R, int n);     /* SUMA n muestras a L y R (para mezclar con el FM) */

#ifdef __cplusplus
}
#endif
#endif
