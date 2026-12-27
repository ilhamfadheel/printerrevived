"""Puts an .ico file inside a Windows program, so Explorer, the taskbar and shortcuts show it.

    python tools/embed-icon.py app.ico program.exe [more.exe ...]     (Windows only)

The Blood compiler has no setting for this. Uses the Windows resource API and then reads the result back.
"""
import ctypes
import pathlib
import struct
import sys
from ctypes import wintypes

RT_ICON, RT_GROUP_ICON, LANG = 3, 14, 0x0409


def parse(ico):
    """Returns [(16-byte directory entry without its offset, picture bytes)]."""
    reserved, kind, count = struct.unpack_from("<HHH", ico)
    assert (reserved, kind) == (0, 1) and count, "not an icon file"
    out = []
    for i in range(count):
        head = ico[6 + 16 * i:18 + 16 * i]
        size, offset = struct.unpack_from("<II", ico, 14 + 16 * i)
        assert offset + size <= len(ico), "truncated icon file"
        out.append((head, ico[offset:offset + size]))
    return out


def group(images):
    """The directory Windows keeps in the program: the same entries, with numbers instead of offsets."""
    return struct.pack("<HHH", 0, 1, len(images)) + b"".join(
        head + struct.pack("<H", i) for i, (head, _) in enumerate(images, 1))


def embed(images, exe):
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.BeginUpdateResourceW.restype = wintypes.HANDLE
    k.BeginUpdateResourceW.argtypes = [wintypes.LPCWSTR, wintypes.BOOL]
    k.UpdateResourceW.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.c_void_p, wintypes.WORD, ctypes.c_char_p, wintypes.DWORD]
    k.EndUpdateResourceW.argtypes = [wintypes.HANDLE, wintypes.BOOL]
    h = k.BeginUpdateResourceW(str(exe), False)
    if not h:
        raise ctypes.WinError(ctypes.get_last_error())
    items = [(RT_ICON, i, data) for i, (_, data) in enumerate(images, 1)] + [(RT_GROUP_ICON, 1, group(images))]
    for kind, name, data in items:
        if not k.UpdateResourceW(h, kind, name, LANG, data, len(data)):
            raise ctypes.WinError(ctypes.get_last_error())
    if not k.EndUpdateResourceW(h, False):
        raise ctypes.WinError(ctypes.get_last_error())
    found = ctypes.windll.shell32.ExtractIconExW(str(exe), -1, None, None, 0)
    assert found == 1, f"{exe}: expected one icon, found {found}"
    print(f"{exe}: icon embedded, {len(images)} sizes")


if __name__ == "__main__":
    pictures = parse(pathlib.Path(sys.argv[1]).read_bytes())
    for program in sys.argv[2:]:
        embed(pictures, pathlib.Path(program).resolve())
