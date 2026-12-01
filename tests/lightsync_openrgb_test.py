"""Exercise the Mac lighting client against an isolated OpenRGB v6 server."""

import os
import subprocess
import sys
import socket
import struct
import threading
import time
from dataclasses import dataclass, field

def u16(*values):
    return struct.pack("<" + "H"*len(values), *values)

def u32(*values):
    return struct.pack("<" + "I"*len(values), *values)

def string(value):
    chars = value.encode() + b"\0"
    return u16(len(chars)) + chars

def frame(device, packet, data=b""):
    return b"ORGB" + u32(device, packet, len(data)) + data

def mode(name, direct=False):
    return string(name) + u32(32 if direct else 1, 1, 9, 0, 100, 0, 5, 4, 70, 0, 1) + u16(2) + u32(0x123456, 0xabcdef)

def rgb(r, g, b):
    return r | (g << 8) | (b << 16)

# In order: matrix-only ambient LEDs, three function keys, five macro keys
# and the complete number row. Several use their SDK alternate name.
keys = ["A", "B", "C", "Key: F1", "F5", "F12", "G 1", "G2", "G3", "G4", "G5",
        "Grave", "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "-", "="]

@dataclass
class Device:
    id: int
    vendor: str = "Logitech"
    type: int = 5
    leds: list = field(default_factory=lambda: keys.copy())
    original: int = 0
    direct: bool = True
    malformed: bool = False

    def __post_init__(self):
        self.description = "Test Controller " + str(self.id)
        self.initial = [0x302010 + i for i in range(len(self.leds))]
        self.colors = self.initial.copy()
        self.mode = self.original
        self.mode_bytes = [mode("Cycle"), mode("Direct", self.direct)]

    def encode(self):
        first = u32(self.type) + string(self.vendor + " " + self.description) + string(self.vendor)
        if self.malformed:
            return u32(len(first)+4) + first
        count = len(self.leds)
        matrix = u32(1, count, *range(count)) if self.type == 5 else b""
        zone = (string("zone") + u32(2 if matrix else 0, count, count, count) +
                u16(len(matrix)) + matrix + u16(0) + u32(0, 0xffffffff) +
                u16(0) + string("zone display"))
        data = (first + string(self.description) + string("1.0") + string(str(self.id)) + string("test-loc") +
                u16(2) + u32(self.mode) + b"".join(self.mode_bytes) + u16(1) + zone +
                u16(count) + b"".join(string(x) for x in self.leds) +
                u16(count) + u32(*self.colors) + u16(count) + b"".join(string(x) for x in keys[:count]) +
                u32(0) + string("fixture display") + u32(1) + b"\0")
        return u32(len(data)+4) + data

class Server:
    def __init__(self, devices=None, version=6):
        self.version = version
        self.devices = devices or [Device(17), Device(141, type=6, leds=["Logo"]),
                                   Device(73, vendor="Corsair"), Device(205, direct=False), Device(99, malformed=True)]
        self.sock = socket.socket()
        self.sock.bind(("127.0.0.1", 0))
        self.sock.listen()
        self.sock.settimeout(.2)
        self.port = self.sock.getsockname()[1]
        self.errors = []
        self.messages = []
        self.connections = 0
        self.closed = False
        self.current = None
        self.send_lock = threading.Lock()
        self.thread = threading.Thread(target=self.loop, daemon=True)
        self.thread.start()

    def wait(self, predicate, seconds=6):
        limit = time.monotonic() + seconds
        while time.monotonic() < limit:
            if self.errors:
                raise self.errors[0]
            if predicate():
                return
            time.sleep(.02)
        raise AssertionError((self.messages[-12:], [(d.id, d.mode, d.colors) for d in self.devices]))

    def send(self, *args, fragmented=False):
        data = frame(*args)
        with self.send_lock:
            if fragmented:
                for first, last in ((0,3),(3,16),(16,len(data))):
                    self.current.sendall(data[first:last])
            else:
                self.current.sendall(data)

    def reorder(self, devices):
        self.devices = devices
        self.send(0, 100)

    def loop(self):
        while not self.closed:
            try:
                conn, address = self.sock.accept()
            except socket.timeout:
                continue
            except OSError:
                return
            self.connections += 1
            self.current = conn
            try:
                with conn:
                    self.handle(conn)
            except (ConnectionResetError, BrokenPipeError):
                pass
            except Exception as error:
                self.errors.append(error)
            self.current = None

    def handle(self, conn):
        def exact(size):
            data = bytearray()
            while len(data) < size:
                block = conn.recv(size-len(data))
                if not block:
                    if not data:
                        return None
                    raise ValueError("truncated mock request")
                data.extend(block)
            return bytes(data)
        while packet := exact(16):
            assert packet[:4] == b"ORGB"
            dev, command, size = struct.unpack("<III", packet[4:])
            data = exact(size)
            self.messages.append((dev, command, data))
            if command == 40:
                assert data == u32(6)
                self.send(0, 40, u32(self.version), fragmented=True)
                self.send(0, 51, b"Fixture SDK\0")
            elif command == 52:
                assert data == u32(1)
                self.send(0, 53, u32(1))
            elif command == 50:
                assert data == b"Liberty Pro Max\0"
            elif command == 0:
                self.send(0, 0, u32(len(self.devices), *(d.id for d in self.devices)))
            elif command == 1:
                assert data == u32(6)
                target = next(d for d in self.devices if d.id == dev)
                self.send(dev, 1, target.encode(), fragmented=True)
            elif command in (1050, 1101):
                target = next(d for d in self.devices if d.id == dev)
                assert target.vendor == "Logitech" and target.direct and not target.malformed
                assert struct.unpack_from("<I", data)[0] == size
                if command == 1050:
                    count = struct.unpack_from("<H", data, 4)[0]
                    assert count == len(target.leds)
                    target.colors = list(struct.unpack_from("<" + "I"*count, data, 6))
                else:
                    index = struct.unpack_from("<I", data, 4)[0]
                    assert data[8:] == target.mode_bytes[index]
                    target.mode = index
                self.send(dev, 10, u32(command, 0))
            else:
                raise AssertionError(f"unexpected packet {command}")

    def close(self):
        self.closed = True
        self.sock.close()


driver = sys.argv[1]
server = Server()
keyboard, mouse, other, unsupported, malformed = server.devices
child = subprocess.Popen([driver], stdin=subprocess.PIPE, text=True,
                         env=dict(os.environ, GTAIV_OPENRGB_PORT=str(server.port)))

def send(value):
    child.stdin.write(value+"\n")
    child.stdin.flush()

try:
    send("iv")
    gold = rgb(240,161,0)
    server.wait(lambda: keyboard.colors == [gold]*len(keyboard.leds) and mouse.colors == [gold])
    assert keyboard.mode == mouse.mode == 1
    assert all(d.colors == d.initial for d in (other, unsupported, malformed))
    send("human")
    server.wait(lambda: keyboard.colors[4] == rgb(255,255,255) and keyboard.colors[8] == rgb(87,125,89))
    assert keyboard.colors[9:11] == [0, 0]
    assert keyboard.colors[11:24] == [rgb(255,255,255)]*7 + [rgb(26,26,26)]*6
    send("siren")
    server.wait(lambda: keyboard.colors[4] == rgb(255,255,255) and keyboard.colors[6] == gold)
    assert keyboard.colors[3] != keyboard.colors[5]
    send("tlad")
    server.wait(lambda: keyboard.colors == [rgb(115,13,15)]*len(keyboard.leds))
    send("tbogt")
    server.wait(lambda: keyboard.colors[0] == rgb(40,163,207) and mouse.colors == [rgb(130,66,148)])
    assert keyboard.colors[0] != keyboard.colors[-1]
    added = Device(190, type=6, leds=["Logo"], original=1)
    server.reorder([other, added, keyboard, unsupported])
    server.wait(lambda: added.colors == [rgb(130,66,148)])
    send("off")
    server.wait(lambda: keyboard.colors == keyboard.initial and not keyboard.mode and added.colors == added.initial)
    send("iv")
    server.wait(lambda: keyboard.colors[0] == gold and keyboard.mode == 1)
    send("quit")
    assert child.wait(5) == 0
    server.wait(lambda: keyboard.colors == keyboard.initial and not keyboard.mode and added.colors == added.initial)
    assert server.connections == 2
    print("protocol v6, fragmented packets, lighting, stable IDs, disable and shutdown restoration passed")
finally:
    if child.poll() is None:
        child.terminate()
        child.wait(5)
    server.close()

legacy = Server(version=5)
child = subprocess.Popen([driver], stdin=subprocess.PIPE, text=True,
                         env=dict(os.environ, GTAIV_OPENRGB_PORT=str(legacy.port)))
try:
    send("iv")
    legacy.wait(lambda: any(command == 40 for _,command,_ in legacy.messages))
    send("quit")
    assert child.wait(5) == 0
    assert {command for _,command,_ in legacy.messages} == {40}
    print("legacy server ignored without light updates")
finally:
    if child.poll() is None:
        child.terminate()
        child.wait(5)
    legacy.close()
