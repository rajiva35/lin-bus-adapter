#!/usr/bin/env python3
"""RS485-Testwerkzeug für den lin_bus_adapter (Befehle CW = WLAN, CO = OTA, CM = Master-Geräte, CS = Slave-Geräte).

Aufruf (pip install pyserial):
  python3 tools/rs485_test.py <port> send "#:CW#"     einzelner Befehl, Antwort in Hex mit Dauer
  python3 tools/rs485_test.py <port> cycles 50        WLAN 50x ein/aus (10 s an, 5 s Pause)
  python3 tools/rs485_test.py <port> stress 200       WLAN 200x ein/aus mit zufälligen Zeiten (0,05..3 s)
  python3 tools/rs485_test.py <port> ota [Sekunden] [cancel=<Prozent>]
                                                       OTA starten (#:CO>#) und Status pollen, bis ein Endzustand erreicht ist;
                                                       mit cancel=30 wird bei >= 30 % einmal #:CO<# gesendet (Abbruch-Test)
  python3 tools/rs485_test.py <port> cm <master> <funktion> [<wert>]
                                                       Master-Gerät (CM): ohne Wert lesen, mit Wert schreiben und den Schreibstatus (Funktion 3) pollen.
                                                       Zahlen dezimal oder 0x..: "cm 1 0x14" liest das Statuswort des Dometic, "cm 1 0x10 1" schaltet ihn ein,
                                                       "cm 0 0" liest die Bitmaske der aktiven Master. Der Befehl wird mit der Dezimalkodierung gesendet
                                                       (Master*65536 + Funktion*256 + Wert).
  python3 tools/rs485_test.py <port> cs <slave> <funktion> [<wert>]
                                                       Slave-Gerät (CS), sonst wie cm mit eigenem Adressraum: "cs 0 0" liest die Bitmaske des aktiven Slave-Geräts,
                                                       "cs 1 0x14" das Statuswort der iNet Box, "cs 1 0x10 21" setzt den Raum-Soll auf 21 °C (inetbox = 1,
                                                       alde_3020 = 2, alde_3030p = 3). Breite Funktionen (0xC0, 0xC8 ... 0xF8) nehmen einen Wert bis 2047:
                                                       "cs 1 0xC0 390" setzt den Timer-Start der iNet Box auf 06:30 (390 Minuten).
Das Ende einer Antwort wird an 150 ms Stille erkannt (unabhängig von den Abschlussbytes 0x0D/0x1B).
"""
import random
import sys
import time

import serial


def hexs(b):
    return " ".join(f"{x:02X}" for x in b) if b else "(keine Antwort)"


def send(ser, text, quiet=0.15, total=2.0):
    """Sendet text. Rückgabe: (Antwortbytes, Dauer bis zum letzten Antwortbyte)."""
    ser.reset_input_buffer()
    ser.write(text.encode())
    ser.flush()
    t0 = time.time()
    last = None
    buf = b""
    while time.time() - t0 < total:
        b = ser.read(64)
        if b:
            buf += b
            last = time.time()
        elif last is not None and time.time() - last > quiet:
            break
    if buf.startswith(text.encode()):  # Adapter-Echo entfernen
        print("  (Hinweis: Adapter liefert Echo, wurde entfernt)")
        buf = buf[len(text):]
    return buf, ((last or time.time()) - t0)


def wait_connected(ser, timeout=30):
    t0 = time.time()
    while time.time() - t0 < timeout:
        r, _ = send(ser, "#:CW#")
        if r == b"\x02\x0D":
            return True
        time.sleep(0.5)
    return False


def cycle(ser, i, hold, settle):
    r1, d1 = send(ser, "#:CW>#")
    t0 = time.time()
    up = wait_connected(ser, 30)
    dt = time.time() - t0
    time.sleep(hold)
    r2, d2 = send(ser, "#:CW<#")
    time.sleep(settle)
    ok = r1 == b"\x0D" and r2 == b"\x0D"
    print(f"Zyklus {i}: ein={hexs(r1)} ({d1*1000:.0f} ms) verbunden={'ja' if up else 'NEIN'} nach {dt:.1f} s "
          f"aus={hexs(r2)} ({d2*1000:.0f} ms) {'OK' if ok else 'FEHLER'}")
    return ok


STATUS = {0: "IDLE", 1: "RECEIVING", 2: "FINISHING", 3: "REBOOTING", 4: "FAILED"}


def decode_co(r):
    """CO-Antwort: 3 Byte, letztes Byte 0x0D = Erfolg <Status> <Prozent>, 0x1B = Fehler <Grund> <Füllbyte>."""
    if len(r) != 3 or r[2] not in (0x0D, 0x1B):
        return "UNGÜLTIGER RAHMEN"
    if r[2] == 0x1B:
        return f"Fehler, Grund 0x{r[0]:02X}"
    pc = "unbekannt" if r[1] == 0xFF else f"{r[1]} %"
    return f"{STATUS.get(r[0], '?')} {pc}"


def ota(ser, max_s, cancel_pct=None):
    r, d = send(ser, "#:CO>#")
    print(f"CO> -> {hexs(r)}  {decode_co(r)}  ({d*1000:.0f} ms)")
    if len(r) != 3 or r[2] != 0x0D:
        return
    t0 = time.time()
    last = None
    cancelled = False
    while time.time() - t0 < max_s:
        time.sleep(0.5)
        r, d = send(ser, "#:CO#")
        if not r:  # z. B. während des Neustarts
            print(f"{time.time()-t0:6.1f} s  keine Antwort (Neustart?)")
            continue
        txt = f"{hexs(r)}  {decode_co(r)}"
        if txt != last:
            print(f"{time.time()-t0:6.1f} s  {txt}")
            last = txt
        if cancel_pct is not None and not cancelled and len(r) == 3 and r[0] == 1 and r[1] != 0xFF and r[1] >= cancel_pct and r[2] == 0x0D:
            rc, _ = send(ser, "#:CO<#")
            print(f"{time.time()-t0:6.1f} s  CO< gesendet -> {hexs(rc)}  {decode_co(rc)}")
            cancelled = True
        if len(r) == 3 and r[0] in (0, 4) and r[2] == 0x0D and time.time() - t0 > 1:
            break


