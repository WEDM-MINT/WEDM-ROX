/* dzwieki z menu. Osobna grupa na koncu, bo numer nastawy = miejsce w zapisie we flash.
 * Fabrycznie cisza (po wgraniu dzwiek domyslnie wylaczony); wybor uzytkownika zostaje w pamieci. */
#define SJ_LISTA_DZWIEK(X) \
    X(DZW_GLOS, "dzw_glos", "", "glosnosc dzwiekow: 0 = wylaczone, 5 = najglosniej (alarm wypadku zawsze pelny)", 0, 5, 0) \
    X(DZW_RODZ, "dzw_rodz", "", "dzwiek przyciskow: 0 pik 1 klik 2 niski 3 podwojny 4 w gore 5 w dol 6 rozne (kazdy przycisk inny)", 0, 6, 0)
