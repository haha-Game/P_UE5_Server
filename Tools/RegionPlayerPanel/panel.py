import atexit, collections, csv, io, json, re, secrets, subprocess, threading, time
from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
from pathlib import Path
from server_status import game_server_listening, ai_server_running

ROOT = Path(__file__).resolve().parents[2]
EXE = ROOT / "UE5_Server/Server/Binaries/Release/DummyClient.exe"
ORIGIN = "http://127.0.0.1:18777"
TOKEN = secrets.token_urlsafe(32)
SERVER_CONTROL_LOCK = threading.Lock()


def control_server(action):
    with SERVER_CONTROL_LOCK:
        from process_control import control

        output = control(action)
        for line in output.splitlines():
            SIM.log(line)
        SIM.server_running = game_server_listening()
        SIM.ai_running = ai_server_running()


class Simulator:
    def __init__(self):
        self.lock = threading.RLock()
        self.process = None
        self.logs = collections.deque(maxlen=400)
        self.serial = 0
        self.population = [0] * 17
        self.reserved = self.pending = 0
        self.server_running = game_server_listening()
        self.ai_running = ai_server_running()

    def log(self, line):
        with self.lock:
            self.serial += 1
            self.logs.append({"id": self.serial, "time": time.strftime("%H:%M:%S"), "text": line})
            for z, n in re.findall(r"\bZ(\d+)=(\d+)", line):
                if 1 <= int(z) <= 16:
                    self.population[int(z)] = int(n)
            m = re.search(r"pending=(\d+) reserved=(\d+)/1000", line)
            if m:
                self.pending, self.reserved = map(int, m.groups())
            if "All dummy players left." in line:
                self.population = [0] * 17
                self.reserved = self.pending = 0

    def start(self):
        with self.lock:
            if self.process and self.process.poll() is None:
                return
            # Do not silently create a second operator beside a manually opened CMD.
            listing = subprocess.check_output(
                ["tasklist", "/FI", "IMAGENAME eq DummyClient.exe", "/FO", "CSV", "/NH"],
                creationflags=subprocess.CREATE_NO_WINDOW,
            ).decode(errors="replace")
            if any(row and row[0].lower() == "dummyclient.exe" for row in csv.reader(io.StringIO(listing))):
                raise ValueError(
                    "기존 DummyClient CMD를 먼저 종료해 주세요. 이 화면은 자신이 실행한 더미만 관리합니다."
                )
            self.process = subprocess.Popen(
                [str(EXE), "--interactive"],
                cwd=ROOT,
                stdin=subprocess.PIPE,
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                creationflags=subprocess.CREATE_NO_WINDOW,
            )
            self.population = [0] * 17
            self.reserved = self.pending = 0
            threading.Thread(target=self.read, args=(self.process,), daemon=True).start()
            self.log("운영용 DummyClient를 시작했습니다. 인원은 생성하지 않았습니다.")

    def read(self, proc):
        for raw in iter(proc.stdout.readline, b""):
            line = raw.decode("utf-8", errors="replace").strip()
            if line:
                self.log(line)
        self.log("DummyClient 프로세스가 종료되었습니다.")

    def send(self, command):
        with self.lock:
            if not self.process or self.process.poll() is not None:
                raise ValueError("더미 프로그램 시작 버튼을 먼저 눌러 주세요.")
            self.process.stdin.write((command + "\n").encode("ascii"))
            self.process.stdin.flush()

    def state(self):
        with self.lock:
            running = bool(self.process and self.process.poll() is None)
            return {
                "ai_running": self.ai_running,
                "server_running": self.server_running,
                "running": running,
                "zones": self.population[1:] if running else [0] * 16,
                "reserved": self.reserved if running else 0,
                "pending": self.pending if running else 0,
                "logs": list(self.logs),
            }

    def close(self):
        if self.process and self.process.poll() is None:
            try:
                self.send("0")
                self.process.wait(timeout=12)
            except Exception:
                self.process.terminate()


SIM = Simulator()


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def answer(self, data, code=200):
        body = json.dumps(data, ensure_ascii=False).encode("utf-8")
        self.send_response(code)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.headers.get("Host") != "127.0.0.1:18777":
            self.answer({"error": "Invalid host"}, 403)
            return
        if self.path == "/api/state":
            self.answer(SIM.state())
            return
        if self.path != "/":
            self.answer({"error": "Not found"}, 404)
            return
        body = (Path(__file__).with_name("index.html").read_text(encoding="utf-8").replace("__TOKEN__", TOKEN)).encode(
            "utf-8"
        )
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if (
            self.path != "/api/command"
            or self.headers.get("Host") != "127.0.0.1:18777"
            or self.headers.get("Origin") != ORIGIN
            or self.headers.get("X-Operator-Token") != TOKEN
        ):
            self.answer({"error": "Invalid request"}, 403)
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 1024:
                raise ValueError("Invalid body")
            data = json.loads(self.rfile.read(length))
            action = data.get("action")
            if action == "server_start":
                control_server("Start")
            elif action == "server_stop":
                control_server("Stop")
            elif action == "ai_start":
                control_server("AIStart")
            elif action == "ai_stop":
                control_server("AIStop")
            elif action == "start":
                SIM.start()
            elif action == "spawn":
                zone = data.get("zone")
                count = data.get("count")
                if type(zone) is not int or type(count) is not int or not 1 <= zone <= 16 or not 1 <= count <= 1000:
                    raise ValueError("구역은 1~16, 인원은 1~1000의 정수로 입력해 주세요.")
                SIM.send(f"zone {zone} {count}")
                SIM.log(f"명령 전달: zone {zone} {count}")
            elif action == "status":
                SIM.send("status")
            elif action == "kick":
                SIM.send("1")
                SIM.log("명령 전달: 더미 전체 퇴장")
            elif action == "stop":
                SIM.send("0")
                SIM.log("명령 전달: 더미 퇴장 및 프로그램 종료")
            else:
                raise ValueError("Unknown action")
            self.answer({"ok": True})
        except (ValueError, OSError, TypeError, subprocess.TimeoutExpired) as e:
            self.answer({"error": str(e)}, 400)


def poll_status():
    while True:
        time.sleep(3)
        try:
            SIM.server_running = game_server_listening()
            SIM.ai_running = ai_server_running()
            if SIM.process and SIM.process.poll() is None:
                SIM.send("status")
        except OSError:
            pass


if __name__ == "__main__":
    server = ThreadingHTTPServer(("127.0.0.1", 18777), Handler)
    atexit.register(SIM.close)
    threading.Thread(target=poll_status, daemon=True).start()
    server.serve_forever()
