import subprocess, sys, time, urllib.request, webbrowser
from pathlib import Path

root = Path(__file__).resolve().parents[2]
url = "http://127.0.0.1:18777/"


def ready():
    try:
        with urllib.request.urlopen(url + "api/state", timeout=1) as r:
            return r.status == 200
    except OSError:
        return False


if not ready():
    logs = root / ".scratch/region-panel"
    logs.mkdir(parents=True, exist_ok=True)
    with (logs / "bridge.log").open("ab") as out, (logs / "bridge-error.log").open("ab") as err:
        subprocess.Popen(
            [sys.executable, str(Path(__file__).with_name("panel.py"))],
            cwd=root,
            stdout=out,
            stderr=err,
            creationflags=subprocess.CREATE_NO_WINDOW,
        )
    for i in range(30):
        if ready():
            break
        time.sleep(0.2)
webbrowser.open(url)
