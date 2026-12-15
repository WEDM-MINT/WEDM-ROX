/* dodatki.c - patrz dodatki.h. */
#include "dodatki.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static const dod_grupa_t *const G[] = { &dod_moc, &dod_teren, &dod_asyst, &dod_ekran, &dod_rower };
#define NG ((int)(sizeof G / sizeof G[0]))
static uint8_t stan_bylo;
static uint32_t dyst_bylo, czas_bylo;
dod_sym_t dod_sym;

void dod_start(void)
{
    stan_bylo = ST_STOP; dyst_bylo = czas_bylo = 0;
    for (int i = 0; i < NG; i++) if (G[i]->zeruj) G[i]->zeruj();
}

void dod_krok(const dod_wej_t *w)
{
    uint8_t st = w->st->stan;
    /* koniec jazdy w ruchu - auto-start w tej samej sekundzie rusza nowa jazde i STOP nigdy nie widac; nowa jazda
     * brala wtedy NP, TSS i kalorie poprzedniej. Poznajemy to po cofnietym dystansie albo czasie. */
    bool nowa = w->st->jazda.dyst_mm < dyst_bylo || w->st->czas_calk_ms < czas_bylo;
    if (nowa && stan_bylo != ST_STOP && st != ST_STOP) {   /* moduly maja zobaczyc koniec (np. podpowiedz FTP) */
        staty_t kon = *w->st; dod_wej_t k = *w;
        kon.stan = ST_STOP; k.st = &kon; k.dt_ms = 0;
        for (int i = 0; i < NG; i++) if (G[i]->krok) G[i]->krok(&k);
        stan_bylo = ST_STOP;
    }
    if (stan_bylo == ST_STOP && st != ST_STOP)
        for (int i = 0; i < NG; i++) if (G[i]->zeruj) G[i]->zeruj();
    stan_bylo = st; dyst_bylo = w->st->jazda.dyst_mm; czas_bylo = w->st->czas_calk_ms;
    for (int i = 0; i < NG; i++) if (G[i]->krok) G[i]->krok(w);
}

const dod_fun_t *dod_nta(int k)
{
    for (int i = 0; i < NG && k >= 0; k -= G[i]->n_fun, i++)
        if (k < G[i]->n_fun) return &G[i]->fun[k];
    return 0;
}
const dod_fun_t *dod_fun(uint16_t id)
{
    const dod_fun_t *f;
    for (int k = 0; (f = dod_nta(k)) != 0; k++) if (f->id == id) return f;
    return 0;
}
bool dod_wartosc(uint16_t id, const fun_dane_t *d, char *b, int n)
{
    for (int i = 0; i < NG; i++)
        for (int k = 0; k < G[i]->n_fun; k++)
            if (G[i]->fun[k].id == id) {
                if (G[i]->wartosc && G[i]->wartosc(id, d, b, n)) return true;
                snprintf(b, (size_t)n, "--");
                return false;
            }
    snprintf(b, (size_t)n, "--");
    return false;
}
bool dod_rysuj(uint16_t id) { for (int i = 0; i < NG; i++) if (G[i]->rysuj && G[i]->rysuj(id)) return true; return false; }
bool dod_nakladka(void) { for (int i = 0; i < NG; i++) if (G[i]->nakladka && G[i]->nakladka()) return true; return false; }
bool dod_klawisz(int k, int s) { for (int i = 0; i < NG; i++) if (G[i]->klawisz && G[i]->klawisz(k, s)) return true; return false; }

/* ta sama tablica co wys_baro() w main.c (1100..450 hPa co 25), tu w cm i z dokladnoscia 1 Pa (nachylenie) */
int dod_wys_cm(int pa)
{
    static const int16_t t[27] = { -698, -502, -302, -97, 111, 323, 540, 762, 989, 1220, 1457, 1700, 1949, 2204, 2466,
                                   2735, 3012, 3297, 3591, 3894, 4206, 4530, 4865, 5213, 5574, 5951, 6344 };
    if (pa > 110000) pa = 110000;
    if (pa < 45001) pa = 45001;
    int d = 110000 - pa, i = d / 2500, r = d % 2500;
    return t[i] * 100 + (t[i + 1] - t[i]) * 100 * r / 2500;
}

static struct { char t[28]; uint8_t d; } kol[4];
static uint8_t kol_n;
void dod_alarm(const char *txt, int dzwiek)
{
    for (int i = 0; i < kol_n; i++) if (!strncmp(kol[i].t, txt, sizeof kol[i].t - 1)) return;
    if (kol_n >= 4) {                                      /* pelna: wazny (UWAGA) wypiera najstarsze przypomnienie */
        int i = 0;
        while (i < kol_n && kol[i].d == DOD_UWAGA) i++;
        if (dzwiek != DOD_UWAGA || i == kol_n) return;
        memmove(&kol[i], &kol[i + 1], sizeof kol[0] * (size_t)(3 - i));
        kol_n--;
    }
    snprintf(kol[kol_n].t, sizeof kol[0].t, "%s", txt);
    kol[kol_n++].d = (uint8_t)dzwiek;
}
bool dod_alarm_pop(char *txt, int n, int *dzwiek)
{
    if (!kol_n) return false;
    snprintf(txt, (size_t)n, "%s", kol[0].t); *dzwiek = kol[0].d;
    memmove(&kol[0], &kol[1], sizeof kol[0] * 3);
    kol_n--;
    return true;
}