CM_REASONS = {0x01: "Parameter ungültig", 0x0E: "Funktion unbekannt", 0x0F: "Gerät offline", 0x10: "Adresse unbekannt oder Gerät nicht aktiv"}
CM_WRITE_STATE = {0: "kein Auftrag", 1: "läuft", 2: "ok", 3: "fehlgeschlagen"}


def cm_cmd(master, fn, value=None, prefix="CM"):
    """Befehlstext für CM (Master-Geräte) oder CS (Slave-Geräte): Adresse*65536 + Funktion*256 + Wert (dezimal), mit Wert = schreiben (Flag >).
    Breite Funktionen (Funktionskennung 0xC0, 0xC8 ... 0xF8, docs/RS485.md): der Wert hat 11 Bit (0..2047), seine oberen 3 Bit gehen ins Funktions-Byte."""
    wide = fn >= 0xC0
    if wide and fn & 7:
        raise ValueError("breite Funktion: Funktionskennung 0xC0, 0xC8, ... 0xF8 angeben (der Wert steckt in <wert>)")
    vmax = 2047 if wide else 255
    if not (0 <= master <= 14 and master != 13 and 0 <= fn <= 255 and (value is None or 0 <= value <= vmax)):
        raise ValueError("Adresse 0..14 (ohne 13), Funktion 0..255, Wert 0..255 (breite Funktionen 0xC0..0xF8: Wert 0..2047)")
    v = value or 0
    if wide:
        fn |= v >> 8
        v &= 0xFF
    return f"#:{prefix}{'' if value is None else '>'}{master * 65536 + fn * 256 + v}#"


def decode_cm(r, write, label="Master"):
    """CM-/CS-Antwort: Schreiben 0x0D allein (angenommen); sonst 5 Byte, letztes Byte 0x0D = <Adresse> <Funktion> <Wert hi> <Wert lo>, 0x1B = <Grund> <Adresse> <Funktion> <Füllbyte>."""
    if write and r == b"\x0D":
        return "angenommen"
    if len(r) != 5 or r[4] not in (0x0D, 0x1B):
        return "UNGÜLTIGER RAHMEN"
    if r[4] == 0x1B:
        return f"Fehler 0x{r[0]:02X}: {CM_REASONS.get(r[0], '?')} ({label} {r[1]}, Funktion 0x{r[2]:02X})"
    val = (r[2] << 8) | r[3]
    return f"{label} {r[0]}, Funktion 0x{r[1]:02X}: {val} (0x{val:04X})"


def cm(ser, args, prefix="CM"):
    master, fn = int(args[0], 0), int(args[1], 0)
    value = int(args[2], 0) if len(args) > 2 else None
    label = "Master" if prefix == "CM" else "Slave"
    text = cm_cmd(master, fn, value, prefix)
    r, d = send(ser, text)
    print(f"{text} -> {hexs(r)}  {decode_cm(r, value is not None, label)}  ({d*1000:.0f} ms)")
    if value is None or r != b"\x0D":
        return
    t0 = time.time()
    last = None
    while time.time() - t0 < 5:  # Schreibstatus (Funktion 3) pollen, bis der Auftrag abgeschlossen ist
        time.sleep(0.2)
        rs, _ = send(ser, cm_cmd(master, 3, None, prefix))
        st = rs[3] if len(rs) == 5 and rs[4] == 0x0D else None
        if st != last:
            print(f"{time.time()-t0:5.1f} s  Schreibstatus: {CM_WRITE_STATE.get(st, hexs(rs))}")
            last = st
        if st in (2, 3):
            return
    print("Schreibstatus nach 5 s nicht abgeschlossen")


def main():
    port, mode = sys.argv[1], sys.argv[2]
    ser = serial.Serial(port, 9600, bytesize=8, parity="N", stopbits=1, timeout=0.02)
    if mode == "send":
        r, d = send(ser, sys.argv[3])
        print(f"{hexs(r)}   ({d*1000:.0f} ms)")
    elif mode == "cycles":
        n = int(sys.argv[3])
        bad = sum(not cycle(ser, i, 10, 5) for i in range(1, n + 1))
        print(f"Fertig: {n} Zyklen, {bad} mit Fehler")
    elif mode == "stress":
        n = int(sys.argv[3])
        bad = 0
        for i in range(1, n + 1):
            r1, _ = send(ser, "#:CW>#")
            time.sleep(random.uniform(0.05, 3.0))
            r2, _ = send(ser, "#:CW<#")
            time.sleep(1.0)
            ok = r1 == b"\x0D" and r2 == b"\x0D"
            bad += not ok
            print(f"Stress {i}: ein={hexs(r1)} aus={hexs(r2)} {'OK' if ok else 'FEHLER'}")
        r, _ = send(ser, "#:CW#")
        print(f"Fertig: {n} Zyklen, {bad} mit Fehler, Endstatus {hexs(r)}")
    elif mode == "cm":
        cm(ser, sys.argv[3:])
    elif mode == "cs":
        cm(ser, sys.argv[3:], "CS")
    elif mode == "ota":
        secs, cancel = 120, None
        for a in sys.argv[3:]:
            if a.startswith("cancel="):
                cancel = int(a[7:])
            else:
                secs = int(a)
        ota(ser, secs, cancel)


main()
