---
name: acad-memory-leak
description: This skill should be used when the user says "check for memory leak", "detect memory leak in AutoCAD", "detect memory leak in RealDWG", "validate memory leak fix", "measure memory growth", "my AutoCAD plugin leaks memory", "AcDbMText leak", "acdb leaks", "private bytes growing", "instrument memory leak", or asks to verify whether a fix eliminated a leak in an AutoCAD or RealDWG C++ project.
version: 0.1.0
---

# AutoCAD / RealDWG Memory Leak Instrumentation

Instrument, measure, and verify memory leaks in AutoCAD or RealDWG C++ projects.
Applies to RealDWG standalone executables and AutoCAD ARX/DBX plugins.

## What This Skill Does

1. **Confirm** — establish whether a leak exists using Private Bytes metering
2. **Size** — quantify leak rate (MB per iteration / per call)
3. **Isolate** — distinguish heap leak vs VirtualAlloc pool leak
4. **Verify** — confirm a fix eliminated the leak by comparing before/after runs

Read `core/workflow.md` for the full step-by-step procedure.
Read `core/output-format.md` for how to interpret and present results.

---

## Quick Start

### Step 1 — Metering (no elevation)

```powershell
$env:PAUSE_BEFORE_MS = "3000"
$env:PAUSE_AFTER_MS  = "5000"

.\scripts\run_with_metering.ps1 `
    -ExePath "<path-to-repro.exe>" `
    -Iterations 50 -Mode writeread `
    -Tag leak -OutDir .\evidence
```

Pass = `Last MB ≈ First MB`. Fail = `Last MB >> First MB`.

### Step 2 — ETW / WPA trace (Admin, when Step 1 confirms leak)

```powershell
.\scripts\run_with_wpa.ps1 `
    -ExePath "<path-to-repro.exe>" `
    -Iterations 10 -Mode writeread `
    -Tag leak_etw -OutDir .\evidence `
    -AcadSymSrv -OpenWpa
```

WPA: **Memory → VirtualAlloc Commit Lifetime → Outstanding Commits by Stack**
Filter process, sort Size desc → top Autodesk frame = leaking site.

### Step 3 — Verify fix

Re-run Step 1 with patched DLL, `-Tag fixed`. Flat curve = leak gone.

---

## Repro Templates

- `templates/example/` — RealDWG repro exe (`leaktest.cpp` + `leaktest.vcxproj`)
- `templates/arx/` — AutoCAD ARX plugin template (`leak_repro_arx.cpp`)

## Scripts

| Script | Purpose | Elevation |
|---|---|---|
| `scripts/run_with_metering.ps1` | Private Bytes CSV | No |
| `scripts/memxperfex.bat` | xperf heap trace (interactive) | Yes |
| `scripts/run_with_wpa.ps1` | ETW + WPA auto-launch | Yes |
| `scripts/dump_regions.ps1` | VirtualQueryEx snapshot | No |
| `scripts/plot_leak.py` | Leak vs fixed chart | No |

## Symbol Server

Public: `https://symbols.autodesk.com`
If 404 → raise ticket at **https://aps.autodesk.com/get-help** with CSV + ETL.
See `core/workflow.md` § Symbol Server for full setup.
