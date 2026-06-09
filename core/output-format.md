# Output Format

## Metering Summary (run_with_metering.ps1)

```
=== [<tag>] ===
Iterations:        <n>
Exit code:         0
Wall time s:       <t>
First Private MB:  <baseline>
Peak  Private MB:  <peak>
Last  Private MB:  <final>
CSV:               evidence\run_<tag>.csv
```

### Interpreting First / Peak / Last

| Pattern | Verdict |
|---|---|
| Last ≈ First (±10%) | No leak on this path |
| Last > First, growing linearly | Leak confirmed — proportional to iterations |
| Last > First, plateau | One-time allocation — not a loop leak |
| Peak >> Last | Temporary spike — allocator reuses after first pass |

### Comparison Table (always present in reports)

| Run | Iterations | First MB | Peak MB | Last MB |
|---|---|---|---|---|
| Leaked | N | X | Y | Y |
| Fixed / Control | N | X | X+δ | X+δ |

δ should be <10% of First for a confirmed fix.

## CSV Format

```csv
"t_ms","private_mb","working_mb"
"3021","7.3","22.1"
...
```

Use `private_mb` for leak analysis. `working_mb` can be trimmed by OS under pressure
and is unreliable as a leak signal.

## WPA Findings Format

When reporting from WPA analysis, include:

```
ETL: evidence/<tag>.etl
Leaking DLL: acpal.dll (confirmed by address range 0x7FF8xxxxx)
Top outstanding commit stack:
  acpal.dll!<function>  <size> MB  <count> allocs
  [or: acpal.dll+0x1a2b3c  (symbols not loaded)]
Heap vs VirtualAlloc: [VirtualAlloc pool / Win32 heap]
```

## Fix Verification Report

Include in PR description or bug comment:

```
Verification — run_with_metering.ps1 (scripts/run_with_metering.ps1)

Mode: writeread — saveAs DWG → readDwgFile → AcDbMText::text() per iteration
Payload: 136,000 wchar formatted MText (CONTENT_REPEATS=2000)

| Run                        | Iters | First MB | Peak MB | Last MB |
|----------------------------|-------|----------|---------|---------|
| Leaked  (original acpal)   |  300  |   10.3   |  425+   |  425+   |
| Fixed   (patched acpal)    |   50  |    7.3   |   13.9  |   10.7  |

Pass condition: Last ≈ First (flat curve). ✅ Confirmed.
```

## Symbol Status Note

Always include symbol status in WPA-based reports:

```
Symbols: [loaded from https://symbols.autodesk.com | not available for this build]
If not available: frames shown as module+offset. Leaking DLL identified by address range.
Support: https://aps.autodesk.com/get-help — attach CSV + ETL for full analysis.
```
