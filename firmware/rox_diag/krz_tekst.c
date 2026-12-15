/* krz_tekst.c - patrz krz_tekst.h. */
#include "krz_tekst.h"
#include "funkcje.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct { char *b; int n, k; } wy_t;
static void wy(wy_t *w, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
#include <stdarg.h>
static void wy(wy_t *w, const char *fmt, ...)
{
    if (w->k >= w->n - 1) return;
    va_list ap; va_start(ap, fmt);
    int r = vsnprintf(w->b + w->k, (size_t)(w->n - w->k), fmt, ap);
    va_end(ap);
    if (r > 0) w->k += r;
    if (w->k > w->n - 1) w->k = w->n - 1;
}

static const char *slowo(const char *s, char *d, int n)   /* nastepne slowo (spacje pomija), d = slowo */
{
    while (*s == ' ' || *s == '\t') s++;
    int i = 0;
    while (*s && *s != ' ' && *s != '\t') { if (i < n - 1) d[i++] = *s; s++; }
    d[i] = 0;
    return s;
}

static bool liczba(const char *s, long lo, long hi, long *v)
{
    if (!*s) return false;
    char *e; long x = strtol(s, &e, 10);
    if (*e || x < lo || x > hi) return false;
    *v = x; return true;
}

/* dlaczego sprawdzamy wszystko tutaj: licznik nie moze dostac ukladu, ktorego nie narysuje
 * (nieznana funkcja, pusty poziom) - wtedy jazda bez ekranu. Lepiej odmowic i powiedziec aplikacji dlaczego. */
const char *krz_blad(const krz_t *k)
{
    if (k->np == 0) return "brak poziomow";
    if (k->np > KRZ_MAXP) return "za duzo poziomow";
    if (k->start >= k->np) return "start poza ukladem";
    for (int i = 0; i < k->np; i++) {
        if (k->p[i].n == 0) return "pusty poziom";
        if (k->p[i].n > KRZ_MAXF) return "za duzo funkcji";
        if (k->wyb[i] >= k->p[i].n) return "wybor poza poziomem";
        for (int j = 0; j < k->p[i].n; j++) if (!fun_opis(k->p[i].f[j])) return "nieznana funkcja";
        if (memchr(k->p[i].nazwa, 0, sizeof k->p[i].nazwa) == 0) return "nazwa bez konca";
    }
    return 0;
}

static void wypisz(const krz_t *k, char zestaw, wy_t *w)
{
    wy(w, "start %u\nzestaw %c\n", k->start, zestaw ? zestaw : '?');
    for (int i = 0; i < k->np; i++) {
        wy(w, "poziom %u ", k->wyb[i]);
        for (int j = 0; j < k->p[i].n; j++) wy(w, j ? ",%u" : "%u", k->p[i].f[j]);
        wy(w, " %s\n", k->p[i].nazwa);
    }
    wy(w, "OK %u poziomow\n", k->np);
}

int krz_tekst(krz_t *akt, krz_tekst_t *t, const char *linia, char *out, int n, bool *zapisz)
{
    wy_t w = { out, n, 0 };
    char s0[12], s1[12], s2[16], s3[64];
    *zapisz = false;
    if (n > 0) out[0] = 0;
    const char *r = slowo(linia, s0, sizeof s0);
    if (!strcmp(s0, "funkcje")) {
        int i = 0;
        for (const fun_opis_t *f; (f = fun_nty(i)) != 0; i++) wy(&w, "%u;%s;%s\n", f->id, f->nazwa, f->jedn);
        wy(&w, "OK %d\n", i);
        return w.k;
    }
    if (strcmp(s0, "krz")) { wy(&w, "BLAD nieznane polecenie\n"); return w.k; }
    r = slowo(r, s1, sizeof s1);
    if (!s1[0]) { wypisz(akt, t->zestaw, &w); return w.k; }
    if (!strcmp(s1, "nowy")) {
        t->rob = *akt;                                   /* przyciski i zawijanie zostaja jak byly */
        t->rob.np = 0; t->rob.start = 0; t->rob.akt = 0;
        memset(t->rob.p, 0, sizeof t->rob.p); memset(t->rob.wyb, 0, sizeof t->rob.wyb);
        t->jest = true;
        wy(&w, "OK nowy\n");
    } else if (!strcmp(s1, "poziom")) {
        long wyb;
        r = slowo(r, s2, sizeof s2);
        r = slowo(r, s3, sizeof s3);
        while (*r == ' ' || *r == '\t') r++;            /* reszta linii = nazwa (moze miec spacje) */
        if (!t->jest) wy(&w, "BLAD najpierw krz nowy\n");
        else if (t->rob.np >= KRZ_MAXP) wy(&w, "BLAD max %d poziomow\n", KRZ_MAXP);
        else if (!liczba(s2, 0, KRZ_MAXF - 1, &wyb)) wy(&w, "BLAD WYB\n");
        else if (!*r) wy(&w, "BLAD brak nazwy\n");
        else if (strlen(r) > sizeof t->rob.p[0].nazwa - 1) wy(&w, "BLAD nazwa max %d B\n", (int)sizeof t->rob.p[0].nazwa - 1);
        else {
            krz_poziom_t p; memset(&p, 0, sizeof p);
            char *sv, *id = strtok_r(s3, ",", &sv);
            const char *blad = 0;
            for (; id; id = strtok_r(0, ",", &sv)) {   /* przy bledzie id zostaje na zlym numerze (do komunikatu) */
                long v;
                if (p.n >= KRZ_MAXF) { blad = "za duzo funkcji"; break; }
                if (!liczba(id, 1, 65535, &v) || !fun_opis((uint16_t)v)) { blad = "nieznana funkcja"; break; }
                p.f[p.n++] = (uint16_t)v;
            }
            if (!blad && p.n == 0) blad = "brak funkcji";
            if (!blad && wyb >= p.n) blad = "WYB poza poziomem";
            if (blad) wy(&w, "BLAD %s%s%s\n", blad, id ? " " : "", id ? id : "");
            else {
                strcpy(p.nazwa, r);
                t->rob.wyb[t->rob.np] = (uint8_t)wyb;
                t->rob.p[t->rob.np++] = p;
                wy(&w, "OK poziom %u\n", t->rob.np);
            }
        }
    } else if (!strcmp(s1, "start")) {
        long v;
        r = slowo(r, s2, sizeof s2);
        if (!t->jest) wy(&w, "BLAD najpierw krz nowy\n");
        else if (!liczba(s2, 0, KRZ_MAXP - 1, &v)) wy(&w, "BLAD N\n");
        else { t->rob.start = (uint8_t)v; wy(&w, "OK start %ld\n", v); }
    } else if (!strcmp(s1, "zestaw")) {
        r = slowo(r, s2, sizeof s2);
        char z = s2[0];
        if ((z != 'A' && z != 'B' && z != 'C') || s2[1]) wy(&w, "BLAD zestaw A, B albo C\n");
        else if (t->jest) { krz_zestaw(&t->rob, z); t->zestaw = z; wy(&w, "OK zestaw %c (w ukladzie roboczym)\n", z); }
        else { krz_zestaw(akt, z); t->zestaw = z; *zapisz = true; wy(&w, "OK zestaw %c\n", z); }
    } else if (!strcmp(s1, "zapisz")) {
        const char *b = t->jest ? krz_blad(&t->rob) : "najpierw krz nowy";
        if (b) wy(&w, "BLAD %s\n", b);
        else {
            *akt = t->rob;
            akt->akt = akt->start;                      /* nowy uklad: od poziomu domowego */
            t->jest = false; *zapisz = true;
            wy(&w, "OK zapisano %u poziomow\n", akt->np);
        }
    } else if (!strcmp(s1, "domyslne")) {
        krz_domyslne(akt); t->jest = false; t->zestaw = 'A'; *zapisz = true;
        wy(&w, "OK domyslne\n");
    } else wy(&w, "BLAD krz: nowy|poziom|start|zestaw|zapisz|domyslne\n");
    return w.k;
}
