#!/usr/bin/env python3
"""Technos Acxel-1 iPad bridge.

Runs on the Windows computer that has the FM-1 plugged in by USB.
Serves the Grapher page to the iPad over home Wi-Fi and forwards
every MIDI message from the page to the FM-1.

Standard library only. MIDI out on Windows goes through winmm.dll.
On other systems it runs in simulation mode and prints messages,
which is how it is tested.

Server notes (Dec 29 fix): ThreadingHTTPServer, so the page, the
sample WAVs, and the WebSocket each get their own thread and never
block one another. HTTP/1.1 keep-alive is handled properly, because
Safari reuses connections: the first version answered one request
per connection without saying Connection: close, so Safari's next
request on that connection hung until "server stopped responding".
Samples support Range requests and caching; they are only fetched
when a sample button is tapped, never on page load.
"""
import base64
import ctypes
import hashlib
import json
import os
import socket
import struct
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote, urlparse

PORT = int(os.environ.get("BRIDGE_PORT", "8765"))
try:
    sys.stdout.reconfigure(line_buffering=True)
except Exception:
    pass
HERE = os.path.dirname(os.path.abspath(__file__))


def log(msg):
    print(msg, flush=True)


# ---------------------------------------------------------------- MIDI out
class WinMidi:
    """Windows MIDI output through winmm.dll, no packages needed."""

    def __init__(self):
        self.winmm = ctypes.windll.winmm
        self.handle = ctypes.c_void_p()
        self.name = None
        self.lock = threading.Lock()

    def devices(self):
        class MidiOutCaps(ctypes.Structure):
            _fields_ = [
                ("wMid", ctypes.c_ushort), ("wPid", ctypes.c_ushort),
                ("vDriverVersion", ctypes.c_uint),
                ("szPname", ctypes.c_wchar * 32),
                ("wTechnology", ctypes.c_ushort),
                ("wVoices", ctypes.c_ushort), ("wNotes", ctypes.c_ushort),
                ("wChannelMask", ctypes.c_ushort),
                ("dwSupport", ctypes.c_uint),
            ]
        names = []
        count = self.winmm.midiOutGetNumDevs()
        for i in range(count):
            caps = MidiOutCaps()
            if self.winmm.midiOutGetDevCapsW(i, ctypes.byref(caps),
                                             ctypes.sizeof(caps)) == 0:
                names.append(caps.szPname)
            else:
                names.append("MIDI device %d" % i)
        return names

    def open(self):
        names = self.devices()
        log("MIDI outputs Windows can see:")
        for i, n in enumerate(names):
            log("  %d  %s" % (i, n))
        pick = None
        for i, n in enumerate(names):
            low = n.lower()
            if "acxel" in low or "fm-1" in low or "fm1" in low or "technos" in low:
                pick = i
                break
        if pick is None:
            for i, n in enumerate(names):
                if "wavetable" not in n.lower() and "mapper" not in n.lower():
                    pick = i
                    break
        if pick is None and names:
            pick = 0
        if pick is None:
            log("No MIDI output found. Plug the FM-1 in by USB, turn it on,")
            log("then close this window and double-click run-bridge.bat again.")
            return False
        result = self.winmm.midiOutOpen(ctypes.byref(self.handle), pick,
                                        None, None, 0)
        if result != 0:
            log("Could not open %s (error %d). Is Chrome using it?" %
                (names[pick], result))
            log("Close the Chrome Grapher tab, then run the bridge again.")
            return False
        self.name = names[pick]
        log("Bridge is sending to: %s" % self.name)
        return True

    def send(self, data):
        if not self.handle:
            return
        msg = data[0] | (data[1] << 8) | ((data[2] if len(data) > 2 else 0) << 16)
        with self.lock:
            self.winmm.midiOutShortMsg(self.handle, msg)

    def all_notes_off(self):
        self.send([0xB0, 123, 0])
        self.send([0xB0, 120, 0])

    def close(self):
        if self.handle:
            self.all_notes_off()
            self.winmm.midiOutReset(self.handle)
            self.winmm.midiOutClose(self.handle)
            self.handle = ctypes.c_void_p()


class SimMidi:
    """Simulation mode for testing without Windows or an FM-1."""
    name = "simulation (no FM-1)"

    def __init__(self):
        self.sent = []
        self.lock = threading.Lock()

    def open(self):
        log("Simulation mode: MIDI messages will be printed, not played.")
        return True

    def send(self, data):
        with self.lock:
            self.sent.append(list(data))
        log("MIDI " + " ".join("%02x" % b for b in data))

    def all_notes_off(self):
        self.send([0xB0, 123, 0])

    def close(self):
        pass


def make_midi():
    if sys.platform.startswith("win"):
        return WinMidi()
    return SimMidi()


MIDI = make_midi()


