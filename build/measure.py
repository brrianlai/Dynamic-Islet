"""Shows what the running island costs, thread by thread. It only reads.

    python build/measure.py                 for 20 seconds
    python build/measure.py --seconds 5
"""
import argparse
import ctypes
import json
import struct
import subprocess
import time

ntdll = ctypes.WinDLL("ntdll")
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.OpenThread.restype = ctypes.c_void_p
kernel32.GetThreadDescription.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_void_p)]
kernel32.CloseHandle.argtypes = kernel32.LocalFree.argtypes = [ctypes.c_void_p]


def find_process(text):
    """The process whose command line holds `text`."""
    # The search's own command line holds the text too, so it leaves itself and this script out.
    query = ("ConvertTo-Json @(Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -like '*" + text + "*' "
             "-and $_.ProcessId -ne $PID -and $_.CommandLine -notlike '*measure.py*' } | "
             "Select-Object ProcessId, Name, CommandLine)")
    out = subprocess.run(["powershell", "-NoProfile", "-Command", query], capture_output=True, text=True).stdout
    return json.loads(out or "[]")


def sample(pid):
    """(process CPU seconds, private bytes, {thread id: (CPU seconds, context switches)})"""
    size = 1 << 21
    while True:
        buf = ctypes.create_string_buffer(size)
        status = ntdll.NtQuerySystemInformation(5, buf, size, None) & 0xFFFFFFFF   # every process, with its threads
        if status != 0xC0000004:   # the buffer was too small
            break
        size *= 2
    if status:
        raise OSError(f"NtQuerySystemInformation: {status:#x}")
    at = 0
    while True:
        step, count = struct.unpack_from("<II", buf, at)
        if struct.unpack_from("<Q", buf, at + 0x50)[0] == pid:
            user, kernel = struct.unpack_from("<QQ", buf, at + 0x28)
            private = struct.unpack_from("<Q", buf, at + 0xC8)[0]
            threads = {}
            for t in range(at + 0x100, at + 0x100 + 0x50 * count, 0x50):
                k, u = struct.unpack_from("<QQ", buf, t)
                threads[struct.unpack_from("<Q", buf, t + 0x30)[0]] = ((k + u) / 1e7, struct.unpack_from("<I", buf, t + 0x40)[0])
            return (user + kernel) / 1e7, private, threads
        if not step:
            raise SystemExit("The island has stopped.")
        at += step


def thread_name(tid):
    handle = kernel32.OpenThread(0x0800, False, tid)   # THREAD_QUERY_LIMITED_INFORMATION
    if not handle:
        return ""
    text = ctypes.c_void_p()
    kernel32.GetThreadDescription(handle, ctypes.byref(text))
    name = ctypes.wstring_at(text) if text else ""
    kernel32.LocalFree(text)
    kernel32.CloseHandle(handle)
    return name


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--seconds", type=float, default=20)
    ap.add_argument("--find", default="-tool-mod*dynamic-islet", help="text in the command line of the process to measure (* for anything)")
    args = ap.parse_args()

    found = find_process(args.find)
    if len(found) != 1:
        raise SystemExit("\n".join(["Not exactly one process matches:"] + [f"  {p['ProcessId']} {p['CommandLine']}" for p in found]))
    pid = found[0]["ProcessId"]
    before, _, old = sample(pid)
    start = time.perf_counter()
    time.sleep(args.seconds)
    after, private, new = sample(pid)
    took = time.perf_counter() - start

    rows = []
    for tid, (cpu, switches) in new.items():
        cpu0, switches0 = old.get(tid, (0.0, 0))
        rows.append(((cpu - cpu0) / took * 100, (switches - switches0) / took, tid))
    print("% of one core   switches/s   thread")
    for percent, switches, tid in sorted(rows, reverse=True):
        if percent >= 0.05 or switches >= 1:
            print(f"{percent:13.1f} {switches:12.0f}   {thread_name(tid) or f'(no name, {tid})'}")
    print(f"{(after - before) / took * 100:13.1f} {sum(r[1] for r in rows):12.0f}   in all: {len(new)} threads, {private / 2**20:.0f} MB private")


if __name__ == "__main__":
    main()
