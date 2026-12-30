# G12-528: dump the scene shaders' binaries from the live flboot process.
# Guest VA X -> host X + 0x10000 (kLoadBias). Reads until s_endpgm or cap.
import ctypes as c
from ctypes import wintypes as w
import sys, os

k = c.WinDLL('kernel32', use_last_error=True)
psapi = c.WinDLL('psapi', use_last_error=True)

def api(name, result, *params):
    fn = getattr(k, name)
    fn.restype = result
    fn.argtypes = params
    return fn

OpenProcess = api('OpenProcess', w.HANDLE, w.DWORD, w.BOOL, w.DWORD)
ReadProcessMemory = api('ReadProcessMemory', w.BOOL, w.HANDLE, c.c_void_p, c.c_void_p, c.c_size_t, c.POINTER(c.c_size_t))
EnumProcesses = psapi.EnumProcesses
PROCESS_VM_READ = 0x10
PROCESS_QUERY_INFORMATION = 0x400

BIAS = 0x10000
SHADERS = [0x16da91000, 0x16da88700, 0x16da98a00, 0x16da9b000, 0x16da98c00, 0x16da9dc00, 0x16da9f100]
if len(sys.argv) > 1:
    SHADERS = [int(a, 16) for a in sys.argv[1:]]
CAP = 4096  # dwords

def find_pids(name='flboot.exe'):
    n = 4096
    pids = (w.DWORD * n)()
    cb = w.DWORD()
    EnumProcesses(pids, c.sizeof(pids), c.byref(cb))
    out = []
    for pid in pids[:cb.value // c.sizeof(w.DWORD)]:
        if not pid: continue
        h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, False, pid)
        if not h: continue
        buf = c.create_unicode_buffer(260)
        GetModuleBaseName = psapi.GetModuleBaseNameW
        GetModuleBaseName.argtypes = [w.HANDLE, w.HANDLE, w.LPWSTR, w.DWORD]
        GetModuleBaseName(h, None, buf, 260)
        if buf.value == name:
            out.append(pid)
        k.CloseHandle(h)
    return out

def read_mem(h, addr, dwords):
    buf = (c.c_uint32 * dwords)()
    got = c.c_size_t()
    ok = ReadProcessMemory(h, c.c_void_p(addr), buf, dwords * 4, c.byref(got))
    if not ok: return None
    return list(buf[:got.value // 4])

def main():
    pids = find_pids()
    if not pids:
        print('flboot.exe not found'); return 1
    h = OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, False, pids[0])
    print('attached pid', pids[0])
    os.makedirs('logs/shaders', exist_ok=True)
    for va in SHADERS:
        words = read_mem(h, va + BIAS, CAP)
        if not words or len(words) < 64:
            print(f'{va:#x}: unreadable'); continue
        # scan for s_endpgm (0xbf890000 family: opcode 610 = 0xbf890000 | 0)
        end = len(words)
        for i in range(16, len(words)):
            if words[i] == 0xbf890000:
                end = i + 1
                break
        path = f'logs/shaders/sh_{va:x}.bin'
        with open(path, 'wb') as f:
            import struct
            f.write(struct.pack(f'<{end}I', *words[:end]))
        print(f'{va:#x}: {end} dwords -> {path}')

if __name__ == '__main__':
    sys.exit(main() or 0)
