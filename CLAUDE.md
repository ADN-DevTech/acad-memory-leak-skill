# CLAUDE.md — AutoCAD / RealDWG Memory Leak Instrumentation

## Project Purpose

Instrumentation skill for confirming, sizing, and verifying memory leaks in
AutoCAD or RealDWG C++ projects. Built from real investigation of ACD-58279
(`AcDbMText::text()` GDI handle leak, RealDWG 27.0).

## Key Files

| File | Purpose |
|---|---|
| `SKILL.md` | Claude Code skill — triggers + quick start |
| `core/workflow.md` | Full instrumentation workflow + troubleshooting |
| `core/output-format.md` | How to interpret and present results |
| `scripts/` | PowerShell/Python/BAT instrumentation tools |
| `templates/example/` | RealDWG repro exe (leaktest.cpp + vcxproj) |
| `templates/arx/` | AutoCAD ARX plugin template |
| `config.ps1` | Path configuration — edit before use |

## When Helping Users

1. Ask: target (AutoCAD or RealDWG), repro exe path, iterations
2. Run `scripts/run_with_metering.ps1` first — no elevation, fast confirmation
3. If leak confirmed → run `scripts/run_with_wpa.ps1` for stack-level proof
4. Interpret using `core/output-format.md`
5. If symbols missing → direct to https://aps.autodesk.com/get-help

## Path Placeholders (set in config.ps1)

- `$REALDWG_ROOT` — RealDWG SDK root (`D:\RealDWG\RD27\RealDWG 2027`)
- `$ACAD_EXE` — AutoCAD executable path
- `$ARX_PLUGIN` — ARX plugin path
- `$(REALDWG_SDK)` — MSBuild property in `templates/example/leaktest.vcxproj`

## Symbol Servers

- Public: `https://symbols.autodesk.com`
- Microsoft: `https://msdl.microsoft.com/download/symbols`
- If PDB missing (404): raise ticket at https://aps.autodesk.com/get-help
