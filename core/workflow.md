# Instrumentation Workflow

## Environment Variables

| Variable | Default | Effect |
|---|---|---|
| `PAUSE_BEFORE_MS` | 0 | Sleep before loop — captures baseline snapshot |
| `PAUSE_AFTER_MS` | 0 | Sleep after loop — captures peak snapshot |
| `CONTENT_REPEATS` | 2000 | MText payload repeats — controls leak magnitude |
| `CONTENT_PLAIN` | 0 | `1` = plain text, `0` = formatted (`\fArial` codes) |
| `USE_RTF` | 0 | `1` = `contentsRTF()` instead of `text()` — negative control |
| `WRITE_PATH` | `.\generated.dwg` | Output DWG path for `writeread` mode |

**Always set `PAUSE_BEFORE_MS`/`PAUSE_AFTER_MS`** — without them the process may
finish in <200ms and the metering poller writes no CSV.

## Repro Modes

| Mode | Code path | Leaks |
|---|---|---|
| `writeread` | saveAs → readDwgFile → text() | Yes |
| `readfile` | readDwgFile existing → text() | Yes |
| `newentity` | new AcDbMText() → text() | No |
| `newdb` | new DB + new MText → text() | No |
| `shared` | one shared MText → text() | No |

`newentity` / `newdb` / `shared` are negative controls. If all modes leak, the leak
is not path-specific.

## Iteration Count Guide

| Purpose | Iterations |
|---|---|
| Quick confirm | 10–20 |
| Size the leak | 50 |
| Full repro | 300 |

Reduce `CONTENT_REPEATS` to speed up: `CONTENT_REPEATS=200` → ~10× faster per iter.

## Heap vs VirtualAlloc Pool

| Signal | Heap | VirtualAlloc pool |
|---|---|---|
| `dump_regions.ps1` | Existing AllocBase grows | New 16 MB Private entries appear |
| WPA Heap Outstanding | Shows leaked allocs | Empty |
| WPA VirtualAlloc Commit | Small | Large outstanding reservations |

## Symbol Server

### Configure _NT_SYMBOL_PATH

```powershell
$env:_NT_SYMBOL_PATH = "srv*C:\symbols*https://symbols.autodesk.com;srv*C:\symbols*https://msdl.microsoft.com/download/symbols"
wpa.exe "evidence\leak_etw.etl"
```

### Verify with symchk.exe

```powershell
& "C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\symchk.exe" `
    "D:\acad\AutoCAD 2027\acdb26.dll" `
    /s "srv*C:\symbols*https://symbols.autodesk.com" /v 2>&1 | `
    Select-String "PASSED|FAILED|HTTPGET"
```

PASSED → PDB cached, WPA resolves frames.
FAILED + HTTP 404 → PDB not published for this build.

### If Symbols Missing

WPA still identifies the leaking DLL by address range (hover the top outstanding
commit entry — tooltip shows module name even without PDB).

> Raise a ticket at **https://aps.autodesk.com/get-help**
> Attach: `evidence/run_leak.csv` + ETL + DLL version
> (`(Get-Item acdb26.dll).VersionInfo | Select FileVersion`)

## AutoCAD ARX Workflow

```powershell
# Launch AutoCAD with repro script
Start-Process "C:\...\acad.exe" -ArgumentList "/b `"D:\dev\run_leak.scr`""
$pid = (Get-Process acad).Id

# Snapshot before LEAKTEST command
.\scripts\dump_regions.ps1 -ProcId $pid -Tag before -OutDir .\evidence
# Run LEAKTEST in AutoCAD
.\scripts\dump_regions.ps1 -ProcId $pid -Tag after  -OutDir .\evidence
```

Or attach xperf interactively (Admin CMD):
```cmd
scripts\memxperfex.bat <PID>
```

## Troubleshooting

| Symptom | Cause | Fix |
|---|---|---|
| No CSV after run | Process exited in <200ms | Set `PAUSE_BEFORE_MS=3000` |
| `wpr -start failed` | Not Admin / stale session | Run as Admin; `wpr -cancel` first |
| `0xB7 ERROR_ALREADY_EXISTS` | xperf session active | `xperf -stop; xperf -cancel` |
| leaktest exits immediately | Missing DLLs next to exe | Copy exe to SDK root beside acdb26.dll |
| Private Bytes flat, heap grows | Pool not yet expanded | Run 300+ iterations |
| WPA shows no allocs at exit | `acdbCleanUp()` released pool | Use `PAUSE_AFTER_MS` to capture before cleanup |
