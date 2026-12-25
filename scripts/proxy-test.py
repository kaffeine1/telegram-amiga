#!/usr/bin/env python3
# Copyright (c) 2026 Michele Dipace <michele.dipace@kaffeine.net>
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The proxies core/tg_proxy.c is tried against, all on 127.0.0.1, and what
# stands for Telegram behind them: nothing leaves this machine. Written from
# RFC 1928, RFC 1929, RFC 9110 and core.telegram.org/mtproto/
# mtproto-transports, with an AES of its own.
#   proxy-test.py <the program to run with the ports>   (proxy-test.sh)
import base64
import hashlib
import os
import random
import socket
import struct
import subprocess
import sys
import threading
import time

DC2 = "149.154.167.50"  # only ever a word here
SECRET = bytes(range(16))


def sbox():
    p = q = 1
    s = [0] * 256
    while True:
        p = (p ^ (p << 1) ^ (0x11B if p & 0x80 else 0)) & 0xFF
        q ^= q << 1
        q ^= q << 2
        q ^= q << 4
        q &= 0xFF
        if q & 0x80:
            q ^= 0x09
        x = q
        for i in range(1, 5):
            x ^= ((q << i) | (q >> (8 - i))) & 0xFF
        s[p] = x ^ 0x63
        if p == 1:
            break
    s[0] = 0x63
    return s


S = sbox()
X = [((a << 1) ^ (0x1B if a & 0x80 else 0)) & 0xFF for a in range(256)]


class Ctr:
    def __init__(self, key, iv):
        w = [list(key[4 * i:4 * i + 4]) for i in range(8)]
        r = 1
        for i in range(8, 60):
            t = list(w[-1])
            if i % 8 == 0:
                t = [S[x] for x in t[1:] + t[:1]]
                t[0] ^= r
                r = X[r]
            elif i % 8 == 4:
                t = [S[x] for x in t]
            w.append([a ^ b for a, b in zip(w[i - 8], t)])
        self.rk = [sum(w[4 * i:4 * i + 4], []) for i in range(15)]
        self.count = int.from_bytes(iv, "big")
        self.left = b""

    def block(self):
        b = self.count.to_bytes(16, "big")
        self.count = (self.count + 1) % (1 << 128)
        st = [a ^ k for a, k in zip(b, self.rk[0])]
        for n in range(1, 15):
            st = [S[st[(i + 4 * (i % 4)) % 16]] for i in range(16)]
            if n < 14:
                o = []
                for c in range(0, 16, 4):
                    a = st[c:c + 4]
                    t = a[0] ^ a[1] ^ a[2] ^ a[3]
                    o += [a[i] ^ t ^ X[a[i] ^ a[(i + 1) % 4]]
                          for i in range(4)]
                st = o
            st = [a ^ k for a, k in zip(st, self.rk[n])]
        return bytes(st)

    def __call__(self, data):
        while len(self.left) < len(data):
            self.left += self.block()
        k, self.left = self.left[:len(data)], self.left[len(data):]
        return bytes(a ^ b for a, b in zip(data, k))


def read(c, n):
    d = b""
    while len(d) < n:
        m = c.recv(n - len(d))
        if not m:
            raise EOFError
        d += m
    return d


def answer(p):
    """What stands for Telegram: resPQ to req_pq_multi, -404 to a
    message of four 0xff, and any other packet back as it came."""
    if p[:8] == bytes(8) and p[20:24] == struct.pack("<I", 0xBE7E8EF1):
        body = (struct.pack("<I", 0x05162463) + p[24:40] + os.urandom(16) +
                b"\x08" + os.urandom(8) + bytes(3) +
                struct.pack("<II", 0x1CB5C415, 1) + os.urandom(8))
        return bytes(8) + p[8:16] + struct.pack("<I", len(body)) + body
    if p[20:] == b"\xff" * 4:
        return struct.pack("<i", -404)
    return p


def telegram(c, dribble=False):
    assert read(c, 1) == b"\xef"
    while True:
        n = read(c, 1)[0]
        if n == 0x7F:
            n = int.from_bytes(read(c, 3), "little")
        a = answer(read(c, 4 * n))
        n = len(a) // 4
        a = (bytes([n]) if n < 0x7F else b"\x7f" + n.to_bytes(3, "little")) + a
        if dribble:
            for b in a:
                c.sendall(bytes([b]))
        else:
            c.sendall(a)


