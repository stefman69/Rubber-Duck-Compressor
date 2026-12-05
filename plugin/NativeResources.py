"""Register named artwork in the staged unsigned Windows PE and read it back.

No compiler resource-source assumptions; never touches the installed plugin.
"""
import ctypes as C
from ctypes import wintypes as W
from pathlib import Path
from .WindowsResources import NAMES

class WinResourceAPI:
    def __init__(self):
        self.dll = C.WinDLL('kernel32', use_last_error=True)
        self.begin = self.bind('BeginUpdateResourceW', W.HANDLE, W.LPCWSTR, W.BOOL)
        self.update = self.bind('UpdateResourceW', W.BOOL, W.HANDLE, W.LPCWSTR, W.LPCWSTR, W.WORD, C.c_void_p, W.DWORD)
        self.end = self.bind('EndUpdateResourceW', W.BOOL, W.HANDLE, W.BOOL)
        self.load = self.bind('LoadLibraryExW', W.HMODULE, W.LPCWSTR, W.HANDLE, W.DWORD)
        self.find = self.bind('FindResourceW', W.HANDLE, W.HMODULE, W.LPCWSTR, W.LPCWSTR)
        self.size = self.bind('SizeofResource', W.DWORD, W.HMODULE, W.HANDLE)
        self.load_resource = self.bind('LoadResource', W.HANDLE, W.HMODULE, W.HANDLE)
        self.lock = self.bind('LockResource', C.c_void_p, W.HANDLE)
        self.free = self.bind('FreeLibrary', W.BOOL, W.HMODULE)

    def bind(self, name, result, *args):
        f = getattr(self.dll, name); f.restype = result; f.argtypes = args; return f

    @staticmethod
    def fail(stage):
        raise OSError(C.get_last_error(), stage)

    def write(self, binary, assets):
        h = self.begin(str(binary), False)  # retain other existing resources
        if not h: self.fail('BeginUpdateResourceW')
        try:
            for name, kind, data in assets:
                buf = C.create_string_buffer(data)
                # Register neutral and en-US for deterministic lookup regardless of UI locale.
                for lang in (0, 0x409):
                    if not self.update(h, kind, name, lang, buf, len(data)):
                        self.fail('UpdateResourceW '+kind+'/'+name)
        except BaseException:
            self.end(h, True)  # discard all pending updates on failure
            raise
        if not self.end(h, False): self.fail('EndUpdateResourceW commit')

    def read(self, binary, assets):
        # Data/image mapping only: no DllMain or VST3 execution during byte verification.
        h = self.load(str(binary), None, 0x02 | 0x20)
        if not h: self.fail('LoadLibraryExW resource readback')
        try:
            result = []
            for name, kind, _ in assets:
                res = self.find(h, name, kind)
                if not res: self.fail('FindResourceW '+kind+'/'+name)
                size = self.size(h, res)
                handle = self.load_resource(h, res)
                ptr = self.lock(handle) if handle else None
                if not ptr or not size: self.fail('LoadResource/LockResource '+kind+'/'+name)
                result.append(C.string_at(ptr, size))
            return result
        finally:
            self.free(h)

def register_and_verify(binary, note=print, api=None):
    binary = Path(binary).resolve()
    resources = binary.parent.parent/'Resources'
    if not binary.is_file(): raise FileNotFoundError(binary)
    assets = []
    for name, kind, relative in NAMES:
        data = (resources/relative).read_bytes()
        if not data or (kind == 'PNG' and not data.startswith(b'\x89PNG\r\n\x1a\n')):
            raise ValueError('Invalid asset '+relative)
        assets.append((name, kind, data))
    api = api if api is not None else WinResourceAPI()
    note('NATIVE RESOURCES: register four named resources in staged PE')
    api.write(binary, assets)
    actual = api.read(binary, assets)
    if len(actual) != len(assets): raise RuntimeError('Incomplete resource readback')
    for (name, kind, data), received in zip(assets, actual):
        if received != data: raise RuntimeError('Native resource bytes differ: '+kind+'/'+name)
        note('PASS PE RESOURCE '+kind+'/'+name+' ('+str(len(data))+' bytes)')
