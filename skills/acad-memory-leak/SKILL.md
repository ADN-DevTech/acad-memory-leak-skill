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

Symbols resolve stack frames to function names. Without them, the ETL still identifies
the leaking DLL by address range. See `references/symbol-server.md` for setup.

---

## Step 0 — Identify the Target

Ask the user:
- **Target**: AutoCAD (`acad.exe` + ARX plugin) or RealDWG standalone exe?
- **Repro exe path**: path to the executable that exercises the leaking code
- **RealDWG SDK path** (if RealDWG): set `$env:REALDWG_SDK`
- **Iterations**: how many loop iterations to run (50 is enough to see a trend)

For AutoCAD, the repro must be an ARX plugin loaded via `APPLOAD` or `/b script.scr`.
See `../../arx/leak_repro_arx.cpp` for a template.

For RealDWG, see `../../example/leaktest.cpp` + `leaktest.vcxproj` for a complete
working repro. This is the canonical example from ACD-58279.

---

## Step 1 — Quick Metering (no elevation required)

Run first. Confirms leak exists and sizes it. Takes ~5–10 min for 50 iterations.

```powershell
$env:PAUSE_BEFORE_MS = "3000"   # baseline snapshot before loop
$env:PAUSE_AFTER_MS  = "5000"   # peak snapshot after loop

.\resources\run_with_metering.ps1 `
    -ExePath "<path-to-repro.exe>" `
    -Iterations 50 `
    -Mode writeread `
    -Tag leak `
    -OutDir .\evidence
```

**Interpret output:**

| Result | Meaning |
|---|---|
| `Last ≈ First` (flat) | No leak on this code path |
| `Last >> First` (growing) | Leak confirmed — proceed to Step 2 |
| Process exits in <200ms | No CSV written — add `PAUSE_BEFORE_MS`/`PAUSE_AFTER_MS` |

Run twice: once with leaking code (`-Tag leak`), once with fix or negative control
(`-Tag fixed`). The difference is the leak magnitude.

**Benchmark (ACD-58279, `AcDbMText::text()`):**

| Run | Iterations | First MB | Last MB |
|---|---|---|---|
| Leaked | 300 | 10.3 | 425+ |
| Fixed  | 50  | 7.3  | 10.7 |

---

## Step 2 — ETW / WPA Trace (elevation required)

Run when Step 1 confirms a leak. Captures VirtualAlloc + heap stacks so WPA can
show the exact leaking call site inside the Autodesk DLL.

```powershell
# Run as Administrator
.\resources\run_with_wpa.ps1 `
    -ExePath "<path-to-repro.exe>" `
    -Iterations 10 `
    -Mode writeread `
    -Tag leak_etw `
    -OutDir .\evidence `
    -AcadSymSrv -OpenWpa
```

**WPA analysis steps** (script prints these at end of run):
1. Open the `.etl` file in WPA
2. **Memory → VirtualAlloc Commit Lifetime** → Outstanding Commits by Stack
3. **Memory → Heap Allocations Outstanding** → Outstanding Heap Allocations by Stack
4. Filter `Process = <your exe>`, sort `Size` descending
5. Top frame inside `acdb*.dll` / `acpal.dll` = leaking allocator site

If Autodesk frames show as raw addresses (no function names) — symbols not yet
published for this build. See `references/symbol-server.md` and the support note below.

---

## Step 3 — Memory Region Snapshot (optional, no elevation)

Distinguishes heap leak from VirtualAlloc pool leak. Take two snapshots bracketing
the test loop, diff the CSVs.

```powershell
# Get PID (leaktest must be paused — set PAUSE_BEFORE_MS long enough)
$pid = (Get-Process leaktest -ErrorAction SilentlyContinue).Id

.\resources\dump_regions.ps1 -ProcId $pid -Tag before -OutDir .\evidence
# trigger the test loop
.\resources\dump_regions.ps1 -ProcId $pid -Tag after  -OutDir .\evidence
```

New large `Private` `AllocBase` entries in `after` that were not in `before` = leaked
pool region. If no new entries but Private Bytes grew → Win32 heap leak (Step 2 heap
graph is authoritative).

---

## Step 4 — Visualize (optional)

Generate a before/after chart from the two metering CSVs:

```bash
python resources/plot_leak.py \
    --leak    evidence/run_leak.csv \
    --control evidence/run_fixed.csv \
    --out     evidence/compare.png \
    --title   "MyPlugin::doWork() — before vs after fix"
```

---

## Step 5 — Verify Fix

Replace the patched DLL, re-run Step 1 with `-Tag fixed`. Pass condition:

```
Last Private MB ≈ First Private MB   (flat curve, <10% growth)
```

---

## AutoCAD (ARX) Workflow

For leaks only reproducible inside a live AutoCAD session:

```powershell
# 1. Launch AutoCAD with repro script
$acadExe = "C:\Program Files\Autodesk\AutoCAD 2027\acad.exe"
Start-Process $acadExe -ArgumentList "/b `"D:\dev\run_leak.scr`""

# 2. Get PID
$pid = (Get-Process acad).Id

# 3. Snapshot before LEAKTEST command
.\resources\dump_regions.ps1 -ProcId $pid -Tag before -OutDir .\evidence

# 4. Run LEAKTEST in AutoCAD, then snapshot after
.\resources\dump_regions.ps1 -ProcId $pid -Tag after  -OutDir .\evidence
```

Or attach xperf interactively:
```cmd
memxperfex.bat <PID>    # Admin CMD, then exercise AutoCAD, press any key to stop
```

See `../../arx/leak_repro_arx.cpp` for the ARX plugin template.

---

## When Symbols Are Missing

If WPA shows raw addresses for Autodesk DLL frames, the public symbol server
(`https://symbols.autodesk.com`) does not yet have PDBs for this build.

The ETL is still valuable — it identifies the leaking DLL by address range.

> Raise a ticket at **https://aps.autodesk.com/get-help** and attach:
> - Private Bytes CSV (`evidence/run_leak.csv`)
> - ETL file or WPA screenshot
> - DLL version: `(Get-Item acdb26.dll).VersionInfo`
>
> Autodesk support can reproduce internally with full symbols.

See `references/symbol-server.md` for full symbol path setup.

---

## Additional Resources

### Reference Files

- **`references/workflow.md`** — detailed instrumentation workflow, env-var reference,
  troubleshooting (process exits fast, no CSV written, ETW permission errors)
- **`references/symbol-server.md`** — symbol server setup, WPA symbol path configuration,
  internal vs public server, `symchk.exe` usage

### Scripts (`../../resources/`)

| Script | Purpose | Elevation |
|---|---|---|
| `run_with_metering.ps1` | Private Bytes CSV, 200ms polling | No |
| `memxperfex.bat` | Interactive xperf heap+kernel trace | Yes |
| `run_with_wpa.ps1` | ETW trace + WPA auto-launch | Yes |
| `dump_regions.ps1` | VirtualQueryEx region snapshot | No |
| `plot_leak.py` | Leak vs fixed chart (matplotlib) | No |

### Example Repro (`../../example/`)

- `leaktest.cpp` — canonical RealDWG repro (ACD-58279)
- `leaktest.vcxproj` — VS 2022 project, `$(REALDWG_SDK)` placeholder
