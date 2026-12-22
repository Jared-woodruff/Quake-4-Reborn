#!/usr/bin/env python3
"""Checks that a build of Quake4Reborn.exe can load on Windows XP SP3 (32-bit).

Windows XP refuses an exe that it cannot load, usually with an unhelpful
message, when:
  * the PE header asks for a newer subsystem or OS version
    ("not a valid Win32 application");
  * it imports a function that XP's DLLs do not export
    ("The procedure entry point ... could not be located");
  * it imports a DLL that XP does not have (api-ms-win-*, the VC++ runtime
    DLLs, dwmapi, ...);
  * its load-config directory has a size the XP loader does not accept;
  * its manifest is malformed, asks for an assembly XP lacks, or uses the
    asm.v3 trustInfo namespace.

Functions that only exist on newer Windows must be loaded at run time with
sys_fn() (GetProcAddress), so they never appear in the import table.

Every imported function must be in ALLOWED below: a list of functions
checked against XP SP3's DLLs. A new import fails the check until it has
been verified and added.

It also disassembles the exe (dumpbin, from the MSVC tools that build.cmd
puts on PATH) and fails on any instruction newer than SSE1: the build targets
/arch:SSE so Athlon XP / Pentium III machines can run it, but intrinsics such
as __popcnt or _mm_mfence compile whatever /arch says. Without dumpbin that
part is skipped, and the last line says so.

Usage:
    python tools/check_xp.py build/Quake4Reborn.exe
    python tools/check_xp.py build/Quake4Reborn.exe --list   (print imports)

Plain Python 3, no packages needed. Exit code 0 = OK, 1 = problems found.
"""
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import xml.dom.minidom

# ---------------------------------------------------------------------------
# Functions checked to exist in Windows XP SP3 (32-bit), by DLL. All of them
# date from Windows 2000 or earlier. Add a function only after checking that
# XP SP3 exports it ("Minimum supported client: Windows 2000 / XP" in the
# Win32 docs; if the docs say Vista, load it with sys_fn instead).
def _names(text):
    return set(text.split())

