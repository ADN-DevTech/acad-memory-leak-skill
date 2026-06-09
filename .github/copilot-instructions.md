# GitHub Copilot Instructions — AutoCAD / RealDWG Memory Leak Instrumentation

## Context

This repository contains instrumentation tools for detecting and verifying memory leaks
in AutoCAD or RealDWG C++ projects. Use this context when helping with:

- Writing or modifying repro executables (`templates/example/leaktest.cpp`)
- Writing AutoCAD ARX plugins that isolate leaking API calls (`templates/arx/`)
- Interpreting Private Bytes CSVs from `scripts/run_with_metering.ps1`
- Analysing ETW traces from `scripts/run_with_wpa.ps1`
- Writing memory region diff scripts using `VirtualQueryEx`

## Instrumentation Scripts

| Script | When to suggest |
|---|---|
| `scripts/run_with_metering.ps1` | User wants to measure memory growth |
| `scripts/run_with_wpa.ps1` | User wants ETW/WPA stack trace (needs Admin) |
| `scripts/memxperfex.bat` | User wants interactive xperf heap capture |
| `scripts/dump_regions.ps1` | User wants VirtualAlloc vs heap breakdown |
| `scripts/plot_leak.py` | User wants a chart comparing two runs |

## Repro Pattern

A good repro:
- Calls the suspect API in a tight loop (N iterations)
- Uses `PAUSE_BEFORE_MS` / `PAUSE_AFTER_MS` env vars for baseline/peak capture
- Has a negative control (`USE_RTF=1` or `newentity` mode) to confirm the path
- Outputs iteration progress to stdout for monitoring

See `templates/example/leaktest.cpp` for a complete working example.

## Pass / Fail

```
PASS: Last Private MB ≈ First Private MB   (flat — leak fixed or not present)
FAIL: Last Private MB >> First Private MB  (growing — leak confirmed)
```

## Symbol Server

- Autodesk public: `https://symbols.autodesk.com`
- Microsoft: `https://msdl.microsoft.com/download/symbols`
- If PDB returns 404: direct user to https://aps.autodesk.com/get-help
  with CSV + ETL + `(Get-Item acdb26.dll).VersionInfo`

## Reference Files

- `core/workflow.md` — full instrumentation procedure, env vars, troubleshooting
- `core/output-format.md` — result format, comparison tables, WPA reporting
