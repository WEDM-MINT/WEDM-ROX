/* fun_wyglad.c - patrz fun_wyglad.h. */
#include "fun_wyglad.h"
#include "ikony.h"
#include "dodatki.h"

/* kolory jak w makietach (firmware/makiety/menu_podglad.c) */
#define BIA 0xFFFFFFu
#define CZE 0xE63232u
#define ZOL 0xFFD200u
#define ZIE 0x3CDC5Au
#define NIE 0x3CAAFFu
#define TUR 0x28DCD2u
#define POM 0xFF8C1Eu
#define FIO 0xB46EFFu

#define SR "\xC5\x9Br"   /* "sr" z kreska */

typedef struct { uint16_t id; const uint8_t *ik; const char *dop; uint32_t rgb; } wpis_t;
static const wpis_t T[] = {
    {   1, ico_SPEED, "", NIE },      {   2, ico_SPEED, SR, NIE },       {   3, ico_SPEED, "max", NIE },
    {   4, ico_ROAD, "", NIE },      /* w kolorze wiersza Predkosc */
    {   5, ico_WATCH, "", POM },      {   6, ico_WATCH, "ca\xC5\x82k.", POM }, {   8, ico_ZEGAR, "godz.", POM },   /* stoper pomaranczowy */
    {  10, ico_TERMOMETR, "", CZE },
    {  13, ico_MOUNT, "", BIA },      {  17, ico_MOUNT, "w g\xC3\xB3r\xC4\x99", BIA }, {  18, ico_MOUNT, "max", BIA },
    {  26, ico_MOUNT, "w d\xC3\xB3\xC5\x82", BIA }, { 183, ico_MOUNT, "min", BIA },
    {  34, ico_GPS, "", NIE },        {  35, ico_BATERIA, "", ZIE },
    {  57, ico_LAP, "nr", BIA },      {  58, ico_LAP, "czas", BIA },    {  59, ico_LAP, "km", BIA },  {  60, ico_LAP, SR, BIA },
    { 105, ico_BOLT, "", ZOL },       { 107, ico_BOLT, SR, ZOL },       { 108, ico_BOLT, "3 s", ZOL },
    { 109, ico_BOLT, "10 s", ZOL },   { 110, ico_BOLT, "30 s", ZOL },   { 112, ico_BOLT, "max", ZOL }, { 113, ico_BOLT, "kJ", ZOL },
    { 126, ico_HEART, "", CZE },      { 127, ico_HEART, SR, CZE },      { 128, ico_HEART, "max", CZE }, { 129, ico_HEART, "min", CZE },
    {  99, ico_CRANK, "L / P", TUR },
    { 135, ico_CRANK, "", TUR },      { 136, ico_CRANK, SR, TUR },      { 137, ico_CRANK, "max", TUR },
    { 163, ico_CISNIENIE, "", BIA },
};

fun_wyglad_t fun_wyglad(uint16_t id)
{
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++)
        if (T[i].id == id) return (fun_wyglad_t){ T[i].ik, T[i].dop, T[i].rgb };
    const dod_fun_t *f = dod_fun(id);
    if (f) return (fun_wyglad_t){ f->ikona, f->dopisek ? f->dopisek : "", f->rgb };
    return (fun_wyglad_t){ 0, "", BIA };
}

/* Dlaczego tak: makieta "1 duze + 2 male" ma pod liczba tetno i kadencje, a przy wysokosci
 * temperature. Male pola nie powtarzaja grupy duzej liczby (przy tetnie nie ma drugiego tetna). */
void fun_male(uint16_t id, uint16_t *a, uint16_t *b)
{
    const uint8_t *g = fun_wyglad(id).ikona;
    if (g == ico_MOUNT || g == ico_CISNIENIE || g == ico_TERMOMETR) { *a = 10; *b = 17; if (id == 10) *a = 126;   /* cisnienie "1011.2" nie miescilo sie w malym polu i zaslanialo ikone; ma wlasny ekran */ if (id == 17) *b = 13; }
    else if (g == ico_HEART) { *a = 105; *b = 135; }
    else if (g == ico_CRANK) { *a = 126; *b = 105; }
    else { *a = 126; *b = 135; }
}

/* wariant 3 - opis w fun_wyglad.h */
static int szary(uint32_t c)
{
    int r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255);
    int mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
    return mx - mn < 40;
}
uint32_t fun_kolor_wiersza(const uint16_t *f, int n)
{
    uint32_t naj = 0x808080; int ile_naj = 0;
    for (int i = 0; i < n; i++) {
        uint32_t c = fun_wyglad(f[i]).rgb;
        if (szary(c)) continue;
        int ile = 0;
        for (int j = 0; j < n; j++) if (fun_wyglad(f[j]).rgb == c) ile++;
        if (ile > ile_naj) { ile_naj = ile; naj = c; }
    }
    return naj;
}
