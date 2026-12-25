#!/usr/bin/env python3
"""remote.py <port or USB serial number> <command or script file>...   Plays on a board running the -remote target.

Commands are those of ../sim/scripts, plus "screen" (text on screen), "key <hex>" (also works in menus) and
"shot <file.png>" (saves the game's picture here). Needs pyserial."""
import atexit, os, re, struct, sys, time, zlib
import serial
from serial.tools import list_ports

class Board:
    def __init__(self, where, log=None):
        port = next((p.device for p in list_ports.comports() if p.serial_number == where), where)
        self.s = serial.Serial()
        # The board resets when RTS is on while DTR is off, so never pass through that state
        self.s.port, self.s.timeout, self.s.dtr, self.s.rts = port, 0.5, True, True
        self.s.open()
        atexit.register(self.close)
        self.log = log

    def close(self):
        if self.s.is_open:
            self.s.rts = False
            self.s.dtr = False
            self.s.close()

    def do(self, cmd, timeout=120):
        """Runs one command, returns its output lines"""
        self.s.write(cmd.encode() + b'\n')
        end, out, px = time.time() + timeout, [], {}
        while time.time() < end:
            l = re.sub(r'\x1b\[[0-9;]*m', '', self.s.readline().decode('utf8', 'replace')).rstrip()
            if l.startswith('@ok'): break
            if l.startswith('@px'):
                f = l.split()
                if len(f) == 4 and len(f[3]) == 640:
                    d, h = bytes.fromhex(f[3]), 0
                    for b in d: h = (h * 31 + b) & 0xffffffff
                    if h == int(f[2], 16): px[int(f[1])] = d
            elif l.startswith('@tx'): out.append(l[4:])
            elif l.startswith('[BOARD]'): out.append(l)
            elif l and self.log: self.log(l)
        else:
            raise TimeoutError(cmd)
        if cmd.startswith('shot '): self.png(cmd[5:], px); out.append(f'{len(px)}/144 lines')
        return out

    def png(self, path, px):
        raw = b''
        for y in range(144):
            v = struct.unpack('>160H', px.get(y, bytes(320)))
            raw += b'\0' + bytes(c for p in v for c in ((p >> 11) << 3, (p >> 5 & 63) << 2, (p & 31) << 3))
        chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>2I5B', 160, 144, 8, 2, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))

if __name__ == '__main__':
    if len(sys.argv) < 3: sys.exit(__doc__)
    b = Board(sys.argv[1])
    for a in sys.argv[2:]:
        for c in open(a).read().splitlines() if os.path.isfile(a) else [a]:
            if c and c[0] != '#':
                print('>', c, flush=True)
                for l in b.do(c): print(l, flush=True)