ALLOWED = {
    "kernel32.dll": _names("""
        CloseHandle CopyFileW CreateDirectoryW CreateEventW CreateFileW CreateMutexW
        CreateFileMappingW MapViewOfFile FlushViewOfFile UnmapViewOfFile
        FileTimeToSystemTime SystemTimeToTzSpecificLocalTime GetSystemTimeAsFileTime
        CreateProcessW CreateThread CreateToolhelp32Snapshot DeleteFileW ExitProcess
        ExpandEnvironmentStringsW FindClose FindFirstFileW FindNextFileW FindResourceW
        FlushFileBuffers FormatMessageW GetCommandLineW GetCurrentProcess GetDriveTypeW
        GetEnvironmentVariableW GetExitCodeProcess GetFileAttributesExW GetFileAttributesW
        GetFileSize GetFullPathNameW GetLastError GetLocalTime GetLogicalDriveStringsW
        GetModuleFileNameW GetModuleHandleW GetProcAddress GetProcessHeap GetSystemDirectoryW
        GetSystemInfo GetTickCount GetVersionExW GlobalAlloc GlobalFree GlobalLock GlobalMemoryStatusEx GlobalUnlock
        HeapAlloc HeapFree HeapReAlloc LoadLibraryW LoadResource LocalFree LockResource
        MoveFileExW MultiByteToWideChar OutputDebugStringA Process32FirstW Process32NextW
        QueryPerformanceCounter QueryPerformanceFrequency ReadFile ReleaseMutex SetEnvironmentVariableW
        SetErrorMode SetEvent SetFileAttributesW SetFilePointer SetThreadPriority
        SizeofResource WaitForSingleObject WideCharToMultiByte WriteFile lstrcmpiW
        Sleep GetCurrentProcessId GetCurrentThreadId OpenProcess TerminateProcess ResetEvent
        WaitForMultipleObjects InitializeCriticalSection InitializeCriticalSectionAndSpinCount EnterCriticalSection
        LeaveCriticalSection DeleteCriticalSection RemoveDirectoryW GetTempPathW
        GetFileSizeEx SetFilePointerEx GetDiskFreeSpaceExW SetEndOfFile lstrlenW
        IsProcessorFeaturePresent CopyFileExW GetShortPathNameW SetLastError
        CreateJobObjectW SetInformationJobObject AssignProcessToJobObject ResumeThread
        GetCurrentThread
    """),
    "user32.dll": _names("""
        BeginPaint CloseClipboard CreateWindowExW DefWindowProcW DestroyWindow DispatchMessageW
        EndPaint EnumDisplayDevicesW EnumDisplaySettingsW EnumWindows FindWindowW GetCapture
        GetClassNameW GetClientRect GetClipboardData GetDC GetKeyState GetMonitorInfoW
        GetSystemMetrics GetWindowLongW GetWindowPlacement GetWindowRect
        GetWindowThreadProcessId IsIconic IsWindowVisible IsZoomed LoadCursorW LoadIconW
        LoadImageW MessageBeep MessageBoxA MessageBoxW MonitorFromRect MonitorFromWindow
        MsgWaitForMultipleObjects OpenClipboard PeekMessageW PostMessageW PostQuitMessage
        RegisterClassExW RegisterClassW ReleaseCapture ReleaseDC ScreenToClient SendMessageW
        SetCapture SetCursor SetForegroundWindow SetWindowLongW SetWindowPos ShowWindow
        SystemParametersInfoW TrackMouseEvent TranslateMessage UpdateWindow
        InvalidateRect GetCursorPos ClientToScreen SetTimer KillTimer EmptyClipboard
        GetKeyboardLayout MapVirtualKeyExA OffsetRect GetDoubleClickTime GetMessageTime
        SetClipboardData SetWindowTextW GetForegroundWindow
    """),
    "gdi32.dll": _names("""
        AddFontMemResourceEx BitBlt ChoosePixelFormat CreateCompatibleDC CreateDIBSection
        CreateFontW DeleteObject GetDeviceCaps GetGlyphIndicesW GetGlyphOutlineW GetTextExtentPoint32W
        GetTextMetricsW SelectObject SetPixelFormat RemoveFontMemResourceEx StretchDIBits
        DeleteDC SwapBuffers
    """),
    "advapi32.dll": _names("""
        RegCloseKey RegEnumKeyExW RegOpenKeyExW RegQueryValueExW RegCreateKeyExW
        RegSetValueExW RegDeleteValueW RegEnumValueW
    """),
    "shell32.dll": _names("""
        CommandLineToArgvW SHBrowseForFolderW SHGetFolderPathW SHGetPathFromIDListW
        ShellExecuteExW ShellExecuteW SHFileOperationW DragQueryFileW DragFinish
        DragAcceptFiles
    """),
    "ole32.dll": _names("""
        CoTaskMemFree OleInitialize OleUninitialize CoInitialize CoInitializeEx
        CoUninitialize CoCreateInstance
    """),
    "comdlg32.dll": _names("GetOpenFileNameW GetSaveFileNameW CommDlgExtendedError"),
    "opengl32.dll": _names("""
        glGetError glGetFloatv glGetIntegerv glGetString wglCreateContext wglDeleteContext
        wglMakeCurrent wglGetProcAddress
    """),
}

