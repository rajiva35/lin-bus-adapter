#!/usr/bin/env python3
"""RS485-Testwerkzeug für den lin_bus_adapter (Befehle CW = WLAN, CO = OTA).

Aufruf (pip install pyserial):
  python3 tools/rs485_test.py <port> send "#:CW#"     einzelner Befehl, Antwort in Hex mit Dauer
  python3 tools/rs485_test.py <port> cycles 50        WLAN 50x ein/aus (10 s an, 5 s Pause)
  python3 tools/rs485_test.py <port> stress 200       WLAN 200x ein/aus mit zufälligen Zeiten (0,05..3 s)
  python3 tools/rs485_test.py <port> ota [Sekunden] [cancel=<Prozent>]
                                                       OTA starten (#:CO>#) und Status pollen, bis ein Endzustand erreicht ist;
                                                       mit cancel=30 wird bei >= 30 % einmal #:CO<# gesendet (Abbruch-Test)
Das Ende einer Antwort wird an 150 ms Stille erkannt (unabhängig von den Abschlussbytes 0x13/0x27).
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
        if r == b"\x02\x13":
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
    ok = r1 == b"\x13" and r2 == b"\x13"
    print(f"Zyklus {i}: ein={hexs(r1)} ({d1*1000:.0f} ms) verbunden={'ja' if up else 'NEIN'} nach {dt:.1f} s "
          f"aus={hexs(r2)} ({d2*1000:.0f} ms) {'OK' if ok else 'FEHLER'}")
    return ok


STATUS = {0: "IDLE", 1: "RECEIVING", 2: "FINISHING", 3: "REBOOTING", 4: "FAILED"}


def decode_co(r):
    """CO-Antwort: 3 Byte, letztes Byte 0x13 = Erfolg <Status> <Prozent>, 0x27 = Fehler <Grund> <Füllbyte>."""
    if len(r) != 3 or r[2] not in (0x13, 0x27):
        return "UNGÜLTIGER RAHMEN"
    if r[2] == 0x27:
        return f"Fehler, Grund 0x{r[0]:02X}"
    pc = "unbekannt" if r[1] == 0xFF else f"{r[1]} %"
    return f"{STATUS.get(r[0], '?')} {pc}"


def ota(ser, max_s, cancel_pct=None):
    r, d = send(ser, "#:CO>#")
    print(f"CO> -> {hexs(r)}  {decode_co(r)}  ({d*1000:.0f} ms)")
    if len(r) != 3 or r[2] != 0x13:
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
        if cancel_pct is not None and not cancelled and len(r) == 3 and r[0] == 1 and r[1] != 0xFF and r[1] >= cancel_pct and r[2] == 0x13:
            rc, _ = send(ser, "#:CO<#")
            print(f"{time.time()-t0:6.1f} s  CO< gesendet -> {hexs(rc)}  {decode_co(rc)}")
            cancelled = True
        if len(r) == 3 and r[0] in (0, 4) and r[2] == 0x13 and time.time() - t0 > 1:
            break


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
            ok = r1 == b"\x13" and r2 == b"\x13"
            bad += not ok
            print(f"Stress {i}: ein={hexs(r1)} aus={hexs(r2)} {'OK' if ok else 'FEHLER'}")
        r, _ = send(ser, "#:CW#")
        print(f"Fertig: {n} Zyklen, {bad} mit Fehler, Endstatus {hexs(r)}")
    elif mode == "ota":
        secs, cancel = 120, None
        for a in sys.argv[3:]:
            if a.startswith("cancel="):
                cancel = int(a[7:])
            else:
                secs = int(a)
        ota(ser, secs, cancel)


main()
