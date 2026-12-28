#!/usr/bin/env python3
"""Static interrupt-path audit for Keyboard Light (the method is my USB 2.0 driver's audit). Written 2026-12-17.

BFSes the call graph from the routines that run below task level and reports every task-level-only primitive they
can reach. Comments and string literals are stripped FIRST (a name inside a comment is a phantom edge). The resident
fragment includes the other files below as text, so they are audited as one: a call into
KwXfer is followed into KwXfer's own body. A function defined twice (#ifdef) is audited as both bodies.

0.2d2: two classes of entry. The hardware-level ones (ENTRIES) may reach nothing in FORBIDDEN or SIH_ONLY; the
secondary interrupt handler (SIH_ENTRIES: the light's transfer) may reach SIH_ONLY, the KeyWest calls, but nothing
in FORBIDDEN.

Run it again after any change that moves work between execution levels, and after any change to a function that runs
at interrupt level.

    python3 -I irq-audit.py        exit 0 = clean
"""
import collections
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCES = [os.path.join(HERE, "kbdlight_resident.c"),
           os.path.join(HERE, "kbdlight_logic.h"),
           os.path.join(HERE, "..", "keywest", "keywest_i2c.h"),
           os.path.join(HERE, "..", "albook-probe", "probe_logic.h")]

# Below task level: the ADB service routine (the ADB interrupt), the four Time Manager tasks (two of them the
# popup's, 0.2d1), the JADBProc hook (inside ADBReInit, which a wake runs), and PostNM, which all of them call.
ENTRIES = ["KlSvc", "KlChkTask", "KlGapTask", "KlPopTask", "KlPopWaitTask", "KlJadb", "PostNM"]

# 0.2d2: secondary interrupt level. KlXferSih is passed as a pointer to CallSecondaryInterruptHandler2, which a call
# graph cannot follow, so it is an entry of its own. Everything FORBIDDEN is forbidden in it too; SIH_ONLY is allowed
# in it and forbidden from ENTRIES (the hardware-level ones), so a transfer can never start from an interrupt.
SIH_ENTRIES = ["KlXferSih"]
SIH_ONLY = {
    "KwXfer": "KeyWest transfer (only inside KlXferSih: one secondary interrupt handler at a time)",
    "KwWaitIsr": "KeyWest poll (only inside KlXferSih)", "KwRd": "KeyWest register (only inside KlXferSih)",
    "KwWr": "KeyWest register (only inside KlXferSih)",
}

