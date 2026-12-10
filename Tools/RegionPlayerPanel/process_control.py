import ctypes, os, subprocess, time
from ctypes import wintypes as W
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
K = ctypes.WinDLL("kernel32", use_last_error=True)
K.OpenProcess.argtypes = [W.DWORD, W.BOOL, W.DWORD]
K.OpenProcess.restype = W.HANDLE
K.QueryFullProcessImageNameW.argtypes = [W.HANDLE, W.DWORD, W.LPWSTR, ctypes.POINTER(W.DWORD)]
K.TerminateProcess.argtypes = [W.HANDLE, W.UINT]
K.WaitForSingleObject.argtypes = [W.HANDLE, W.DWORD]
K.CloseHandle.argtypes = [W.HANDLE]


def paths(name):
    folder = "AIServer/Binaries" if name == "AIServer" else "UE5_Server/Server/Binaries"
    return [ROOT / folder / c / (name + ".exe") for c in ("Debug", "Release")]


def process_path(handle):
    buf = ctypes.create_unicode_buffer(32768)
    size = W.DWORD(len(buf))
    return os.path.normcase(buf.value) if K.QueryFullProcessImageNameW(handle, 0, buf, ctypes.byref(size)) else ""


def matching(name, terminate=False):
    ids = (W.DWORD * 32768)()
    needed = W.DWORD()
    if not ctypes.WinDLL("psapi").EnumProcesses(ids, ctypes.sizeof(ids), ctypes.byref(needed)):
        raise OSError("Cannot enumerate processes")
    allowed = {os.path.normcase(str(p)) for p in paths(name)}
    found = []
    for pid in ids[: needed.value // ctypes.sizeof(W.DWORD)]:
        h = K.OpenProcess(0x1000 | (0x100001 if terminate else 0), False, pid)
        if not h:
            continue
        try:
            if process_path(h) not in allowed:
                continue
            if terminate:
                if not K.TerminateProcess(h, 0):
                    raise ctypes.WinError(ctypes.get_last_error())
                if K.WaitForSingleObject(h, 5000) != 0:
                    raise OSError("Server shutdown did not finish")
            found.append(pid)
        finally:
            K.CloseHandle(h)
    return found


def control(action):
    if action in ("Stop", "AIStop"):
        name = "AIServer" if action == "AIStop" else "GameServer"
        stopped = matching(name, True)
        return f"{name} 종료 완료 ({len(stopped)}개). 다른 서버는 유지합니다."
    if action not in ("Start", "AIStart"):
        raise ValueError("Unknown server action")
    messages = []
    logs = ROOT / ".scratch/ai-server"
    logs.mkdir(parents=True, exist_ok=True)
    for name in (("AIServer",) if action == "AIStart" else ("AIServer", "GameServer")):
        if matching(name):
            messages.append(name + " 이미 실행 중")
            continue
        exe = paths(name)[0]
        if not exe.is_file():
            raise ValueError("실행 파일 없음: " + str(exe))
        stamp = time.strftime("%Y%m%d-%H%M%S") + "-" + str(time.time_ns() % 1000000)
        with (logs / f"{name}-{stamp}.log").open("wb") as out, (logs / f"{name}-{stamp}-error.log").open("wb") as err:
            p = subprocess.Popen(
                [str(exe)], cwd=ROOT, stdout=out, stderr=err, creationflags=subprocess.CREATE_NO_WINDOW
            )
        time.sleep(0.3)
        if p.poll() is not None:
            raise ValueError(name + " 시작 실패. .scratch/ai-server 로그를 확인해 주세요.")
        messages.append(f"{name} 실행 완료 (PID {p.pid})")
    return "\n".join(messages)
