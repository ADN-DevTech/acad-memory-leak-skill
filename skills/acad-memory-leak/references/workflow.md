# Detailed Instrumentation Workflow

## Environment Variables (leaktest.cpp / repro exe)

| Variable | Default | Effect |
|---|---|---|
| `PAUSE_BEFORE_MS` | 0 | Sleep before loop — lets metering script capture baseline |
| `PAUSE_AFTER_MS` | 0 | Sleep after loop — lets metering script capture peak |
| `CONTENT_REPEATS` | 2000 | MText payload repeats — controls leak magnitude per iter |
| `CONTENT_PLAIN` | 0 | `1` = plain text, `0` = formatted (`\fArial` codes) |
| `USE_RTF` | 0 | `1` = call `contentsRTF()` instead of `text()` — negative control |
| `WRITE_PATH` | `.\generated.dwg` | Output path for `writeread` mode |

**Always set `PAUSE_BEFORE_MS` and `PAUSE_AFTER_MS`** when using `run_with_metering.ps1`.
Without pauses the process may finish in <200ms — the 200ms poller captures zero samples
and no CSV is written.

---

## Repro Modes (leaktest.cpp)

| Mode | What it does | Leaks? |
|---|---|---|
| `writeread` | Write DWG → readDwgFile → text() per iter | Yes (file-loaded path) |
| `readfile` | readDwgFile existing DWG → text() per iter | Yes (file-loaded path) |
| `newentity` | new AcDbMText() + setContents() → text() per iter | No |
| `newdb` | new AcDbDatabase + new AcDbMText() → text() per iter | No |
| `shared` | one AcDbMText shared across all iters | No |

`newentity` / `newdb` / `shared` are negative controls — same API call, no leak.
If all modes leak, the leak is not path-specific and needs deeper investigation.

---

## Troubleshooting

### No CSV written after run

**Cause:** Process finished in <200ms — metering poller captured zero samples.
**Fix:** Set `PAUSE_BEFORE_MS` + `PAUSE_AFTER_MS` before running.

```powershell
$env:PAUSE_BEFORE_MS = "3000"
$env:PAUSE_AFTER_MS  = "5000"
```

### run_with_wpa.ps1 fails with "wpr -start failed"

**Cause:** Not running as Administrator, or a previous trace session was not stopped.
**Fix:**
```powershell
wpr -cancel    # stop any lingering session
# then re-run as Administrator
```

### memxperfex.bat fails with "0xB7 ERROR_ALREADY_EXISTS"

**Cause:** A previous xperf session is still active.
**Fix:**
```cmd
xperf -stop heapsession >nul 2>nul
xperf -stop >nul 2>nul
xperf -cancel >nul 2>nul
```

### leaktest.exe exits immediately with no output

**Cause:** Missing RealDWG DLLs — exe must run from the same directory as `acdb26.dll`.
**Fix:** Copy `leaktest.exe` + `leaktest.pdb` next to `acdb26.dll` in the SDK root.

### Private Bytes flat but heap or region snapshot shows growth

**Cause:** Allocator uses a pre-reserved pool — Private Bytes only grows when the pool
expands past its current reservation. Run more iterations (300+) to trigger expansion.

### WPA shows no outstanding allocations after process exits

**Cause:** `acdbCleanUp()` releases the pool at process exit — it runs before WPA
captures the final state. The leak exists during the run, not at exit.
**Fix:** Use `PAUSE_AFTER_MS` to pause before `acdbCleanUp()` runs, then stop the trace.
Or capture the ETL mid-run (interrupt the process with xperf attached).

---

## Iteration Count Guide

| Purpose | Iterations | Notes |
|---|---|---|
| Quick confirm | 10–20 | Fast, enough to see trend |
| Size the leak | 50 | ~7 min, enough for chart |
| Full repro | 300 | Matches original ACD-58279 evidence |
| Stress test | 1000+ | For borderline leaks or small payloads |

Reduce `CONTENT_REPEATS` to speed up per-iteration time:
- `CONTENT_REPEATS=200` → ~10× faster per iter, ~10× smaller leak per iter

---

## What "Private Bytes" Measures

Private Bytes = committed memory that cannot be shared with other processes.
This is the most reliable metric for leaks — it grows when the allocator commits
new pages and does not shrink when memory is logically freed into a pool.

Working Set is less reliable — the OS can trim it under memory pressure, making
a leak appear to "recover" even though the pages are still committed.

Always use `private_mb` from the CSV, not `working_mb`, for leak analysis.

---

## Distinguishing Heap vs VirtualAlloc Pool Leak

| Signal | Heap leak | VirtualAlloc pool leak |
|---|---|---|
| `dump_regions.ps1` after run | New entries in `Type=Private` by existing AllocBase | New large `Type=Private` AllocBase entries (16 MB chunks) |
| WPA Heap Allocations Outstanding | Shows leaked allocations | Empty or small |
| WPA VirtualAlloc Commit Lifetime | Small | Shows large outstanding reservations |
| Win32 heap count (Heap32List) | May increase | Unchanged |

ACD-58279 was a **GDI kernel object leak** (not heap, not VirtualAlloc) —
`HFONT` objects counted against the process GDI handle quota, not Private Bytes
directly. The Private Bytes growth came from the GDI kernel pool backing those handles.

---

## Complete Verification Checklist

```
[ ] Step 1: run_with_metering.ps1 -Tag leak    → Last MB >> First MB (leak confirmed)
[ ] Step 2: Apply fix (replace patched DLL)
[ ] Step 3: run_with_metering.ps1 -Tag fixed   → Last MB ≈ First MB (flat)
[ ] Step 4: plot_leak.py --leak ... --control . → Visual confirmation
[ ] Step 5: run_with_wpa.ps1 -Tag fixed_etw    → No outstanding allocs in WPA (optional)
```
