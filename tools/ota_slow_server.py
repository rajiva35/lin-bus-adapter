#!/usr/bin/env python3
"""Einfacher Testserver für OTA-Tests (nur HTTP, nur zum Testen im eigenen Netz).

Aufruf:  python3 tools/ota_slow_server.py <datei> [KB/s] [port]
Beispiel: python3 tools/ota_slow_server.py build/lin_bus_adapter.bin 150 8000
  -> http://<pc-ip>:8000/lin_bus_adapter.bin liefert die Datei mit etwa 150 KB/s (Standard 150).
     KB/s = 0 schaltet die Drosselung aus (volle Geschwindigkeit).
Die langsame Auslieferung macht den Download lang genug, um ihn mit #:CO<# abzubrechen oder mitten drin die Verbindung zu kappen.
Der Pfad der URL ist egal, es wird immer dieselbe Datei geliefert.
"""
import http.server
import sys
import time

path = sys.argv[1]
rate = int(sys.argv[2]) if len(sys.argv) > 2 else 150
port = int(sys.argv[3]) if len(sys.argv) > 3 else 8000
data = open(path, "rb").read()
CHUNK = 4096


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        delay = CHUNK / (rate * 1024) if rate > 0 else 0
        sent = 0
        try:
            for i in range(0, len(data), CHUNK):
                self.wfile.write(data[i:i + CHUNK])
                self.wfile.flush()
                sent += min(CHUNK, len(data) - i)
                if delay:
                    time.sleep(delay)
            print(f"{self.address_string()}: fertig, {sent} von {len(data)} Byte gesendet")
        except (BrokenPipeError, ConnectionResetError):
            print(f"{self.address_string()}: Client hat die Verbindung beendet nach {sent} von {len(data)} Byte")

    def log_message(self, fmt, *args):
        print(self.address_string(), fmt % args)


print(f"Liefere {path} ({len(data)} Byte) auf Port {port}, {rate} KB/s")
http.server.ThreadingHTTPServer(("", port), Handler).serve_forever()
