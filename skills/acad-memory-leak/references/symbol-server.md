# Symbol Server Setup

## Why Symbols Matter

WPA resolves stack frames to function names using PDB files.
Without symbols, WPA shows raw addresses like `0x00007FF8A3C41234`.
With symbols, the same frame shows `AcFontManager::getFontMetrics+0x5c`.

Symbols are not required to confirm a leak — Private Bytes metering works without
them. They are needed to identify the exact leaking function inside an Autodesk DLL.

---

## Symbol Path Format

Windows symbol path uses `srv*<cache>*<server>` syntax:

```
srv*C:\symbols*https://symbols.autodesk.com;srv*C:\symbols*https://msdl.microsoft.com/download/symbols
```

- `C:\symbols` — local cache (created automatically)
- `https://symbols.autodesk.com` — Autodesk public symbol server
- `https://msdl.microsoft.com/download/symbols` — Microsoft public symbol server

---

## Configure in WPA

Set before opening the ETL file:

```powershell
$env:_NT_SYMBOL_PATH = "srv*C:\symbols*https://symbols.autodesk.com;srv*C:\symbols*https://msdl.microsoft.com/download/symbols"
wpa.exe "evidence\leak_etw.etl"
```

Or inside WPA: **Trace → Configure Symbol Paths** → add the paths above,
then **Trace → Load Symbols**.

---

## Verify with symchk.exe

Test whether the symbol server has PDBs for a specific DLL:

```powershell
& "C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\symchk.exe" `
    "D:\acad\AutoCAD 2027\acdb26.dll" `
    /s "srv*C:\symbols*https://symbols.autodesk.com" /v 2>&1 | `
    Select-String "PASSED|FAILED|HTTPGET|CV Data|PDB7 Sig"
```

**PASSED** = PDB downloaded to cache, WPA will resolve frames.
**FAILED + HTTP 404** = PDB not yet published for this build (see below).

---

## If Symbols Are Missing (HTTP 404)

The Autodesk public symbol server (`https://symbols.autodesk.com`) only publishes
PDBs for externally shipped releases. Pre-release, internal, or patched builds
(e.g. the ACD-58279 fix build) return 404.

**What you can still do without symbols:**
- Confirm the leak exists and size it (Private Bytes CSV)
- Identify the leaking DLL by address range in WPA
  (sort Outstanding Commits by Size, hover the top entry — the tooltip shows the
  module name even without symbols)
- Narrow down to which DLL ships the leaking code

**To get full stack resolution:**

> Raise a support ticket at **https://aps.autodesk.com/get-help**
> Include: `evidence/run_leak.csv` + ETL file + DLL version
> (`(Get-Item acdb26.dll).VersionInfo | Select FileVersion, ProductVersion`)
>
> Autodesk support can reproduce internally with full symbols and identify
> the exact leaking call site.

---

## DLL → PDB Name Mapping

| DLL | PDB |
|---|---|
| `acdb26.dll` | `acdb26.pdb` |
| `acpal.dll` | `AcPal.pdb` |
| `acge26.dll` | `acge26.pdb` |
| `acad.exe` | `acad.pdb` |

The GUID embedded in each DLL uniquely identifies the matching PDB. symchk extracts
it automatically (`[SYMCHK] PDB7 Sig` in verbose output).

---

## Local PDB (if provided by Autodesk)

If Autodesk provides a PDB directly (e.g. from a build drop), add its directory
to the symbol path before the server entries:

```powershell
$env:_NT_SYMBOL_PATH = "D:\pdb-drop;srv*C:\symbols*https://symbols.autodesk.com;srv*C:\symbols*https://msdl.microsoft.com/download/symbols"
```

Local paths take priority over server lookups.