bool dod_alarm_sam_dzwiek(int *dzwiek)
{
    for (int i = 0; i < kol_n; i++) if (!kol[i].t[0]) {
        *dzwiek = kol[i].d;
        memmove(&kol[i], &kol[i + 1], sizeof kol[0] * (size_t)(3 - i));
        kol_n--;
        return true;
    }
    return false;
}
void dod_alarm_wyczysc(void) { kol_n = 0; }

/* ---- zapis danych jazdy ---- slowa: magic, wersja, bajty danych, dystans, czas, dane..., suma */
#define ZAP_MAGIC 0x31444F44u
#define ZAP_NAGL 5
static uint32_t zap_suma(const uint32_t *b, int n) { uint32_t h = 2166136261u; for (int i = 0; i < n; i++) { h ^= b[i]; h *= 16777619u; } return h; }
static uint32_t zap_bajty(void) { uint32_t s = 0; for (int i = 0; i < NG; i++) for (int k = 0; k < G[i]->n_pam; k++) s += G[i]->pam[k].n; return s; }
int dod_zapis(uint32_t *b, int max, uint32_t wersja, const staty_t *st)
{
    uint32_t n = zap_bajty(); int sl = ZAP_NAGL + (int)((n + 3) / 4);
    if (sl + 1 > max) return 0;
    b[0] = ZAP_MAGIC; b[1] = wersja; b[2] = n; b[3] = st->jazda.dyst_mm; b[4] = st->czas_calk_ms; b[sl - 1] = 0;
    uint8_t *c = (uint8_t *)(b + ZAP_NAGL);
    for (int i = 0; i < NG; i++) for (int k = 0; k < G[i]->n_pam; k++) { memcpy(c, G[i]->pam[k].p, G[i]->pam[k].n); c += G[i]->pam[k].n; }
    b[sl] = zap_suma(b, sl);
    return sl + 1;
}
bool dod_odczyt(const uint32_t *b, int max, uint32_t wersja, const staty_t *st)
{
    uint32_t n = zap_bajty(); int sl = ZAP_NAGL + (int)((n + 3) / 4);
    if (sl + 1 > max || st->stan == ST_STOP || b[0] != ZAP_MAGIC || b[1] != wersja || b[2] != n || b[3] != st->jazda.dyst_mm
        || b[4] != st->czas_calk_ms || b[sl] != zap_suma(b, sl)) return false;
    const uint8_t *c = (const uint8_t *)(b + ZAP_NAGL);
    for (int i = 0; i < NG; i++) for (int k = 0; k < G[i]->n_pam; k++) { memcpy(G[i]->pam[k].p, c, G[i]->pam[k].n); c += G[i]->pam[k].n; }
    stan_bylo = st->stan; dyst_bylo = st->jazda.dyst_mm; czas_bylo = st->czas_calk_ms;   /* to ta sama jazda: bez zerowania */
    return true;
}

int dod_tekst(char *b, int n, int argc, char **argv)
{
    if (argc >= 2 && !strcmp(argv[1], "sym")) {
        if (argc >= 3 && !strcmp(argv[2], "stop")) { dod_sym.wl = dod_sym.proba = false; return snprintf(b, (size_t)n, "sym: koniec\n"); }
        if (argc >= 3 && !strcmp(argv[2], "proba")) { dod_sym.wl = false; dod_sym.proba = true; return snprintf(b, (size_t)n, "sym: proba, trening odlozony\n"); }
        if (!dod_sym.wl) dod_sym = (dod_sym_t){ true, true, 0, -1, -1, -1, 20000, 150, 0 };
        for (int i = 2; i < argc; i++) {
            char *r = strchr(argv[i], '=');
            if (!r) continue;
            int v = atoi(r + 1);
            *r = 0;
            if (!strcmp(argv[i], "v")) dod_sym.v10 = v;
            else if (!strcmp(argv[i], "hr")) dod_sym.hr = v;
            else if (!strcmp(argv[i], "p")) dod_sym.pwr = v;
            else if (!strcmp(argv[i], "k")) dod_sym.cad = v;
            else if (!strcmp(argv[i], "alt")) dod_sym.alt_cm = v;
            else if (!strcmp(argv[i], "wzn")) dod_sym.wzn_cm_s = v;
            else if (!strcmp(argv[i], "t")) dod_sym.temp10 = v;
        }
        return snprintf(b, (size_t)n, "sym: v10=%d hr=%d p=%d k=%d alt=%d wzn=%d t=%d\n", dod_sym.v10, dod_sym.hr, dod_sym.pwr,
                        dod_sym.cad, dod_sym.alt_cm, dod_sym.wzn_cm_s, dod_sym.temp10);
    }
    for (int i = 0; i < NG; i++)
        if (argc >= 2 && !strcmp(argv[1], G[i]->nazwa) && G[i]->tekst) return G[i]->tekst(b, n, argc - 2, argv + 2);
    return snprintf(b, (size_t)n, "dod sym v= hr= p= k= alt= wzn= t= | sym stop | przewin S | pokaz ID | moc | teren | asyst | ekran | rower\n");
}