# Common functions that are NOT on XP, with what to do instead. A hit here
# gives a clearer error than the allowlist alone.
NOT_ON_XP = {
    "GetTickCount64": "Vista+. Use GetTickCount, or load it with sys_fn.",
    "GetFileInformationByHandleEx": "Vista+. Use GetFileInformationByHandle.",
    "InitializeCriticalSectionEx": "Vista+. Use InitializeCriticalSectionAndSpinCount.",
    "InitializeSRWLock": "Vista+. Use a CRITICAL_SECTION.",
    "AcquireSRWLockExclusive": "Vista+. Use a CRITICAL_SECTION.",
    "InitializeConditionVariable": "Vista+. Use events.",
    "InitOnceExecuteOnce": "Vista+.",
    "CreateEventExW": "Vista+. Use CreateEventW.",
    "CreateMutexExW": "Vista+. Use CreateMutexW.",
    "CreateSemaphoreExW": "Vista+. Use CreateSemaphoreW.",
    "GetLocaleInfoEx": "Vista+. Use GetLocaleInfoW.",
    "LCMapStringEx": "Vista+. Use LCMapStringW.",
    "CompareStringEx": "Vista+. Use CompareStringW.",
    "FlsAlloc": "Vista+ (Server 2003). Use TlsAlloc.",
    "GetQueuedCompletionStatusEx": "Vista+.",
    "QueryFullProcessImageNameW": "Vista+. Use GetModuleFileNameExW or sys_fn.",
    "GetFinalPathNameByHandleW": "Vista+.",
    "CreateSymbolicLinkW": "Vista+.",
    "SetFileInformationByHandle": "Vista+.",
    "GetErrorMode": "Vista+. SetErrorMode returns the old mode.",
    "SetThreadErrorMode": "Windows 7+. Use SetErrorMode.",
    "RegGetValueW": "XP x64/Vista+. Use RegQueryValueExW.",
    "RegDeleteKeyExW": "Vista+ (XP x64). Use RegDeleteKeyW.",
    "RegDeleteTreeW": "Vista+. Use SHDeleteKeyW.",
    "SHGetKnownFolderPath": "Vista+. Use SHGetFolderPathW, or sys_fn.",
    "SHCreateItemFromParsingName": "Vista+.",
    "SHOpenFolderAndSelectItems": "Exists on XP but load it with sys_fn: missing on 2000.",
    "SetProcessDPIAware": "Vista+. Declare DPI awareness in the manifest.",
    "SetProcessDpiAwareness": "Windows 8.1+ (shcore).",
    "SetProcessDpiAwarenessContext": "Windows 10 1703+.",
    "GetDpiForWindow": "Windows 10 1607+. Load it with sys_fn.",
    "GetDpiForMonitor": "Windows 8.1+ (shcore). Load it with sys_fn.",
    "AdjustWindowRectExForDpi": "Windows 10 1607+. Load it with sys_fn.",
    "EnableNonClientDpiScaling": "Windows 10 1607+. Load it with sys_fn.",
    "SystemParametersInfoForDpi": "Windows 10 1607+.",
    "ChangeWindowMessageFilter": "Vista+.",
    "ChangeWindowMessageFilterEx": "Windows 7+.",
    "RegisterTouchWindow": "Windows 7+.",
    "GetDisplayConfigBufferSizes": "Windows 7+.",
    "QueryDisplayConfig": "Windows 7+.",
    "DwmExtendFrameIntoClientArea": "Vista+ (dwmapi). Load it with sys_fn.",
    "DwmSetWindowAttribute": "Vista+ (dwmapi). Load it with sys_fn.",
    "DwmIsCompositionEnabled": "Vista+ (dwmapi). Load it with sys_fn.",
    "TaskDialogIndirect": "Vista+ (comctl32 v6). Use MessageBoxW.",
    "TaskDialog": "Vista+ (comctl32 v6). Use MessageBoxW.",
    "GetLogicalProcessorInformation": "Added in XP SP3; load it with sys_fn so older XP builds still start.",
    "Wow64DisableWow64FsRedirection": "Load it with sys_fn: missing on 32-bit XP.",
    "Wow64RevertWow64FsRedirection": "Load it with sys_fn: missing on 32-bit XP.",
    "K32GetModuleFileNameExW": "Windows 7+. Use psapi's GetModuleFileNameExW or sys_fn.",
    "K32EnumProcesses": "Windows 7+. Use psapi's EnumProcesses or sys_fn.",
    "GetSystemTimePreciseAsFileTime": "Windows 8+.",
    "CancelIoEx": "Vista+.",
    "WerRegisterFile": "Vista+.",
}

# Instructions with xmm operands that SSE1 has (Pentium III / Athlon XP). The
# build uses /arch:SSE; anything else on an xmm register is SSE2 or later and
# would crash an Athlon XP.
SSE1_XMM = set("""
    addps addss andnps andps cmpps cmpss comiss cvtpi2ps cvtps2pi cvtsi2ss cvtss2si
    cvttps2pi cvttss2si divps divss maxps maxss minps minss movaps movhlps movhps
    movlhps movlps movmskps movntps movss movups mulps mulss orps rcpps rcpss
    rsqrtps rsqrtss shufps sqrtps sqrtss subps subss ucomiss unpckhps unpcklps xorps
""".split())
SSE1_CMP_PREFIX = ("cmp",)   # cmpeqss, cmpltps, cmpnless ...: the ps/ss forms are SSE1

