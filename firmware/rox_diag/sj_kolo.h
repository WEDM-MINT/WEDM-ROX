/* obwody kolejnych rozmiarow kol. Osobna grupa na koncu, bo numer nastawy = miejsce w zapisie we flash;
 * pierwsze trzy (700C, 29", 24") stoja w SJ_LISTA. Numer kola -> nastawa: SJ_KOLO_NR. */
#define SJ_LISTA_KOLO(X) \
    X(KOLO_275, "kolo_275", "mm", "obwod 27,5\"", KOLO_MIN, KOLO_MAX, 2193) \
    X(KOLO_26,  "kolo_26",  "mm", "obwod 26\"",   KOLO_MIN, KOLO_MAX, 2091) \
    X(KOLO_20,  "kolo_20",  "mm", "obwod 20\"",   KOLO_MIN, KOLO_MAX, 1555) \
    X(KOLO_32,  "kolo_32",  "mm", "obwod 32\"",   KOLO_MIN, KOLO_MAX, 2538) \
    X(KOLO_18,  "kolo_18",  "mm", "obwod 18\"",   KOLO_MIN, KOLO_MAX, 1395) \
    X(KOLO_16,  "kolo_16",  "mm", "obwod 16\"",   KOLO_MIN, KOLO_MAX, 1238)
