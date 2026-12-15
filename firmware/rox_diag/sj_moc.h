/* nastawy grupy "moc": wiersze X(ID, nazwa, jednostka, opis, min, max, fabryczna) jak w strojenie.h, najwyzej 8 */
#define SJ_LISTA_MOC(X) \
    X(MOC_WAGA, "moc_waga", "kg", "waga kolarza (kalorie z tetna, W/kg)", 30, 200, 75) \
    X(MOC_WIEK, "moc_wiek", "lat", "wiek (kalorie z tetna)", 10, 100, 40) \
    X(MOC_PLEC, "moc_plec", "", "plec: 0 = mezczyzna, 1 = kobieta (kalorie z tetna)", 0, 1, 0) \
    X(MOC_WPRIM, "moc_wprim", "J", "W' - zapas sil ponad progiem (FTP), w dzulach", 1000, 60000, 20000) \
    X(MOC_FTP_PODP, "moc_ftp_podp", "", "po jezdzie podpowiedz nowego FTP (95 % najlepszych 20 min), 0 = wylaczona", 0, 1, 0) \
    X(MOC_HR_SPOCZ, "moc_hr_spocz", "bpm", "tetno spoczynkowe (obciazenie TRIMP)", 30, 100, 60)
