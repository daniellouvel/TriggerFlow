"""Met à jour le firmware de la carte par USB, comme l'éditeur (UPDATE_BEGIN / UPDATE_CHUNK / UPDATE_END).

Usage : python ota_update.py <fichier.bin>

Prérequis : l'éditeur doit être fermé (il occupe le port de la carte), la carte
branchée, et la séquence arrêtée (la mise à jour est refusée pendant une séquence).
Le port est celui de hardware_smoke_test.py (PORT).
"""
import base64
import os
import sys
import time
import zlib

# Réutilise le framing CRC du protocole, qui est dans ce même dossier.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hardware_smoke_test as h  # noqa: E402

CHUNK = 1024


def main(path):
    with open(path, "rb") as f:
        image = f.read()
    crc = zlib.crc32(image) & 0xFFFFFFFF
    print(f"image : {len(image)} octets, crc32 {crc:08x}", flush=True)
    import serial

    with serial.Serial(h.PORT, 115200, timeout=0.05) as ser:
        print("UPDATE_BEGIN ...", flush=True)
        reply = h.send_cmd(ser, {"cmd": "UPDATE_BEGIN", "size": len(image), "crc32": crc}, timeout_s=60)
        print("  ->", reply, flush=True)
        if not reply or not reply.get("ok"):
            return 1
        t0 = time.time()
        for off in range(0, len(image), CHUNK):
            data = base64.b64encode(image[off:off + CHUNK]).decode("ascii")
            reply = h.send_cmd(ser, {"cmd": "UPDATE_CHUNK", "offset": off, "data": data}, timeout_s=30)
            if not reply or not reply.get("ok"):
                print(f"morceau {off} refusé : {reply}", flush=True)
                return 1
            if off % (64 * CHUNK) == 0:
                print(f"  {off}/{len(image)} octets ({time.time() - t0:.0f} s)", flush=True)
        print("UPDATE_END ...", flush=True)
        reply = h.send_cmd(ser, {"cmd": "UPDATE_END"}, timeout_s=60)
        print("  ->", reply, flush=True)
        return 0 if reply and reply.get("ok") else 1


if __name__ == "__main__":
    if len(sys.argv) != 2:
        print(__doc__)
        raise SystemExit(2)
    raise SystemExit(main(sys.argv[1]))
