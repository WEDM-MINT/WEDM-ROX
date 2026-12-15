#!/bin/bash
# Testy logiki firmware na PC (gcc hosta) i build dla licznika.
# "gcc ... && test" pod set -e nie zatrzymywalo skryptu, gdy gcc padl - stad "|| exit 1" w kazdym wierszu
set -e
cd "$(dirname "$(realpath "$0")")"
T=$(mktemp -d)
DOD="dodatki.c dod_moc.c dod_teren.c dod_asyst.c dod_ekran.c dod_rower.c testy/rys_pusty.c ikony.c"   # w linii musza byc tez staty.c i strojenie.c
gcc -Wall -Wextra -Werror -O1 -o "$T/t_spd" testy/test_ant_spd.c ant_spd.c && "$T/t_spd" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_cad" testy/test_ant_cad.c ant_cad.c && "$T/t_cad" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_pwr" testy/test_ant_pwr.c ant_pwr.c && "$T/t_pwr" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_cal" testy/test_ant_pwr_cal.c ant_pwr_cal.c && "$T/t_cal" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_sj" testy/test_strojenie.c strojenie.c && "$T/t_sj" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_aw" strojenie.c testy/test_autowyl.c autowyl.c && "$T/t_aw" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_tz" strojenie.c testy/test_tren_zap.c tren_zap.c staty.c && "$T/t_tz" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_akc" strojenie.c testy/test_akcel.c akcel.c -lm && "$T/t_akc" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_jas" testy/test_jasnosc.c jasnosc.c && "$T/t_jas" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_tel" testy/test_tel.c tel.c && "$T/t_tel" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_czas" testy/test_czas.c czas.c && "$T/t_czas" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_bcsc" testy/test_ble_csc.c ble_csc.c ant_spd.c ant_cad.c && "$T/t_bcsc" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_bcps" testy/test_ble_cps.c ble_cps.c ant_spd.c ant_cad.c && "$T/t_bcps" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_spw" testy/test_spd_wlasny.c spd_wlasny.c ant_spd.c ble_csc.c ant_cad.c strojenie.c && "$T/t_spw" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -include testy/czujniki_testowe.h -o "$T/t_lcz" testy/test_lista_czuj.c lista_czuj.c && "$T/t_lcz" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_rola" testy/test_ble_rola.c ble_rola.c czujnik.c && "$T/t_rola" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_czj" testy/test_czujnik.c czujnik.c && "$T/t_czj" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_bat" testy/test_bat.c bat.c && "$T/t_bat" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_chg" testy/test_ladowanie.c ladowanie.c && "$T/t_chg" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_nav" testy/test_nav.c nav.c kolo.c && "$T/t_nav" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_kolo" testy/test_kolo.c kolo.c strojenie.c && "$T/t_kolo" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_pil" testy/test_pilot.c pilot.c nav.c kolo.c && "$T/t_pil" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_actl" testy/test_ant_ctrl.c ant_ctrl.c pilot.c nav.c kolo.c && "$T/t_actl" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_st" strojenie.c testy/test_staty.c staty.c && "$T/t_st" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_krz" strojenie.c testy/test_krzyz.c krzyz.c funkcje.c $DOD staty.c strefy.c -lm && "$T/t_krz" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_kt" strojenie.c testy/test_krz_tekst.c krz_tekst.c krz_zapis.c krzyz.c funkcje.c $DOD staty.c strefy.c -lm && "$T/t_kt" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_ob" testy/test_obraz_ble.c obraz_ble.c && "$T/t_ob" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_bg" testy/test_bootguard.c bootguard.c && "$T/t_bg" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_ik" testy/test_ikona.c ikona.c ikony.c && "$T/t_ik" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_fw" strojenie.c testy/test_fun_wyglad.c fun_wyglad.c funkcje.c $DOD staty.c strefy.c -lm && "$T/t_fw" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_str" testy/test_strefy.c strefy.c && "$T/t_str" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_rdr" testy/test_radar.c radar.c && "$T/t_rdr" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -o "$T/t_wsk" strojenie.c testy/test_wskaznik.c wskaznik.c krzyz.c funkcje.c $DOD staty.c strefy.c -lm && "$T/t_wsk" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
[ ! -f testy/test_dod_moc.c ] || { gcc -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -I. -o "$T/t_d_moc" testy/test_dod_moc.c funkcje.c $DOD staty.c strojenie.c strefy.c -lm && "$T/t_d_moc"; } || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
[ ! -f testy/test_dod_teren.c ] || { gcc -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -I. -o "$T/t_d_teren" testy/test_dod_teren.c funkcje.c $DOD staty.c strojenie.c strefy.c -lm && "$T/t_d_teren"; } || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
[ ! -f testy/test_dod_asyst.c ] || { gcc -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -I. -o "$T/t_d_asyst" testy/test_dod_asyst.c funkcje.c $DOD staty.c strojenie.c strefy.c -lm && "$T/t_d_asyst"; } || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
[ ! -f testy/test_dod_ekran.c ] || { gcc -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -I. -o "$T/t_d_ekran" testy/test_dod_ekran.c funkcje.c $DOD staty.c strojenie.c strefy.c -lm && "$T/t_d_ekran"; } || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
[ ! -f testy/test_dod_rower.c ] || { gcc -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -I. -o "$T/t_d_rower" testy/test_dod_rower.c funkcje.c $DOD staty.c strojenie.c strefy.c -lm && "$T/t_d_rower"; } || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
gcc -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -I. -o "$T/t_dodatki" testy/test_dodatki.c funkcje.c $DOD staty.c strojenie.c strefy.c -lm && "$T/t_dodatki" || { echo "BLAD: test nie skompilowany albo nie przeszedl"; exit 1; }
python3 -I testy/test_paczka.py || { echo "BLAD: test_paczka"; exit 1; }
python3 -I testy/test_utrwal.py
rm -rf "$T"
make -s >/dev/null 2>&1 || { echo "BLAD: make firmware"; exit 1; }
echo "firmware: build OK"
