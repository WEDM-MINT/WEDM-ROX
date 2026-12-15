"""Utrwalanie programu w liczniku: zeby po calkowitym zaniku zasilania bootloader przyjal go bez paczki.

 Logika czysta (bez USB), testy: firmware/rox_diag/testy/test_utrwal.py.

Po co: `rox wgraj` zapisuje program prosto we flash i ustawia GPREGRET2 = 0xA9, wiec bootloader raz
pomija CRC. Po zaniku zasilania (power-on reset) GPREGRET2 jest zerowy, bootloader liczy CRC i porownuje
z ustawieniami DFU (strona 0xFF000 + kopia 0xFE000), ktore zostaly po ostatniej paczce - nie zgadza sie
i licznik staje na ekranie Firmware Update.

Dlaczego NIE poprawiamy ustawien z programu:
  - nrf_bootloader_flash_protect: ACL (0x4001E800) blokuje zapis 0xE4000..0xFEFFF,
    a wiec takze kopie ustawien 0xFE000 (odczytane z zywego licznika: ACL[1] = 0xE4000 + 0x1A000,
    ACL[2] = 0xE4000 + 0x1B000, PERM 2 = zapis zabroniony). Strona glowna 0xFF000 jest wolna.
  - nrf_dfu_settings_init: gdy obie strony sa wazne, a pola 4..0x58 i 0x5C..0x15C sie roznia,
    bootloader bierze KOPIE i nadpisuje nia strone glowna. Zmiana samej strony glownej
    cofnelaby sie przy nastepnym starcie.
  - app_is_valid: bank_0.bank_code (struct+0x20) musi byc 1, a CRC-32 liczony jest od adresu
    0x31000 (koniec SoftDevice z 0x3008, zaokraglony do strony) na dlugosci bank_0.image_size
    (struct+0x18) i porownywany z bank_0.image_crc (struct+0x1C). Nic wiecej.
Wniosek: zamiast zmieniac ustawienia, dopasowujemy OBRAZ do ustawien. CRC-32 jest liniowy, wiec cztery
bajty w nieuzywanym slocie tablicy wektorow (indeks 8, offset 0x20 - "Reserved" w Cortex-M, procesor
ani SoftDevice ich nie czytaja) da sie dobrac tak, by CRC pierwszych image_size bajtow wyszedl dokladnie
taki, jak zapisany w ustawieniach. Bootloader nie widzi roznicy miedzy takim obrazem a paczka.
"""
import struct
import zlib

SETTINGS_MAIN = 0xFF000       # strona ustawien DFU (zapis z programu mozliwy, ale bootloader go cofa)
SETTINGS_BACKUP = 0xFE000     # kopia (MBR params page), chroniona ACL
SETTINGS_LEN = 92             # 23 slowa, tyle pokrywa CRC (bez slowa 0)
APP_BASE = 0x31000
SLOT = 0x20                   # offset w obrazie: wektor "Reserved" nr 8
SLOT_ZAKRES = (0x1C, 0x2C)    # cztery zarezerwowane wektory (7..10), w budowanym obrazie same zera


class UtrwalError(Exception):
    pass


def settings_crc(raw):
    """CRC strony ustawien: CRC-32 slow 1..22 (88 bajtow od offsetu 4)."""
    return zlib.crc32(bytes(raw[4:SETTINGS_LEN])) & 0xFFFFFFFF


def parse_settings(raw):
    if len(raw) < SETTINGS_LEN:
        raise UtrwalError("za krotkie ustawienia: %d B" % len(raw))
    w = struct.unpack_from("<23I", raw, 0)
    return {"crc": w[0], "version": w[1], "app_version": w[2], "bl_version": w[3],
            "image_size": w[6], "image_crc": w[7], "bank_code": w[8], "sd_size": w[13]}


def settings_ok(raw):
    """(True, "") gdy bootloader uzna ustawienia za wazne i pokazujace poprawna aplikacje; inaczej (False, powod)."""
    s = parse_settings(raw)
    if s["crc"] == 0xFFFFFFFF:
        return False, "strona pusta (0xFFFFFFFF)"
    if s["crc"] != settings_crc(raw):
        return False, "CRC ustawien nie zgadza sie (%08X, liczone %08X)" % (s["crc"], settings_crc(raw))
    if s["version"] != 1:
        return False, "settings_version %d (oczekiwano 1)" % s["version"]
    if s["bank_code"] != 1:
        return False, "bank_0.bank_code %d (oczekiwano 1 = VALID_APP)" % s["bank_code"]
    if s["image_size"] < 0x100 or s["image_size"] > 0xB3000:
        return False, "image_size %d poza zakresem" % s["image_size"]
    if s["image_crc"] in (0, 0xFFFFFFFF):
        return False, "image_crc %08X" % s["image_crc"]
    return True, ""