def socks(c, user=None, reply=0, dribble=False):
    v, n = read(c, 2)
    ways = read(c, n)
    assert v == 5
    if user is None:
        assert 0 in ways
        c.sendall(b"\x05\x00")
    else:
        if 2 not in ways:
            c.sendall(b"\x05\xff")
            return
        c.sendall(b"\x05\x02")
        v, n = read(c, 2)
        name = read(c, n)
        word = read(c, read(c, 1)[0])
        good = v == 1 and (name, word) == user
        c.sendall(b"\x01" + (b"\x00" if good else b"\x01"))
        if not good:
            return
    v, cmd, zero, kind = read(c, 4)
    assert (v, cmd, zero, kind) == (5, 1, 0, 1)
    where = socket.inet_ntoa(read(c, 4)), struct.unpack(">H", read(c, 2))[0]
    assert where == (DC2, 443), where
    # an address of each kind, as they may answer
    bound = random.choice([b"\x01" + bytes(6), b"\x04" + bytes(18),
                           b"\x03\x05a.b.c" + bytes(2)])
    a = bytes([5, reply, 0]) + bound
    if dribble:
        for b in a:
            c.sendall(bytes([b]))
            time.sleep(0.01)
    else:
        c.sendall(a)
    if reply == 0:
        telegram(c, dribble)


def http(c, user=None):
    head = b""
    while not head.endswith(b"\r\n\r\n"):
        head += read(c, 1)
    lines = head.decode().split("\r\n")
    assert lines[0] == "CONNECT %s:443 HTTP/1.1" % DC2, lines[0]
    assert "Host: %s:443" % DC2 in lines
    want = "Proxy-Authorization: Basic " + (
        base64.b64encode(user).decode() if user else "")
    if user and want not in lines:
        c.sendall(b"HTTP/1.1 407 Proxy Authentication Required\r\n"
                  b"Proxy-Authenticate: Basic realm=x\r\n\r\n")
        return
    c.sendall(b"HTTP/1.1 200 Connection established\r\nX: " + b"y" * 700 +
              b"\r\n\r\n")
    telegram(c)


def mtproto(c):
    start = read(c, 64)
    back = start[::-1]
    dec, enc = (Ctr(hashlib.sha256(b[8:40] + SECRET).digest(), b[40:56])
                for b in (start, back))
    plain = dec(start)
    if plain[56:60] != b"\xdd" * 4:  # another secret: a proxy says nothing
        time.sleep(30)
        return
    assert start[0] != 0xEF and start[4:8] != bytes(4)
    assert struct.unpack("<h", plain[60:62])[0] == 2, "datacenter"
    while True:
        n = struct.unpack("<I", dec(read(c, 4)))[0]
        p = dec(read(c, n))
        # its padding: what is over the whole message
        size = (20 + struct.unpack("<I", p[16:20])[0]
                if p[:8] == bytes(8) else 24 + (n - 24) // 16 * 16)
        assert 0 <= n - size < 16
        a = answer(p[:size])
        pad = os.urandom(random.randrange(16))
        a = enc(struct.pack("<I", len(a) + len(pad)) + a + pad)
        for k in range(0, len(a), 1000):  # not in one piece
            c.sendall(a[k:k + 1000])


def silent(c):
    time.sleep(30)


def other(c):
    c.sendall(b"SSH-2.0-other\r\n" + b"x" * 64)
    time.sleep(1)


FAULTS = []


def serve(how):
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    s.listen(16)

    def one(c):
        try:
            how(c)
        except (EOFError, ConnectionError, BrokenPipeError):
            pass
        except Exception as e:  # an assertion is the program's fault
            FAULTS.append(repr(e))
        finally:
            c.close()

    def loop():
        while True:
            c, _ = s.accept()
            threading.Thread(target=one, args=(c,), daemon=True).start()

    threading.Thread(target=loop, daemon=True).start()
    return s.getsockname()[1]


def main():
    user = b"a user", b"p:ss/%&"
    ports = [serve(f) for f in (
        socks,
        lambda c: socks(c, user, dribble=True),
        lambda c: socks(c, reply=5),
        lambda c: http(c, b":".join(user)),
        mtproto,
        silent,
        other)]
    closed = socket.socket()  # a port with nobody at it
    closed.bind(("127.0.0.1", 0))
    ports.append(closed.getsockname()[1])
    closed.close()
    done = subprocess.run([sys.argv[1]] + [str(p) for p in ports],
                          timeout=180)
    for f in FAULTS:
        print("the proxy saw:", f)
    sys.exit(done.returncode or bool(FAULTS))


main()