def local_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except OSError:
        return "127.0.0.1"


# ------------------------------------------------------------- WebSocket
WS_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def ws_accept_key(key):
    digest = hashlib.sha1((key + WS_GUID).encode("ascii")).digest()
    return base64.b64encode(digest).decode("ascii")


def _read_exact(rfile, n):
    """Read exactly n bytes or return None if the peer went away."""
    chunks = []
    got = 0
    while got < n:
        chunk = rfile.read(n - got)
        if not chunk:
            return None
        chunks.append(chunk)
        got += len(chunk)
    return b"".join(chunks)


def ws_read_message(rfile):
    """Read one complete WebSocket message, joining fragments.

    Returns (opcode, payload). Opcode None means the peer is gone.
    Ping/pong/close control frames are returned as-is so the caller
    can answer them even between fragments.
    """
    assembled = bytearray()
    message_opcode = None
    while True:
        head = _read_exact(rfile, 2)
        if head is None:
            return None, b""
        fin = head[0] & 0x80
        opcode = head[0] & 0x0F
        masked = head[1] & 0x80
        length = head[1] & 0x7F
        if length == 126:
            ext = _read_exact(rfile, 2)
            if ext is None:
                return None, b""
            length = struct.unpack(">H", ext)[0]
        elif length == 127:
            ext = _read_exact(rfile, 8)
            if ext is None:
                return None, b""
            length = struct.unpack(">Q", ext)[0]
        if length > 1024 * 1024:      # MIDI messages are tiny; refuse junk
            return None, b""
        mask = _read_exact(rfile, 4) if masked else b""
        if masked and mask is None:
            return None, b""
        payload = _read_exact(rfile, length) if length else b""
        if payload is None:
            return None, b""
        if masked:
            payload = bytes(b ^ mask[i % 4] for i, b in enumerate(payload))
        if opcode >= 8:               # control frame, never fragmented
            return opcode, payload
        if opcode != 0:               # start of a data message
            message_opcode = opcode
        assembled += payload
        if fin:
            return message_opcode, bytes(assembled)


def ws_send_frame(conn, opcode, payload, lock):
    if isinstance(payload, str):
        payload = payload.encode("utf-8")
    length = len(payload)
    if length < 126:
        head = struct.pack("BB", 0x80 | opcode, length)
    elif length < 65536:
        head = struct.pack(">BBH", 0x80 | opcode, 126, length)
    else:
        head = struct.pack(">BBQ", 0x80 | opcode, 127, length)
    with lock:
        conn.sendall(head + payload)


def valid_midi(data):
    return (isinstance(data, list) and 2 <= len(data) <= 3 and
            all(isinstance(b, int) and 0 <= b <= 255 for b in data) and
            0x80 <= data[0] <= 0xEF and data[1] <= 127 and
            (len(data) < 3 or data[2] <= 127))


# ------------------------------------------------------------------ HTTP
CONTENT_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".wav": "audio/wav",
    ".png": "image/png",
    ".js": "text/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".md": "text/plain; charset=utf-8",
    ".ico": "image/x-icon",
}


