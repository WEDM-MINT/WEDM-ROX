/* nastawy grupy "asyst": wiersze X(ID, nazwa, jednostka, opis, min, max, fabryczna) jak w strojenie.h, najwyzej 8 */
#define SJ_LISTA_ASYST(X) \
    X(ASY_WL, "asy_wl", "", "asystent: wlaczniki, suma: 1 pauza, 2 bateria, 4 czujniki", 0, 7, 0) \
    X(ASY_PICIE, "asy_pic", "min", "asystent: picie co tyle minut jazdy (0 = wylaczone)", 0, 120, 0) \
    X(ASY_JEDZ, "asy_jedz", "min", "asystent: jedzenie co tyle minut jazdy (0 = wylaczone)", 0, 180, 0) \
    X(ASY_KM, "asy_km", "km", "asystent: napis co tyle km: srednia z odcinka i czas (0 = wylaczone)", 0, 100, 0) \
    X(ASY_HR, "asy_hr", "bpm", "asystent: alarm za wysokiego tetna od tej wartosci (0 = wylaczone)", 0, 230, 0) \
    X(ASY_MOC, "asy_moc", "W", "asystent: alarm, gdy moc (srednia 3 s) ponad tym przez 30 s (0 = wylaczone)", 0, 2500, 0) \
    X(ASY_KAD, "asy_kad", "obr/min", "asystent: alarm za niskiej kadencji pod obciazeniem (0 = wylaczone)", 0, 120, 0) \
    X(ASY_KOLO, "asy_kolo", "0,1 %", "asystent: napis, gdy obwod kola z GPS rozni sie od ustawionego o wiecej (0 = wylaczone)", 0, 200, 0)