# Newer instructions that need no xmm register. Everything on ymm and zmm, and
# every other mnemonic that starts with v, is AVX.
LATER = set("""
    paddq psubq pmuludq movnti mfence lfence clflush clflushopt clwb fisttp monitor mwait
    pabsb pabsw pabsd palignr phaddw phaddd phaddsw phsubw phsubd phsubsw pmaddubsw pmulhrsw
    pshufb psignb psignw psignd popcnt lzcnt tzcnt crc32 movbe andn bextr blsi blsmsk blsr bzhi
    mulx pdep pext rorx sarx shlx shrx adcx adox rdtscp rdrand rdseed xgetbv xsetbv xsave xrstor
    aesenc aesdec pclmulqdq prefetchw prefetchwt1
""".split())

# DLLs that do not exist on XP at all.
BAD_DLL_PREFIXES = ("api-ms-win-", "ext-ms-win-", "vcruntime", "msvcp", "ucrtbase",
                    "msvcr1", "msvcr7", "msvcr8", "msvcr9", "concrt", "dwmapi", "shcore",
                    "d2d1", "dwrite", "d3d11", "dxgi", "bcrypt", "ncrypt", "propsys")

# ---------------------------------------------------------------------------
class PE:
    def __init__(self, data):
        self.d = data
        if data[:2] != b"MZ":
            raise ValueError("not an MZ executable")
        self.pe = struct.unpack_from("<I", data, 0x3C)[0]
        if data[self.pe:self.pe + 4] != b"PE\0\0":
            raise ValueError("no PE signature")
        (self.machine, nsec, self.timestamp, _, _, optsize, self.characteristics) = \
            struct.unpack_from("<HHIIIHH", data, self.pe + 4)
        self.opt = self.pe + 24
        self.magic = struct.unpack_from("<H", data, self.opt)[0]
        if self.magic != 0x10B:
            raise ValueError("not a 32-bit (PE32) image, magic 0x%X" % self.magic)
        o = self.opt
        self.entry = struct.unpack_from("<I", data, o + 16)[0]
        self.os_ver = struct.unpack_from("<HH", data, o + 40)
        self.sub_ver = struct.unpack_from("<HH", data, o + 48)
        self.win32ver = struct.unpack_from("<I", data, o + 52)[0]
        self.subsystem, self.dllchars = struct.unpack_from("<HH", data, o + 68)
        ndirs = struct.unpack_from("<I", data, o + 92)[0]
        self.dirs = [struct.unpack_from("<II", data, o + 96 + 8 * i) for i in range(min(ndirs, 16))]
        while len(self.dirs) < 16:
            self.dirs.append((0, 0))
        self.sections = []
        so = self.opt + optsize
        for i in range(nsec):
            name, vsize, va, rawsize, rawptr = struct.unpack_from("<8sIIII", data, so + 40 * i)
            self.sections.append((name.rstrip(b"\0").decode("latin-1"), va, max(vsize, rawsize), rawptr, rawsize))

    def off(self, rva):
        for _, va, size, rawptr, rawsize in self.sections:
            if va <= rva < va + size:
                if rva - va >= rawsize:
                    raise ValueError("RVA 0x%X is in uninitialised data" % rva)
                return rawptr + rva - va
        raise ValueError("RVA 0x%X is outside every section" % rva)

    def cstr(self, rva):
        o = self.off(rva)
        e = self.d.index(b"\0", o)
        return self.d[o:e].decode("latin-1")

    def u32(self, rva):
        return struct.unpack_from("<I", self.d, self.off(rva))[0]

    def _thunks(self, rva):
        names = []
        while True:
            t = self.u32(rva)
            if t == 0:
                break
            if t & 0x80000000:
                names.append("#%d" % (t & 0xFFFF))
            else:
                names.append(self.cstr(t + 2))
            rva += 4
        return names

    def imports(self):
        """[(dll, [function names]), ...] from the normal import table."""
        rva, size = self.dirs[1]
        out = []
        if not rva:
            return out
        while True:
            oft, _, _, name, ft = struct.unpack_from("<IIIII", self.d, self.off(rva))
            if name == 0 and ft == 0:
                break
            out.append((self.cstr(name), self._thunks(oft or ft)))
            rva += 20
        return out

    def delay_imports(self):
        rva, size = self.dirs[13]
        out = []
        if not rva:
            return out
        while True:
            attrs, name, _, _, int_rva, _, _, _ = struct.unpack_from("<8I", self.d, self.off(rva))
            if name == 0:
                break
            out.append((self.cstr(name), self._thunks(int_rva)))
            rva += 32
        return out

    def resources(self, want_type):
        """[(id, bytes), ...] of every resource of the given integer type."""
        base, size = self.dirs[2]
        if not base:
            return []
        found = []

        def walk(dir_off, level, name):
            nnamed, nid = struct.unpack_from("<HH", self.d, self.off(base + dir_off) + 12)
            for i in range(nnamed + nid):
                ident, target = struct.unpack_from("<II", self.d, self.off(base + dir_off) + 16 + 8 * i)
                if level == 0 and ident != want_type:
                    continue
                if target & 0x80000000:
                    walk(target & 0x7FFFFFFF, level + 1, ident if level == 1 else name)
                else:
                    drva, dsize = struct.unpack_from("<II", self.d, self.off(base + target))
                    o = self.off(drva)
                    found.append((name, self.d[o:o + dsize]))

        walk(0, 0, None)
        return found


