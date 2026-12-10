import ctypes, socket
from ctypes import wintypes


# Inspect the listening socket without opening test sessions on the game server.
def server_listening(port, name):
    iphlp = ctypes.WinDLL("iphlpapi")
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.OpenProcess.restype = wintypes.HANDLE
    kernel.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
    kernel.QueryFullProcessImageNameW.argtypes = [
        wintypes.HANDLE,
        wintypes.DWORD,
        wintypes.LPWSTR,
        ctypes.POINTER(wintypes.DWORD),
    ]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    size = wintypes.DWORD()
    iphlp.GetExtendedTcpTable(None, ctypes.byref(size), False, socket.AF_INET, 3, 0)
    buf = ctypes.create_string_buffer(size.value)
    if iphlp.GetExtendedTcpTable(buf, ctypes.byref(size), False, socket.AF_INET, 3, 0):
        return False

    class Row(ctypes.Structure):
        _fields_ = [
            (x, wintypes.DWORD) for x in ["state", "local_addr", "local_port", "remote_addr", "remote_port", "pid"]
        ]

    count = ctypes.cast(buf, ctypes.POINTER(wintypes.DWORD))[0]
    for i in range(count):
        row = Row.from_buffer(buf, 4 + i * ctypes.sizeof(Row))
        if row.state != 2 or socket.ntohs(row.local_port & 65535) != port:
            continue
        handle = kernel.OpenProcess(0x1000, False, row.pid)
        if not handle:
            continue
        try:
            path = ctypes.create_unicode_buffer(32768)
            length = wintypes.DWORD(32768)
            if kernel.QueryFullProcessImageNameW(handle, 0, path, ctypes.byref(length)) and path.value.lower().endswith(
                "\\" + name.lower() + ".exe"
            ):
                return True
        finally:
            kernel.CloseHandle(handle)
    return False


def game_server_listening():
    return server_listening(7777, "GameServer")


def ai_server_running():
    from process_control import matching

    return bool(matching("AIServer"))