def settings_with_image(raw, size, crc, app_version=None):
    """Kopia ustawien (92 B) z nowym obrazem aplikacji: image_size, image_crc, (app_version) i przeliczony CRC.

    To ta sama operacja, ktora robi build_pkg.py dla paczki; reszta slow (bank_code, sd_size, wersje) zostaje.
    """
    s = bytearray(raw[:SETTINGS_LEN])
    if s[32:36] != struct.pack("<I", 1):
        raise UtrwalError("bank_0.bank_code != VALID_APP")
    if app_version is not None:
        struct.pack_into("<I", s, 2 * 4, app_version)
    struct.pack_into("<I", s, 6 * 4, size)
    struct.pack_into("<I", s, 7 * 4, crc)
    struct.pack_into("<I", s, 0, settings_crc(s))
    return bytes(s)


def wybierz_cel(main, backup):
    """Z odczytanych stron (92 B kazda) -> (image_size, image_crc), do ktorych dopasowac obraz.

    Wymagamy, zeby obie strony byly wazne i zgodne: gdy sie roznia, bootloader wybierze kopie,
    a my nie wiemy na pewno, ktora - lepiej przerwac niz zgadywac.
    """
    for nazwa, raw in (("glowna 0xFF000", main), ("kopia 0xFE000", backup)):
        ok, why = settings_ok(raw)
        if not ok:
            raise UtrwalError("strona ustawien %s: %s" % (nazwa, why))
    a, b = parse_settings(main), parse_settings(backup)
    for k in ("image_size", "image_crc", "bank_code", "version"):
        if a[k] != b[k]:
            raise UtrwalError("strona glowna i kopia roznia sie w polu %s (%X / %X)" % (k, a[k], b[k]))
    return a["image_size"], a["image_crc"]


def _rozwiaz(cols, need):
    """Znajdz x (32 bity), dla ktorego XOR kolumn cols[k] po ustawionych bitach x daje need (GF(2))."""
    baza = []                       # (wektor, maska kombinacji)
    for k, c in enumerate(cols):
        v, m = c, 1 << k
        for bv, bm in baza:
            if v ^ bv < v:
                v ^= bv
                m ^= bm
        if v:
            baza.append((v, m))
            baza.sort(reverse=True)
    x, v = 0, need
    for bv, bm in baza:
        if v ^ bv < v:
            v ^= bv
            x ^= bm
    if v:
        raise UtrwalError("nie da sie dobrac bajtow (macierz osobliwa)")
    return x


def fix_crc(obraz, size, cel, slot=SLOT):
    """Zwraca kopie obrazu, w ktorej CRC-32 pierwszych `size` bajtow == cel.

    Cztery bajty od `slot` sa nadpisywane. Obraz krotszy niz size jest dopelniany 0xFF (bootloader liczy
    CRC po image_size bajtach z flasha, wiec dopelnienie musi tam byc zapisane).
    """
    img = bytearray(obraz)
    if len(img) < size:
        img += b"\xFF" * (size - len(img))
    if slot + 4 > size:
        raise UtrwalError("slot poza pierwszymi image_size bajtami")
    img[slot:slot + 4] = b"\0\0\0\0"
    baza = zlib.crc32(bytes(img[:size])) & 0xFFFFFFFF
    cols = []
    for k in range(32):
        t = bytearray(img[:size])
        t[slot + k // 8] ^= 1 << (k % 8)
        cols.append((zlib.crc32(bytes(t)) & 0xFFFFFFFF) ^ baza)
    x = _rozwiaz(cols, (cel & 0xFFFFFFFF) ^ baza)
    img[slot:slot + 4] = struct.pack("<I", x)
    if zlib.crc32(bytes(img[:size])) & 0xFFFFFFFF != cel & 0xFFFFFFFF:
        raise UtrwalError("wewnetrzny blad: CRC po dopasowaniu sie nie zgadza")
    return bytes(img)


def sprawdz_obraz(obraz):
    """Obraz z budowy: slot musi byc w nieuzywanych wektorach (same zera), inaczej ktos zmienil startup."""
    if len(obraz) < 0x40:
        raise UtrwalError("obraz za krotki")
    a, b = SLOT_ZAKRES
    if any(obraz[a:b]):
        raise UtrwalError("wektory 7..10 (offset 0x1C-0x2B) nie sa zerowe - startup sie zmienil, "
                          "slot na dopasowanie CRC trzeba wskazac na nowo (utrwal.py SLOT)")


def flash_ok(flash, size, cel):
    """Czy bootloader zgodzi CRC: flash = bajty od 0x31000, co najmniej size."""
    return len(flash) >= size and zlib.crc32(bytes(flash[:size])) & 0xFFFFFFFF == cel & 0xFFFFFFFF
