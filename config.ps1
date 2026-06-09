# ============================================================
#  config.ps1 — edit these paths before running any script
# ============================================================

# --- Target selection: "autocad" or "realdwg" ---------------
$TARGET = "realdwg"   # "autocad" | "realdwg"

# --- RealDWG SDK --------------------------------------------
$REALDWG_ROOT = "D:\RealDWG\RD27\RealDWG 2027"          # <-- PLACEHOLDER: RealDWG SDK root
$REALDWG_EXE  = "$REALDWG_ROOT\leaktest.exe"             # repro executable

# --- AutoCAD ------------------------------------------------
$ACAD_EXE     = "C:\Program Files\Autodesk\AutoCAD 2027\acad.exe"   # <-- PLACEHOLDER: acad.exe
$ARX_PLUGIN   = "D:\dev\MyLeakRepro\x64\Release\MyLeakRepro.arx"    # <-- PLACEHOLDER: ARX plugin path
$ACAD_SCRIPT  = "D:\dev\MyLeakRepro\run_leak.scr"                    # <-- PLACEHOLDER: AutoLISP/script

# --- Output -------------------------------------------------
$EVIDENCE_DIR = "$PSScriptRoot\evidence"

# --- Symbol servers -----------------------------------------
$SYM_CACHE       = "C:\symbols"
$SYM_MS          = "srv*$SYM_CACHE*https://msdl.microsoft.com/download/symbols"

# Public Autodesk symbol server.
# If symbols are missing (stripped PDBs not yet published for your build):
#   - WPA still shows which DLL is leaking by address range
#   - Raise a ticket at https://aps.autodesk.com/get-help with your evidence CSV + ETL
$SYM_AUTODESK    = "srv*$SYM_CACHE*https://symbols.autodesk.com"

# Autodesk internal only — replace with your internal server if applicable
# $SYM_AUTODESK  = "srv*$SYM_CACHE*http://<internal-symbol-server>/symbols"

$NT_SYMBOL_PATH  = "$SYM_AUTODESK;$SYM_MS"