def newer_instruction(line):
    """The mnemonic if this line of a disassembly needs more than SSE1, else None."""
    m = re.match(r"\s*[0-9A-F]{8}: ([a-z]\w*)", line)
    if not m:
        return None                      # labels, and data shown as hex bytes
    ins = m.group(1)
    if ins in LATER or "ymm" in line or "zmm" in line or (ins[0] == "v" and ins not in ("verr", "verw")):
        return ins
    if "xmm" in line and ins not in SSE1_XMM and not (ins.startswith(SSE1_CMP_PREFIX) and ins.endswith(("ps", "ss"))):
        return ins
    return None


def check_instructions(pe, problems, notes):
    """Disassemble with dumpbin (from the MSVC tools) and reject anything newer than SSE1.
    Returns False when that wasn't possible."""
    dumpbin = shutil.which("dumpbin")
    if not dumpbin:
        notes.append("dumpbin not on PATH: instruction set not checked (build.cmd checks it)")
        return False
    # A copy without its debug directory: dumpbin would look every address up in
    # the PDB, which takes half a minute.
    exe = bytearray(pe.d)
    struct.pack_into("<II", exe, pe.opt + 96 + 8 * 6, 0, 0)
    with tempfile.TemporaryDirectory(prefix="q4r_xp_", ignore_cleanup_errors=True) as tmp:
        copy = os.path.join(tmp, "check.exe")
        with open(copy, "wb") as f:
            f.write(exe)
        run = subprocess.run([dumpbin, "/nologo", "/disasm:nobytes", copy],
                             capture_output=True, text=True, errors="replace")
    count, bad = 0, {}
    for line in run.stdout.splitlines():
        if re.match(r"\s*[0-9A-F]{8}: [a-z]", line):
            count += 1
            ins = newer_instruction(line)
            if ins:
                bad.setdefault(ins, line.strip())
    if run.returncode or not count:
        problems.append("dumpbin could not disassemble the exe (exit code %d): %s"
                        % (run.returncode, (run.stdout + run.stderr).strip()[-200:]))
        return False
    notes.append("%d instructions%s" % (count, "" if bad else ", none newer than SSE1"))
    for ins, example in sorted(bad.items()):
        problems.append("instruction %s needs a newer CPU than an Athlon XP, e.g. %s" % (ins, example))
    return True


