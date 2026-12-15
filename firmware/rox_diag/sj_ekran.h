/* nastawy grupy "ekran": wiersze X(ID, nazwa, jednostka, opis, min, max, fabryczna) jak w strojenie.h, najwyzej 8 */
#define SJ_LISTA_EKRAN(X) \
    X(EK_CEL_KM, "cel_km", "km", "cel dystansu: ile zostalo i godzina dojazdu (0 = brak celu)", 0, 2000, 0) \
    X(EK_CEL_V, "cel_v", "0,1 km/h", "cel sredniej: partner jedzie tyle, pole pokazuje minuty przed/za (0 = brak)", 0, 500, 0) \
    X(EK_INT_PRACA, "int_praca", "s", "interwaly: czas pracy (start/stop: OK dlugo na ekranie interwalow)", 1, 3600, 30) \
    X(EK_INT_ODP, "int_odp", "s", "interwaly: czas odpoczynku (0 = bez odpoczynku)", 0, 3600, 30) \
    X(EK_INT_POWT, "int_powt", "", "interwaly: liczba powtorzen", 1, 99, 8)
