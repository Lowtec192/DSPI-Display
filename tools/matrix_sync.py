#!/usr/bin/env python3
"""Matrix-Sync testen (Protokoll: docs/matrix-sync.md).

  python3 tools/matrix_sync.py listen                 # alle Pakete im Netz anzeigen
  python3 tools/matrix_sync.py start --dur 30 --txt "WAKE UP"
  python3 tools/matrix_sync.py stop                   # jeden laufenden Durchlauf beenden
  python3 tools/matrix_sync.py check                  # Rechenvorschrift gegen die Pruefwerte testen

Optionen: --bcast (Broadcast statt Multicast), --net NAME (Netzname), --grp GRUPPE.
Braucht nur Python 3, keine weiteren Pakete. Der PC muss im selben Netz sein wie die Geraete.
"""
import argparse, json, random, socket, struct, sys, time

GROUP, PORT = "239.255.77.1", 7701


def mix(x):
    x &= 0xFFFFFFFF
    x ^= x >> 16; x = (x * 0x7FEB352D) & 0xFFFFFFFF
    x ^= x >> 15; x = (x * 0x846CA68B) & 0xFFFFFFFF
    x ^= x >> 16; return x


def mxhash(seed, c, n, j):
    h = mix(seed ^ 0x9E3779B9)
    h = mix(h ^ c); h = mix(h ^ n); return mix(h ^ j)


def drops(seed, spd, dens, dur_ms, c, H, t):
    """sichtbare Tropfen (y, L) in Spalte c zur Zeit t - wie forDrops() in MatrixRain.h"""
    out = []
    if t < 0:
        return out
    vmin = max(1, 600 * spd // 100)
    tmax = (H + 16) * 100000 // vmin
    n0 = max(0, int((t - tmax) / 400))
    for n in range(n0, t // 400 + 1):
        if mxhash(seed, c, n, 0) % 100 >= dens:
            continue
        s = n * 400 + mxhash(seed, c, n, 1) % 400
        if dur_ms and s >= dur_ms:
            continue
        if t < s:
            continue
        v = (600 + mxhash(seed, c, n, 2) % 1000) * spd // 100
        L = 4 + mxhash(seed, c, n, 3) % 12
        y = (t - s) * v // 100000
        if y - L >= H:
            continue
        out.append((y, L))
    return out


def sock(bcast):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM, socket.IPPROTO_UDP)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    if bcast:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
    return s


def send3(pkt, a):
    s = sock(a.bcast)
    to = ("255.255.255.255" if a.bcast else GROUP, PORT)
    data = json.dumps(pkt, separators=(",", ":")).encode()
    for i in range(3):   # wie im Protokoll: dreimal im Abstand von 150 ms
        s.sendto(data, to)
        time.sleep(0.15)
    print(data.decode())


def base(a, cmd):
    p = {"p": "mx", "v": 1, "cmd": cmd}
    if a.net:
        p["net"] = a.net
    return p


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["listen", "start", "stop", "check"])
    ap.add_argument("--dur", type=int, default=30)
    ap.add_argument("--spd", type=int, default=100)
    ap.add_argument("--dens", type=int, default=40)
    ap.add_argument("--col", default="#00ff41")
    ap.add_argument("--txt", default="")
    ap.add_argument("--grp", default="*")
    ap.add_argument("--net", default="")
    ap.add_argument("--bcast", action="store_true")
    a = ap.parse_args()

    if a.cmd == "check":
        ok = mxhash(1, 2, 3, 4) == 2399904952 and mxhash(2864434397, 31, 1000, 3) == 2757036628
        d = drops(2864434397, 100, 60, 60000, 0, 28, 5000)
        ok = ok and d == [(30, 15), (17, 10), (14, 13), (27, 13), (18, 12), (14, 4), (6, 13), (3, 12)]
        print("Pruefwerte ok" if ok else "Pruefwerte FALSCH: %r" % d)
        sys.exit(0 if ok else 1)

    if a.cmd == "listen":
        s = sock(False)
        s.bind(("", PORT))
        mreq = struct.pack("4s4s", socket.inet_aton(GROUP), socket.inet_aton("0.0.0.0"))
        s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, mreq)
        print("warte auf Pakete an %s:%d (Strg+C beendet) ..." % (GROUP, PORT))
        while True:
            data, (ip, _) = s.recvfrom(1024)
            try:
                j = json.loads(data)
            except ValueError:
                print(time.strftime("%H:%M:%S"), ip, "kein JSON:", data[:80]); continue
            if j.get("p") != "mx":
                continue
            extra = ""
            if j.get("cmd") == "start" and j.get("t0"):
                extra = "  (Start in %+d ms laut eigener Uhr)" % (j["t0"] - int(time.time() * 1000))
            print(time.strftime("%H:%M:%S"), ip, json.dumps(j, ensure_ascii=False) + extra)

    if a.cmd == "start":
        p = base(a, "start")
        p.update(id="%08x" % random.getrandbits(32), t0=int(time.time() * 1000) + 500, dur=a.dur,
                 seed=random.getrandbits(32), spd=a.spd, dens=a.dens, col=a.col, txt=a.txt[:32], grp=a.grp, src="matrix_sync.py")
        send3(p, a)

    if a.cmd == "stop":
        p = base(a, "stop"); p.update(id="*", fade=1000)
        send3(p, a)


if __name__ == "__main__":
    main()