FORBIDDEN = {
    # The File Manager: synchronous; from an interrupt it hangs the machine with no NMI (r18, n4, r95).
    "FSWrite": "File Manager", "FlushVol": "File Manager", "FSpCreate": "File Manager", "FSpOpenDF": "File Manager",
    "FSMakeFSSpec": "File Manager", "SetFPos": "File Manager", "GetEOF": "File Manager", "SetEOF": "File Manager",
    "FSClose": "File Manager", "FindFolder": "Folder Manager (File Manager)",
    # This extension's own log: it fills a buffer and flushes it with the File Manager.
    "Lg": "the log (File Manager when the buffer fills)", "LogF": "the log (File Manager when the buffer fills)",
    "LogFlush": "the log's File Manager flush", "LogFolder": "FindFolder", "LgStamp": "the log",
    "KwLog": "the log", "KwSnapshot": "the log", "TakePacket": "the log", "Drain": "the log",
    "LogAdbTable": "the log", "HookPass": "the log",
    # Text formatting: newlib's shared reentrancy state may be in use by the task-level code underneath.
    "snprintf": "newlib formatting (shared state)", "vsnprintf": "newlib formatting (shared state)",
    # Allocators and the Memory Manager.
    "NewPtrSys": "allocator", "NewPtrSysClear": "allocator", "NewPtr": "allocator", "DisposePtr": "allocator",
    "NewHandle": "allocator", "NewRoutineDescriptor": "Mixed Mode allocator", "NewNMUPP": "Mixed Mode allocator",
    "NewTimerUPP": "Mixed Mode allocator", "HoldMemory": "VM", "SetZone": "Memory Manager",
    "SystemZone": "Memory Manager", "GetZone": "Memory Manager", "BlockMove": "Memory Manager",
    "MakeDataExecutable": "code cache (installation)", "MakeParts": "allocators",
    # The light controller. Since 0.2d2 its transfer runs inside KlXferSih (secondary interrupt level, one handler at
    # a time with CPU Speed 0.1d4's and the CPU temperature module 1.9t1's on the same controller): KwXfer and its
    # register calls are SIH_ONLY below. The rest stays at task level: WriteLevel logs, and calls the handler.
    "KwReadRegs": "KeyWest registers (INIT time only)",
    "WriteLevel": "the light's write (task level: it calls KlXferSih and logs)", "LightPass": "the light's write",
    "CallSecondaryInterruptHandler2": "a secondary interrupt handler called (task level only: never from hardware "
                                      "interrupt level)",
    "TickCount": "nothing below task level calls it (0.2d2: the KeyWest's waits use UpTime, since whether TickCount "
                 "moves during a secondary interrupt handler's poll is not measured)",
    # The ADB table: changed only at task level.
    "SetADBInfo": "ADB table write (task level by design)", "TryHook": "SetADBInfo",
    "ADBReInit": "ADB bus reset and table rebuild (task level)", "QtPass": "ADBReInit",
    "CountADBs": "ADB table walk (task level by design)", "GetIndADB": "ADB table walk (task level by design)",
    "FindDevice": "ADB table walk (task level by design)",
    "GetADBInfo": "ADB table read (allowed only in the 2 s check)",
    # The Notification Manager: NMInstall is allowed only in PostNM; NMRemove only in the response.
    "NMInstall": "Notification Manager", "NMRemove": "Notification Manager (the response's)",
    # The Time Manager: PrimeTime re-arms from a task (allowed there); installing is task level.
    "PrimeTime": "Time Manager (allowed only where a task re-arms itself)", "InsXTime": "Time Manager install",
    "RmvTime": "Time Manager remove", "ArmGap": "PrimeTime from task level",
    "ArmPop": "PrimeTime from task level", "ArmPopWait": "PrimeTime from task level",
    # The level popup (0.2d1): windows, controls, QuickDraw, the Layer Manager -- the Toolbox, task level only, and
    # only in the front application's pass.
    "PopupPass": "the popup (Toolbox)", "PopShow": "the popup (Toolbox)", "PopCreate": "the popup (Toolbox)",
    "PopBar": "the popup (Toolbox)", "PopHide": "the popup (Toolbox)", "PopLabel": "the popup (Toolbox)",
    "PopIcons": "the popup (Toolbox)", "PopTraps": "the trap table", "FrontNow": "the Process Manager",
    "LoadIcons": "Resource Manager + allocators", "IconCopy": "Resource Manager + allocators",
    "LyRoot": "the Layer Manager", "LySwap": "the Layer Manager", "LySet": "the Layer Manager",
    "LyNew": "the Layer Manager", "DlgNewFeatures": "the Dialog Manager", "ApSetThemeTextColor": "Appearance",
    "NewControl": "Control Manager", "SetControlValue": "Control Manager", "DisposeDialog": "Dialog Manager",
    "DisposeWindow": "Window Manager", "SelectWindow": "Window Manager", "MoveWindow": "Window Manager",
    "ShowHide": "Window Manager", "BeginUpdate": "Window Manager", "EndUpdate": "Window Manager",
    "TETextBox": "TextEdit", "PlotIconSuite": "Icon Utilities", "NewIconSuite": "Icon Utilities",
    "AddIconToSuite": "Icon Utilities", "DisposeIconSuite": "Icon Utilities", "TextFont": "QuickDraw",
    "TextSize": "QuickDraw", "GetFontInfo": "QuickDraw", "SetPort": "QuickDraw", "GetPort": "QuickDraw",
    "SetGDevice": "QuickDraw", "GetGDevice": "QuickDraw", "GetMainDevice": "QuickDraw", "RGBForeColor": "QuickDraw",
    "RGBBackColor": "QuickDraw", "GetForeColor": "QuickDraw", "GetBackColor": "QuickDraw", "SetRect": "QuickDraw",
    "Gestalt": "Gestalt", "GetCurrentProcess": "Process Manager", "GetFrontProcess": "Process Manager",
    "SameProcess": "Process Manager", "NGetTrapAddress": "the trap table", "ReleaseResource": "Resource Manager",
    "CurResFile": "Resource Manager", "NewHandleSys": "allocator", "DisposeHandle": "allocator",
    "QtVolume": "the Button Manager's trap (QTEST)",
    # Mixed Mode calls out of our code: only the chain in KlSvc.
    "CallUniversalProc": "Mixed Mode call (allowed only for the chain in KlSvc)",
    # The Name Registry, the loader, resources.
    "RegistryEntryIterateCreate": "Name Registry", "RegistryEntryIterate": "Name Registry",
    "RegistryPropertyGet": "Name Registry", "RegistryPropertyGetSize": "Name Registry",
    "RegistryCStrEntryLookup": "Name Registry", "RegistryCStrEntryCreate": "Name Registry",
    "RegistryCStrEntryToPath": "Name Registry", "RegistryEntryIDDispose": "Name Registry",
    "RegistryEntryIDCopy": "Name Registry", "FindLmu": "Name Registry",
    "InstallDriverFromMemory": "Device Manager driver install", "Get1Resource": "Resource Manager",
    "GetMemFragment": "CFM loader", "FindSymbol": "CFM loader", "CloseConnection": "CFM loader",
    "KlInstall": "installation", "InstallMe": "installation", "ChainJadb": "installation",
}