class Handler(BaseHTTPRequestHandler):
    # HTTP/1.1 with correct Content-Length on every response, so
    # Safari can safely reuse a connection for the next request.
    protocol_version = "HTTP/1.1"
    server_version = "AcxelBridge/2"
    # Idle keep-alive connections are dropped after this, freeing
    # their thread. Cleared once a connection becomes a WebSocket.
    timeout = 30

    def log_message(self, fmt, *args):
        log("%s %s" % (self.client_address[0], fmt % args))

    def setup(self):
        super().setup()
        try:
            self.connection.setsockopt(socket.IPPROTO_TCP,
                                       socket.TCP_NODELAY, 1)
        except OSError:
            pass

    # -- routing ------------------------------------------------------
    def do_GET(self):
        self.route(head_only=False)

    def do_HEAD(self):
        self.route(head_only=True)

    def route(self, head_only):
        path = unquote(urlparse(self.path).path)
        if self.headers.get("Upgrade", "").lower() == "websocket":
            self.websocket()
        elif path in ("/", "/index.html", "/grapher.html"):
            self.serve_file(os.path.join(HERE, "grapher.html"),
                            cache="no-cache", head_only=head_only)
        elif path.startswith("/samples/"):
            self.serve_file(os.path.join(HERE, "samples",
                                         os.path.basename(path)),
                            cache="public, max-age=86400",
                            head_only=head_only)
        elif path == "/favicon.ico":
            self.send_body(204, b"", "image/x-icon", head_only=head_only)
        elif path == "/health":
            self.send_body(200, b"ok\n", "text/plain",
                           head_only=head_only)
        else:
            self.send_body(404, b"Not found.\n", "text/plain",
                           head_only=head_only)

    # -- plain responses ----------------------------------------------
    def send_body(self, code, body, content_type, head_only=False):
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        if body and not head_only:
            self.wfile.write(body)

    def serve_file(self, filepath, cache, head_only=False):
        if not os.path.isfile(filepath):
            self.send_body(404,
                           b"Not found. Is grapher.html beside bridge.py?\n",
                           "text/plain", head_only=head_only)
            return
        stat = os.stat(filepath)
        size = stat.st_size
        etag = '"%x-%x"' % (int(stat.st_mtime), size)
        content_type = CONTENT_TYPES.get(
            os.path.splitext(filepath)[1].lower(),
            "application/octet-stream")

        # Revalidation: Safari can keep the page/samples and just ask
        # "still current?" instead of downloading them again.
        if self.headers.get("If-None-Match") == etag:
            self.send_response(304)
            self.send_header("ETag", etag)
            self.send_header("Cache-Control", cache)
            self.send_header("Content-Length", "0")
            self.end_headers()
            return

        # Range support: Safari asks for byte ranges of audio files.
        start, end, partial = 0, size - 1, False
        range_header = self.headers.get("Range", "")
        if range_header.startswith("bytes=") and size:
            spec = range_header[6:].split(",")[0].strip()
            try:
                first, _, last = spec.partition("-")
                if first == "":            # suffix range: last N bytes
                    count = int(last)
                    start = max(0, size - count)
                else:
                    start = int(first)
                    end = int(last) if last else size - 1
                end = min(end, size - 1)
                if start > end:
                    raise ValueError
                partial = True
            except ValueError:
                self.send_response(416)
                self.send_header("Content-Range", "bytes */%d" % size)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return

        length = (end - start + 1) if size else 0
        self.send_response(206 if partial else 200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(length))
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("ETag", etag)
        self.send_header("Cache-Control", cache)
        if partial:
            self.send_header("Content-Range",
                             "bytes %d-%d/%d" % (start, end, size))
        self.end_headers()
        if head_only or not length:
            return
        # Stream in chunks so a slow iPad never stalls other threads
        # and memory stays flat.
        with open(filepath, "rb") as f:
            f.seek(start)
            remaining = length
            while remaining > 0:
                chunk = f.read(min(65536, remaining))
                if not chunk:
                    break
                self.wfile.write(chunk)
                remaining -= len(chunk)

    # -- WebSocket ------------------------------------------------------
    def websocket(self):
        key = self.headers.get("Sec-WebSocket-Key", "")
        if not key:
            self.send_body(400, b"Missing Sec-WebSocket-Key.\n",
                           "text/plain")
            return
        self.send_response(101, "Switching Protocols")
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", ws_accept_key(key))
        self.end_headers()
        self.wfile.flush()
        # This connection is a WebSocket now, in its own thread.
        # No HTTP timeout, no further HTTP parsing on it.
        self.close_connection = True
        self.connection.settimeout(None)
        send_lock = threading.Lock()
        log("iPad connected from %s" % self.client_address[0])
        try:
            ws_send_frame(self.connection, 1,
                          json.dumps({"type": "hello",
                                      "device": MIDI.name}), send_lock)
            while True:
                opcode, payload = ws_read_message(self.rfile)
                if opcode is None or opcode == 8:      # gone or close
                    break
                if opcode == 9:                        # ping -> pong
                    ws_send_frame(self.connection, 10, payload, send_lock)
                    continue
                if opcode != 1:                        # text only
                    continue
                try:
                    msg = json.loads(payload.decode("utf-8"))
                except (ValueError, UnicodeDecodeError):
                    continue
                data = msg.get("midi") if isinstance(msg, dict) else None
                if valid_midi(data):
                    MIDI.send(data)
        except (ConnectionError, OSError):
            pass
        finally:
            MIDI.all_notes_off()
            log("iPad disconnected, notes silenced.")


class Server(ThreadingHTTPServer):
    daemon_threads = True        # a stuck iPad never blocks shutdown
    allow_reuse_address = True
    request_queue_size = 128     # Safari opens several at once


def main():
    log("Technos Acxel-1 iPad bridge")
    log("============================")
    if not MIDI.open():
        input("Press Enter to close.")
        return
    ip = local_ip()
    log("")
    log("On the iPad, same Wi-Fi, open Safari and go to:")
    log("")
    log("    http://%s:%d/" % (ip, PORT))
    log("")
    log("The Grapher page will connect to the FM-1 by itself.")
    log("Draw on the iPad, sound comes from the FM-1.")
    log("Keep this window open while you play. Ctrl+C stops it.")
    log("")
    server = Server(("0.0.0.0", PORT), Handler)
    try:
        server.serve_forever(poll_interval=0.25)
    except KeyboardInterrupt:
        log("Stopping.")
    finally:
        MIDI.close()
        server.server_close()


if __name__ == "__main__":
    main()
