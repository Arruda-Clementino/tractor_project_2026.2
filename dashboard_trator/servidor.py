#!/usr/bin/env python3
"""
servidor.py — Ponte MQTT (porta 1883, TCP) -> Dashboard (navegador).

O navegador não fala MQTT em TCP; este programa fala, e repassa as mensagens
para a página por Server-Sent Events. Usa só a biblioteca padrão do Python 3.
Tudo é configurado em config.json.

Uso:  python3 servidor.py      (Windows: python servidor.py)
"""
import json, os, queue, random, socket, struct, sys, threading, time, webbrowser
from http.server import ThreadingHTTPServer, SimpleHTTPRequestHandler

BASE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(BASE, "config.json"), encoding="utf-8") as f:
    CFG = json.load(f)

BROKER = CFG["broker"]
TOPICS = [t["topic"] for t in CFG["topics"]]
STALE_S = CFG.get("stale_after_ms", 5000) / 1000.0
KEEPALIVE = 30


def log(*a):
    print(time.strftime("%H:%M:%S"), *a, flush=True)


# ------------------------- distribuição para as páginas -------------------------
class Hub:
    def __init__(self):
        self.clients = set()
        self.lock = threading.Lock()
        self.link = {"state": "connecting", "detail": ""}
        self.last = {}                       # topic -> (payload, timestamp)

    def add(self):
        q = queue.Queue(maxsize=500)
        with self.lock:
            self.clients.add(q)
            q.put(("link", self.link))
            now = time.time()
            for topic, (payload, ts) in self.last.items():   # só o que ainda é recente
                if now - ts <= STALE_S:
                    q.put(("msg", {"topic": topic, "payload": payload}))
        return q

    def remove(self, q):
        with self.lock:
            self.clients.discard(q)

    def broadcast(self, event, data):
        with self.lock:
            if event == "link":
                self.link = data
            elif event == "msg":
                self.last[data["topic"]] = (data["payload"], time.time())
            for q in list(self.clients):
                try:
                    q.put_nowait((event, data))
                except queue.Full:
                    pass


HUB = Hub()


# ------------------------------ cliente MQTT 3.1.1 ------------------------------
def enc_str(s):
    b = s.encode("utf-8")
    return struct.pack("!H", len(b)) + b


def enc_len(n):
    out = bytearray()
    while True:
        d = n % 128
        n //= 128
        if n:
            d |= 0x80
        out.append(d)
        if not n:
            return bytes(out)


def packet(first, body):
    return bytes([first]) + enc_len(len(body)) + body


def read_exact(sock, n):
    buf = b""
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("broker fechou a conexão")
        buf += chunk
    return buf


def read_packet(sock):
    """Devolve (primeiro_byte, corpo) ou None se deu timeout sem receber nada."""
    sock.settimeout(5)
    try:
        first = sock.recv(1)
    except socket.timeout:
        return None
    if not first:
        raise ConnectionError("broker fechou a conexão")
    sock.settimeout(15)
    mult, length = 1, 0
    while True:
        b = read_exact(sock, 1)[0]
        length += (b & 0x7F) * mult
        if not b & 0x80:
            break
        mult *= 128
    return first[0], read_exact(sock, length) if length else b""


def mqtt_session():
    cid = BROKER.get("client_id_prefix", "Dashboard_Trator_") + "%06x" % random.randrange(1 << 24)
    HUB.broadcast("link", {"state": "connecting", "detail": ""})
    log(f"Conectando em {BROKER['host']}:{BROKER['port']} como {cid} ...")
    sock = socket.create_connection((BROKER["host"], BROKER["port"]), timeout=10)
    try:
        flags, payload = 0x02, enc_str(cid)
        if BROKER.get("user"):
            flags |= 0x80
            payload += enc_str(BROKER["user"])
            if BROKER.get("password"):
                flags |= 0x40
                payload += enc_str(BROKER["password"])
        sock.sendall(packet(0x10, enc_str("MQTT") + bytes([4, flags]) + struct.pack("!H", KEEPALIVE) + payload))

        pkt = None
        while pkt is None:
            pkt = read_packet(sock)
        if pkt[0] >> 4 != 2 or len(pkt[1]) < 2 or pkt[1][1] != 0:
            raise ConnectionError("broker recusou a conexão (CONNACK %s)" % (pkt[1][1] if len(pkt[1]) > 1 else "?"))

        body = struct.pack("!H", 1) + b"".join(enc_str(t) + b"\x00" for t in TOPICS)
        sock.sendall(packet(0x82, body))
        log("Conectado. Assinando:", ", ".join(TOPICS))
        HUB.broadcast("link", {"state": "connected", "detail": ""})

        last_ping = time.time()
        while True:
            if time.time() - last_ping > KEEPALIVE / 2:
                sock.sendall(b"\xc0\x00")
                last_ping = time.time()
            pkt = read_packet(sock)
            if pkt is None:
                continue
            first, data = pkt
            if first >> 4 == 3:                               # PUBLISH
                qos = (first >> 1) & 3
                tlen = struct.unpack("!H", data[:2])[0]
                topic = data[2:2 + tlen].decode("utf-8", "replace")
                pos = 2 + tlen
                if qos:
                    pid = data[pos:pos + 2]
                    pos += 2
                    sock.sendall(packet(0x40, pid))           # PUBACK
                text = data[pos:].decode("utf-8", "replace")
                HUB.broadcast("msg", {"topic": topic, "payload": text})
    finally:
        sock.close()


def mqtt_loop():
    while True:
        try:
            mqtt_session()
        except Exception as e:                                # noqa: BLE001
            detail = str(e)[:60]
            log("MQTT:", detail, "- tentando de novo em 3 s")
            HUB.broadcast("link", {"state": "error", "detail": detail})
        time.sleep(3)


# ----------------------------------- HTTP -----------------------------------
class Handler(SimpleHTTPRequestHandler):
    def __init__(self, *a, **kw):
        super().__init__(*a, directory=BASE, **kw)

    def log_message(self, *args):
        pass

    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()

    def do_GET(self):
        path = self.path.split("?")[0]
        if path == "/events":
            return self.events()
        if path == "/config.json":                            # nunca expõe a senha do broker
            pub = json.loads(json.dumps(CFG))
            pub["broker"].pop("password", None)
            pub["broker"].pop("user", None)
            body = json.dumps(pub).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if path.endswith(".py"):
            self.send_error(404)
            return
        super().do_GET()

    def events(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Connection", "keep-alive")
        self.end_headers()
        q = HUB.add()
        try:
            while True:
                try:
                    ev, data = q.get(timeout=10)
                    out = "event: %s\ndata: %s\n\n" % (ev, json.dumps(data))
                except queue.Empty:
                    out = ": ping\n\n"
                self.wfile.write(out.encode("utf-8"))
                self.wfile.flush()
        except (BrokenPipeError, ConnectionResetError, ConnectionAbortedError, OSError):
            pass
        finally:
            HUB.remove(q)


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main():
    port = CFG.get("http_port", 8080)
    threading.Thread(target=mqtt_loop, daemon=True).start()
    try:
        srv = Server(("127.0.0.1", port), Handler)
    except OSError:
        log(f"ERRO: a porta {port} já está em uso. Troque 'http_port' no config.json.")
        sys.exit(1)
    url = f"http://localhost:{port}/"
    log(f"Dashboard em {url}   (Ctrl+C para parar)")
    threading.Timer(1.0, lambda: webbrowser.open(url)).start()
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        log("Encerrado.")


if __name__ == "__main__":
    main()