# Calls that ARE reachable below task level on purpose, each with its reason. Never add one to silence a surprise.
ALLOWED = {
    # NMInstall only enqueues; the Notification Manager is documented as callable at interrupt time, and it is how
    # Sleep Assistant and the USB 2.0 driver reach task level (gNmFailed == 0 over thousands of posts there).
    ("PostNM", "NMInstall"),
    # GetADBInfo is a walk of the ADB Manager's table and a copy (ADBMgr.a FindFDBInfo + LoadBuf): no allocation,
    # no bus traffic. A torn read during a rebuild only marks the hook lost, which task level then checks again.
    ("KlChkTask", "GetADBInfo"),
    # A Time Manager task re-arming itself is the Time Manager's own documented pattern (NECQuiet's heartbeat).
    ("KlChkTask", "PrimeTime"),
    # The chain to Apple's routine is the point of the hook; Mixed Mode switches at interrupt time by design.
    ("KlSvc", "CallUniversalProc"),
}


def strip(t):
    out, i, n = [], 0, len(t)
    while i < n:
        c = t[i]
        if c == "/" and i + 1 < n and t[i + 1] == "*":
            j = t.find("*/", i + 2)
            i = (j + 2) if j != -1 else n
            out.append(" ")
        elif c == "/" and i + 1 < n and t[i + 1] == "/":
            j = t.find("\n", i)
            i = j if j != -1 else n
            out.append(" ")
        elif c in "\"'":
            q, i = c, i + 1
            while i < n and t[i] != q:
                i += 2 if t[i] == "\\" else 1
            i += 1
            out.append(" ")
        else:
            out.append(c)
            i += 1
    return "".join(out)


def main():
    clean = "\n".join(strip(open(p, encoding="utf-8", errors="replace").read()) for p in SOURCES)
    fn_re = re.compile(r"^[A-Za-z_][A-Za-z0-9_ \t\*]*?\b([A-Za-z_][A-Za-z0-9_]*)\s*\([^;{]*?\)\s*\{", re.M | re.S)
    funcs = {}
    for m in fn_re.finditer(clean):
        name, start = m.group(1), m.end() - 1
        depth, i, n = 0, start, len(clean)
        while i < n:
            if clean[i] == "{":
                depth += 1
            elif clean[i] == "}":
                depth -= 1
                if depth == 0:
                    break
            i += 1
        funcs[name] = funcs.get(name, "") + clean[start:i] + "\n"   # two definitions (#ifdef): both bodies (0.2d2)
    call_re = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")
    callees = {f: set(call_re.findall(b)) for f, b in funcs.items()}

    missing = [e for e in ENTRIES + SIH_ENTRIES if e not in funcs]
    if missing:
        print("!! entry point(s) not found: %s -- check ENTRIES" % missing)
        sys.exit(2)
    for must in ("KwXfer", "KwWaitIsr", "KwRd", "KwWr", "KwTicks", "WriteLevel"):
        if must not in funcs:
            print("!! %s was not parsed as a function: the audit would miss its body" % must)
            sys.exit(2)
    findings, allowed_hits = [], []

    def walk(entries, forbidden):
        seen, q = {}, collections.deque()
        for e in entries:
            seen[e] = [e]
            q.append(e)
        while q:
            fn = q.popleft()
            for c in sorted(callees.get(fn, ())):
                if c in forbidden:
                    (allowed_hits if (fn, c) in ALLOWED else findings).append((seen[fn] + [c], forbidden[c]))
                if c in funcs and c not in seen:
                    seen[c] = seen[fn] + [c]
                    q.append(c)
        return seen

    hw = walk(ENTRIES, dict(FORBIDDEN, **SIH_ONLY))
    sih = walk(SIH_ENTRIES, FORBIDDEN)
    seen = dict(hw, **sih)

    print("audited %s: %d functions, %d reachable below task level: %s"
          % (", ".join(os.path.relpath(p, HERE) for p in SOURCES), len(funcs), len(seen), " ".join(sorted(seen))))
    print("  at secondary interrupt level (KeyWest transfers allowed): %s" % " ".join(sorted(sih)))
    for path, why in allowed_hits:
        print("  (allowed by design) %s\n    %s" % (why, " -> ".join(path)))
    unused = sorted(a for a in ALLOWED if not any(p[-2:] == list(a) for p, _w in allowed_hits))
    for a in unused:
        print("  (an ALLOWED entry no path uses: %s -> %s; remove it if the design changed)" % a)
    if not findings:
        print("CLEAN -- no task-level-only primitive is reachable below task level.")
        sys.exit(0)
    print("!! %d VIOLATION(S):" % len(findings))
    for path, why in findings:
        print("  %s\n    %s" % (why, " -> ".join(path)))
    sys.exit(1)


main()
