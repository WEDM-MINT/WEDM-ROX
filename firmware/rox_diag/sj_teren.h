/* nastawy grupy "teren": wiersze X(ID, nazwa, jednostka, opis, min, max, fabryczna) jak w strojenie.h, najwyzej 8 */
#define SJ_LISTA_TEREN(X) \
    X(PODJ_WYNIK, "podj_wynik","",  "podjazd: prog wyniku = dlugosc m x nachylenie % (0 = bez wykrywania; ClimbPro: 1500 wszystkie, 3500 srednie, 8000 duze)", 0, 64000, 1500) \
    X(PODJ_NAKL, "podj_nakl", "",   "podjazd: nakladka z danymi na caly ekran na czas podjazdu (0 = nie, 1 = tak)", 0, 1, 0) \
    X(PODJ_START, "podj_start","0,1 %", "podjazd: zaczyna sie od takiego nachylenia (ClimbPro: 3 %)", 10, 100, 30) \
    X(LOD_PROG, "lod_prog", "0,1 C", "ostrzezenie o mozliwym oblodzeniu od tej temperatury (0 = wylaczone); termometr jest w obudowie", 0, 100, 0) \
    X(ZACHOD_MIN, "zachod_min","min", "ostrzezenie tyle minut przed zachodem slonca (0 = wylaczone)", 0, 180, 0)
