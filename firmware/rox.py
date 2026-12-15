#!/usr/bin/env python3
"""rox - sterowanie licznikiem Sigma ROX 11.1 z naszym programem (ROX WEDM) przez USB.

Po co: wgrywanie i testowanie programu bez klikania na liczniku.
Licznik z programem v0.2+ jest portem szeregowym CDC
(/dev/serial/by-id/usb-WEDM_ROX_WEDM_*). Opis polecen: `rox pomoc`.

Uzycie:
  rox stan | ekran | pomoc | wersja | klik ok | jasnosc 40 | ...   (dowolne polecenie licznika)
  rox zrzut [plik.png]       zrzut ekranu z pamieci licznika (bez kamery), powiekszony x3
  rox wgraj [plik.bin] [--bez-utrwalenia]   nowa wersja programu przez kabel (domyslnie rox_diag/build/rox_diag.bin);
                             obraz jest dopasowany do ustawien DFU, wiec przetrwa zanik zasilania
  rox utrwal                 sprawdz (tylko odczyt), czy po zaniku zasilania bootloader przyjmie program z flasha
  rox czekaj [s]             czekaj, az licznik pojawi sie na USB
  rox port                   pokaz port

Bez kabla: gdy licznika nie ma na USB albo z `--ble` (albo ROX_BLE=1) rox laczy sie przez
Bluetooth (usluga 6c1f0001, polecenie 0x30 + linia, odpowiedz z 6c1f0006). Dzialaja te same polecenia tekstowe
i `rox wgraj` (obraz kawalkami 0x31, ok. 30 s); `zrzut` tylko przez kabel. Licznik przyjmuje JEDNO polaczenie
telefonu/PC - gdy aplikacja ROX RIDE jest polaczona, PC sie nie polaczy (zamknij aplikacje).
"""
import glob
import os
import select
import sys
import termios
import time
import tty
import zlib

sys.path.insert(0, os.path.dirname(os.path.realpath(__file__)))
import utrwal  # noqa: E402

HERE = os.path.dirname(os.path.realpath(__file__))
DEFAULT_BIN = os.path.join(HERE, "rox_diag", "build", "rox_diag.bin")


def find_port():
    p = sorted(glob.glob("/dev/serial/by-id/usb-WEDM_ROX_WEDM_*"))
    return p[0] if p else None


def wait_port(timeout):
    t0 = time.time()
    while time.time() - t0 < timeout:
        p = find_port()
        if p:
            time.sleep(0.3)
            return p
        time.sleep(0.2)
    return None


class Rox:
    def __init__(self, port=None):
        self.port = port or find_port()
        if not self.port:
            sys.exit("BLAD: licznika nie ma na USB (program ROX WEDM v0.2+ i kabel?)")
        self.fd = os.open(self.port, os.O_RDWR | os.O_NOCTTY)
        tty.setraw(self.fd)
        a = termios.tcgetattr(self.fd)
        a[2] |= termios.CLOCAL | termios.CREAD
        termios.tcsetattr(self.fd, termios.TCSANOW, a)
        termios.tcflush(self.fd, termios.TCIOFLUSH)
        self.buf = b""

    def close(self):
        os.close(self.fd)

    def write(self, data):
        mv = memoryview(data)
        while mv:
            n = os.write(self.fd, mv[:4096])
            mv = mv[n:]

    def _fill(self, timeout):
        r, _, _ = select.select([self.fd], [], [], timeout)
        if not r:
            return False
        try:
            d = os.read(self.fd, 65536)
        except OSError:
            return False
        if not d:
            return False
        self.buf += d
        return True

    def readline(self, timeout=5.0):
        t0 = time.time()
        while b"\n" not in self.buf:
            if time.time() - t0 > timeout or not self._fill(max(0.0, timeout - (time.time() - t0))):
                if b"\n" not in self.buf:
                    raise TimeoutError("brak odpowiedzi licznika")
        line, self.buf = self.buf.split(b"\n", 1)
        return line.decode("utf-8", "replace")   # nazwy funkcji i poziomow w UTF-8

    def readn(self, n, timeout=10.0):
        t0 = time.time()
        while len(self.buf) < n:
            if time.time() - t0 > timeout or not self._fill(1.0) and time.time() - t0 > timeout:
                raise TimeoutError("niepelne dane (%d/%d)" % (len(self.buf), n))
        d, self.buf = self.buf[:n], self.buf[n:]
        return d

    def cmd(self, line, timeout=5.0):
        self.write((line + "\n").encode())
        out = []
        while True:
            ln = self.readline(timeout)
            if ln == ".":
                return out
            out.append(ln)