def check_manifest(ident, text, problems):
    """What XP's side-by-side loader (and today's) refuses to start."""
    if ident != 1:
        problems.append("manifest has resource id %s; Windows reads only id 1 from an exe" % ident)
    try:
        doc = xml.dom.minidom.parseString(text)
    except Exception as e:  # noqa: BLE001 - any parse error is a problem
        problems.append("manifest is not well-formed XML: %s" % e)
        return
    for el in doc.getElementsByTagNameNS("*", "assemblyIdentity"):
        name, version = el.getAttribute("name"), el.getAttribute("version")
        if not re.fullmatch(r"\d{1,5}(\.\d{1,5}){3}", version):
            problems.append('manifest: %s has version "%s"; it takes four numbers, such as 1.5.0.0' % (name, version))
        if el.getAttribute("processorArchitecture").lower() != "x86":
            problems.append('manifest: %s is for "%s", not x86' % (name, el.getAttribute("processorArchitecture")))
        if el.parentNode.localName == "dependentAssembly" and \
                (name != "Microsoft.Windows.Common-Controls" or version != "6.0.0.0"):
            problems.append("manifest asks for %s %s, which XP does not have" % (name, version))
    for el in doc.getElementsByTagNameNS("*", "requestedExecutionLevel"):
        if el.getAttribute("level") not in ("asInvoker", "highestAvailable", "requireAdministrator"):
            problems.append('manifest: "%s" is no execution level' % el.getAttribute("level"))
    # XP before SP3 can restart the PC over a trustInfo in the asm.v3 namespace
    for el in doc.getElementsByTagNameNS("*", "trustInfo"):
        if el.namespaceURI == "urn:schemas-microsoft-com:asm.v3":
            problems.append("manifest trustInfo uses asm.v3; use urn:schemas-microsoft-com:asm.v2 for XP")


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    path = argv[1]
    with open(path, "rb") as f:
        data = f.read()
    pe = PE(data)
    problems, notes = [], []

    imports = pe.imports()
    delay = pe.delay_imports()
    if "--list" in argv:
        for dll, funcs in imports + [(d + " (delay)", f) for d, f in delay]:
            print(dll)
            for fn in sorted(funcs):
                print("   ", fn)
        return 0

    # ---- header
    if pe.machine != 0x14C:
        problems.append("machine is 0x%X, not i386 (0x14C)" % pe.machine)
    if pe.subsystem != 2:
        notes.append("subsystem %d (2 = Windows GUI)" % pe.subsystem)
    if pe.sub_ver > (5, 1):
        problems.append("subsystem version %d.%02d: XP needs 5.01 or lower (link /SUBSYSTEM:WINDOWS,5.01)" % pe.sub_ver)
    if pe.os_ver > (5, 1):
        problems.append("OS version %d.%d: XP needs 5.1 or lower (link /OSVERSION:5.1)" % pe.os_ver)
    if pe.win32ver:
        problems.append("Win32VersionValue is %d; it must be 0" % pe.win32ver)

    # ---- load config: the Win32 docs say XP needs a size of 64 for x86 images.
    # This build has none (no CRT), so this only matters if one is added later.
    lc_rva, lc_size = pe.dirs[10]
    if lc_rva and lc_size != 64:
        problems.append("load-config directory is %d bytes; XP takes only 64 for x86" % lc_size)
    notes.append("load config: %s" % ("%d bytes" % lc_size if lc_rva else "none"))

    # ---- TLS callbacks run before the entry point; fine on XP for an exe, but note them
    if pe.dirs[9][0]:
        notes.append("has a TLS directory (fine for an exe on XP; never for a DLL loaded with LoadLibrary)")

    # ---- imports
    for dll, funcs in imports + delay:
        low = dll.lower()
        if low.startswith(BAD_DLL_PREFIXES):
            problems.append("imports %s, which XP does not have" % dll)
            continue
        allowed = ALLOWED.get(low)
        if allowed is None:
            problems.append("imports %s: not a checked XP DLL (add it to ALLOWED after checking)" % dll)
            continue
        for fn in funcs:
            if fn.startswith("#"):
                problems.append("%s!%s: import by ordinal; import by name instead" % (dll, fn))
            elif fn in NOT_ON_XP:
                problems.append("%s!%s: %s" % (dll, fn, NOT_ON_XP[fn]))
            elif fn not in allowed:
                problems.append("%s!%s is not in the XP allowlist: check that XP SP3 exports it, then add it" % (dll, fn))

    # ---- manifest
    manifests = pe.resources(24)
    if not manifests:
        notes.append("no manifest (no visual styles, no DPI awareness)")
    for ident, text in manifests:
        check_manifest(ident, text, problems)

    checked = check_instructions(pe, problems, notes)

    nfun = sum(len(f) for _, f in imports + delay)
    print("check_xp: %s" % path)
    print("  subsystem %d.%02d, OS %d.%d, %d DLLs, %d imported functions"
          % (pe.sub_ver + pe.os_ver + (len(imports) + len(delay), nfun)))
    for n in notes:
        print("  note:", n)
    for p in problems:
        print("  PROBLEM:", p)
    if problems:
        print("check_xp: FAILED (%d problem%s)" % (len(problems), "" if len(problems) == 1 else "s"))
        return 1
    print("check_xp: OK - loads on Windows XP SP3 and newer" if checked else
          "check_xp: OK as far as checked, but NOT the instruction set (run build.cmd for that)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
