/* kolo.h - obwod kola: z rozmiaru kola i opony oraz z pomiaru GPS . Czysta logika, testy: testy/test_kolo.c. */
#ifndef KOLO_H
#define KOLO_H
#include <stdint.h>
#include <stdbool.h>

/* Kola (numer jak KOLO_ROZM w strojenie.h): 0 = 700C, 1 = 29", 2 = 24", 3 = 27,5", 4 = 26", 5 = 20", 6 = 32", 7 = 18", 8 = 16". Na liscie od najczestszych
 * i najwiekszych: kolo_na_liscie. Opony podzielone na rodzaje .
 * Obwod = pi x (srednica obreczy + 2 x szerokosc opony); od tabelek producentow rozni sie o ok. 0,5 % (opona pod ciezarem
 * siada) - dokladniej daje pomiar GPS albo przetoczenie kola. */
#define KOLO_ILE 9
enum { KO_SZOSA = 0, KO_GRAVEL, KO_MTB, KO_N };
int kolo_na_liscie(int miejsce);            /* miejsce na liscie -> numer kola */
int kolo_miejsce(int r);                    /* odwrotnie */
const char *kolo_rodzaj_nazwa(int rodz);
int kolo_rodzajow(int r);                   /* ile rodzajow opon ma to kolo (1 = menu nie pyta o rodzaj) */
int kolo_rodzaj(int r, int i);              /* i-ty rodzaj -> KO_* */
int kolo_opon(int r, int rodz);
const char *kolo_opona_nazwa(int r, int rodz, int i);
int kolo_opona_mm(int r, int rodz, int i);
int kolo_opona_szukaj(int r, int rodz, int mm, int *roznica);       /* opona o obwodzie najblizszym mm - na niej staje kursor */

/* Pomiar: droga z predkosci GPS (Doppler) do drogi z czujnika kola, liczona na tych samych sekundach. Dlaczego nie z pozycji: suma krokow
 * zawyza przez szum, a linia prosta (dod_asyst.c) wymaga prostego kilometra; predkosc dziala tez na zakretach. Sekundy wolne
 * (< 10 km/h), bez fixu i z naglym przyspieszaniem odpadaja, bo GPS podaje predkosc z opoznieniem. */
#define KP_CEL_MM   1000000u
#define KP_V_MIN    2778             /* mm/s = 10 km/h */
#define KP_SKOK     400              /* mm/s na s: wieksza zmiana = przyspieszanie albo hamowanie */
#define KP_SAT_MIN  5
enum { KP_GPS = 0, KP_CZUJNIK, KP_WOLNO, KP_LICZE, KP_GOTOWE };
typedef struct { uint8_t st; bool byl; uint32_t t; int v_pop; uint64_t gps, whl; int mm, wynik; } kp_t;   /* gps, whl: mm/s x ms */
void kp_start(kp_t *p, int mm);
/* po kazdym nowym zdaniu RMC: predkosci w mm/s (v_kolo < 0 = brak czujnika) */
void kp_krok(kp_t *p, uint32_t now, bool fix, int sat, int v_gps, int v_kolo);
int  kp_metry(const kp_t *p);
#endif