SVC = "6c1f0001-8d5a-4e2b-9c3a-2f7d1a4b5e60"
RX = "6c1f0002-8d5a-4e2b-9c3a-2f7d1a4b5e60"
KONS = "6c1f0006-8d5a-4e2b-9c3a-2f7d1a4b5e60"
KAWALEK = 194          # 0x31 + 4 B przesuniecia + 194 = 199 = max_len charakterystyki 0002


class RoxBle:
    """Ten sam interfejs co Rox (cmd), ale przez Bluetooth. bleak dziala w osobnym watku z petla asyncio."""

    def __init__(self, czekaj=25):
        import asyncio
        import threading
        self.asyncio = asyncio
        self.loop = asyncio.new_event_loop()
        threading.Thread(target=self.loop.run_forever, daemon=True).start()
        self.buf = b""                 # zgodnosc z read_words (czysci bufor przy ponowieniu)
        self.c = self._run(self._polacz(czekaj), czekaj + 30)

    def _run(self, coro, t):
        return self.asyncio.run_coroutine_threadsafe(coro, self.loop).result(t)

    async def _polacz(self, czekaj):
        from bleak import BleakClient, BleakScanner
        d = await BleakScanner.find_device_by_filter(
            lambda d, a: SVC in [u.lower() for u in a.service_uuids], timeout=czekaj)
        if not d:
            raise ConnectionError("licznika nie widac przez Bluetooth (radio wlaczone? aplikacja telefonu polaczona?)")
        c = BleakClient(d)
        await c.connect()
        return c

    async def _cmd(self, line):
        await self.c.write_gatt_char(RX, b"\x30" + line.encode("utf-8"), response=True)
        out = b""
        for _ in range(64):
            p = await self.c.read_gatt_char(KONS)
            out += bytes(p[1:])
            if not p[0] & 1:
                break
        return out

    def cmd(self, line, timeout=10.0):
        txt = self._run(self._cmd(line), timeout + 20).decode("utf-8", "replace")
        lines = txt.split("\n")
        while lines and lines[-1] in ("", "."):
            lines.pop()
        return lines

    async def _kawalki(self, data, od, ile):
        # bez odpowiedzi (kilka kawalkow na odstep polaczenia); kolejnosc pilnuje licznik (obraz_ble.c),
        # a po kazdej porcji PC pyta "bwgraj stan" i wysyla dalej od miejsca, ktore licznik naprawde ma
        for off in range(od, min(len(data), od + ile * KAWALEK), KAWALEK):
            await self.c.write_gatt_char(RX, b"\x31" + off.to_bytes(4, "little") + data[off:off + KAWALEK], response=False)

    def kawalki(self, data, od=0):
        got, t0 = od, time.time()
        while got < len(data):
            self._run(self._kawalki(data, got, 40), 120)
            st = self.cmd("bwgraj stan")[0]
            nowy = int(st.split("got=")[1].split()[0])
            if nowy <= got:
                raise IOError("licznik nic nie przyjal: " + st)
            got = nowy
            print("  %3d %%  %d B/s" % (100 * got // len(data), (got - od) / max(0.1, time.time() - t0)), flush=True)
        return got

    def close(self):
        try:
            self._run(self.c.disconnect(), 10)
        except Exception:
            pass
        self.loop.call_soon_threadsafe(self.loop.stop)


BLE = False            # ustawiane w main(): --ble, ROX_BLE=1 albo brak licznika na USB


def polacz():
    return RoxBle() if BLE else Rox()


def zrzut(path):
    from PIL import Image
    r = Rox()
    r.write(b"zrzut\n")
    hdr = r.readline()
    _, w, h, n = hdr.split()
    w, h, n = int(w), int(h), int(n)
    raw = r.readn(n)
    r.readline()
    assert r.readline() == "."
    r.close()
    img = Image.new("RGB", (w, h))
    px = img.load()
    for y in range(h):
        for x in range(w):
            v = raw[2 * (y * w + x)] | (raw[2 * (y * w + x) + 1] << 8)
            # panel BGR: bity 15-11 = niebieski, 4-0 = czerwony (main.c, makro BGR)
            px[x, y] = ((v & 31) * 255 // 31, ((v >> 5) & 63) * 255 // 63, (v >> 11) * 255 // 31)
    img = img.resize((w * 3, h * 3), Image.NEAREST)
    img.save(path)
    print(path)


def read_words(r, addr, n):
    """Odczyt n slow z pamieci licznika poleceniem peek (tylko odczyt), po 64 slowa.

    Odpowiedz jest sprawdzana ostroznie (adres i liczba linii), a zepsuta porcja czytana od nowa:
     zdarzyla sie zlamana linia w strumieniu (port dzielony z innymi narzedziami)."""
    import re
    out = bytearray()
    while n > 0:
        k = min(64, n)
        for proba in range(4):
            lines = r.cmd("peek %X %d" % (addr, k))
            if lines and lines[0].startswith("BLAD"):
                raise utrwal.UtrwalError("peek %X: %s" % (addr, lines[0]))
            ok = len(lines) == k and all(re.fullmatch(r"%08X: [0-9A-F]{8}" % (addr + 4 * i), ln) for i, ln in enumerate(lines))
            if ok:
                break
            r.buf = b""
            time.sleep(0.3)
        else:
            raise utrwal.UtrwalError("peek %X: niepoprawna odpowiedz 4 razy" % addr)
        for ln in lines:
            out += int(ln.split(": ")[1], 16).to_bytes(4, "little")
        addr += 4 * k
        n -= k
    return bytes(out)


def ustawienia_dfu(r):
    """(image_size, image_crc, main, backup) odczytane z licznika; UtrwalError gdy cos jest nie tak."""
    main = read_words(r, utrwal.SETTINGS_MAIN, 23)
    backup = read_words(r, utrwal.SETTINGS_BACKUP, 23)
    size, crc = utrwal.wybierz_cel(main, backup)
    return size, crc


def utrwal_sprawdz(r, verbose=True):
    """Czy bootloader zgodzi CRC obrazu z flasha po zaniku zasilania. True/False."""
    try:
        size, crc = ustawienia_dfu(r)
        flash = read_words(r, utrwal.APP_BASE, (size + 3) // 4)[:size]
    except utrwal.UtrwalError as e:
        print("utrwal: BLAD ustawien:", e)
        return False
    ok = utrwal.flash_ok(flash, size, crc)
    if verbose:
        print("utrwal: ustawienia DFU: image_size %d, image_crc %08X" % (size, crc))
        print("utrwal: CRC flasha %08X -> %s" % (zlib.crc32(flash) & 0xFFFFFFFF,
              "PRZETRWA zanik zasilania" if ok else "NIE przetrwa zaniku zasilania (po power-on: ekran Firmware Update)"))
    return ok


def wgraj_ble(path, utrwalaj=True):
    """ wgrywanie przez Bluetooth. Obraz do RAM licznika kawalkami, licznik sprawdza CRC i dopiero
    wtedy zapisuje go ta sama funkcja co przez kabel. Zerwane polaczenie przed "koniec" niczego nie psuje."""
    data = open(path, "rb").read()
    r = RoxBle()
    print("bylo:", " ".join(r.cmd("wersja")))
    if utrwalaj:
        try:
            utrwal.sprawdz_obraz(data)
            size, tcrc = ustawienia_dfu(r)
            data = utrwal.fix_crc(data, size, tcrc)
        except utrwal.UtrwalError as e:
            r.close()
            sys.exit("BLAD utrwalenia: %s (nic nie wgrano)" % e)
        print("utrwalenie: obraz dopasowany do ustawien DFU (image_size %d, image_crc %08X), %d B" % (size, tcrc, len(data)))
    crc = zlib.crc32(data) & 0xFFFFFFFF
    ln = r.cmd("bwgraj %d %08X" % (len(data), crc))
    if ln and ln[0].startswith("CZYSZCZE"):      # bank we flash zajety (np. po przerwanym wgrywaniu)
        print("licznik czysci miejsce na nowy program, lacze ponownie za 15 s...")
        r.close()
        time.sleep(15)
        r = RoxBle()
        ln = r.cmd("bwgraj %d %08X" % (len(data), crc))
    if not ln or not ln[0].startswith("OK"):
        r.close()
        sys.exit("BLAD: " + " ".join(ln))
    t0 = time.time()
    try:
        r.kawalki(data)
    except Exception as e:
        r.cmd("bwgraj stop")
        r.close()
        sys.exit("BLAD przesylania: %s (nic nie zapisano, stary program dziala)" % e)
    print("przeslano %d B w %.0f s" % (len(data), time.time() - t0))
    for _ in range(60):                          # ostatnie kawalki moga sie jeszcze zapisywac do flash
        res = r.cmd("bwgraj koniec")
        if not res or not res[0].startswith("CZEKAJ"):
            break
        time.sleep(0.5)
    print("\n".join(res))
    r.close()
    if not res or not res[0].startswith("OK CRC"):
        sys.exit(1)
    print("czekam, az licznik wroci (radio rusza ok. 10 s po starcie)...")
    time.sleep(8)
    for proba in range(6):
        try:
            r = RoxBle(czekaj=15)
            break
        except Exception:
            r = None
    if not r:
        sys.exit("BLAD: po wgraniu licznik nie pojawil sie przez Bluetooth w ok. 2 min (sprawdz kamera)")
    print("jest:", " ".join(r.cmd("wersja")))
    if utrwalaj:
        size, tcrc = ustawienia_dfu(r)
        jest = int(r.cmd("crc %X %d" % (utrwal.APP_BASE, size))[0], 16)
        print("utrwal: CRC flasha %08X -> %s" % (jest, "PRZETRWA zanik zasilania" if jest == tcrc else "NIE przetrwa zaniku zasilania"))
    r.close()


def wgraj(path, utrwalaj=True):
    if BLE:
        return wgraj_ble(path, utrwalaj)
    data = open(path, "rb").read()
    r = Rox()
    old = r.cmd("wersja")
    print("bylo:", " ".join(old))
    if utrwalaj:
        try:
            utrwal.sprawdz_obraz(data)
            size, tcrc = ustawienia_dfu(r)
            data = utrwal.fix_crc(data, size, tcrc)
        except utrwal.UtrwalError as e:
            r.close()
            sys.exit("BLAD utrwalenia: %s\n(nic nie wgrano; `rox wgraj PLIK --bez-utrwalenia` wgra po staremu, "
                     "ale po zaniku zasilania licznik stanie na ekranie Firmware Update)" % e)
        print("utrwalenie: obraz dopasowany do ustawien DFU (image_size %d, image_crc %08X), %d B" % (size, tcrc, len(data)))
    crc = zlib.crc32(data) & 0xFFFFFFFF
    r.write(("wgraj %d %08X\n" % (len(data), crc)).encode())
    ln = r.readline(20)                          # przed "GOTOWY" licznik moze kasowac bank (do 7 s)
    if ln != "GOTOWY":
        sys.exit("BLAD: " + ln)
    r.write(data)
    res = []
    while True:
        ln = r.readline(20)
        if ln == ".":
            break
        res.append(ln)
    print("\n".join(res))
    r.close()
    if not res or not res[0].startswith("CRC OK"):
        sys.exit(1)
    time.sleep(2.0)
    p = wait_port(20)
    if not p:
        sys.exit("BLAD: po wgraniu licznik nie wrocil na USB w 20 s (sprawdz kamera)")
    r = Rox(p)
    print("jest:", " ".join(r.cmd("wersja")))
    if utrwalaj and not utrwal_sprawdz(r):
        print("UWAGA: obraz we flashu nie zgadza sie z ustawieniami DFU")
    r.close()


def main():
    global BLE
    a = sys.argv[1:]
    if "--ble" in a:
        a.remove("--ble")
        BLE = True
    if os.environ.get("ROX_BLE") == "1":
        BLE = True
    if a and a[0] not in ("port", "czekaj", "-h", "--help") and not BLE and not find_port():
        BLE = True
        print("(licznika nie ma na USB - lacze przez Bluetooth)", file=sys.stderr)
    if not a or a[0] in ("-h", "--help"):
        print(__doc__)
        return
    if a[0] == "port":
        print(find_port() or "brak")
    elif a[0] == "czekaj":
        p = wait_port(float(a[1]) if len(a) > 1 else 30)
        print(p or "brak")
        sys.exit(0 if p else 1)
    elif a[0] == "zrzut" and BLE:
        sys.exit("BLAD: zrzut ekranu tylko przez kabel USB")
    elif a[0] == "zrzut":
        zrzut(a[1] if len(a) > 1 else "/tmp/rox_zrzut.png")
    elif a[0] == "wgraj":
        pliki = [x for x in a[1:] if not x.startswith("--")]
        wgraj(pliki[0] if pliki else DEFAULT_BIN, "--bez-utrwalenia" not in a)
    elif a[0] == "utrwal":
        r = polacz()
        try:
            sys.exit(0 if utrwal_sprawdz(r) else 1)
        finally:
            r.close()
    else:
        r = polacz()
        try:
            if a[0] in ("czas", "stan"):      # zegar licznika z zegara komputera (UTC)
                t = time.gmtime()
                w = r.cmd("czas %d %d %d %d %d %d" % t[:6], timeout=5)
                if a[0] == "czas":
                    print("\n".join(w))
                    return
            for ln in r.cmd(" ".join(a), timeout=10):
                print(ln)
        finally:
            r.close()


if __name__ == "__main__":
    main()
