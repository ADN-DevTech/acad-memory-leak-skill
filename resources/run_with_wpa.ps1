# run_with_wpa.ps1
# ETW trace (VirtualAlloc stacks + CPU samples) around a target process.
# Saves .etl + Private Bytes CSV, prints WPA analysis instructions.
# Requires: Windows Performance Toolkit (wpr/wpa), Administrator.
#
# Usage (RealDWG):
#   .\run_with_wpa.ps1 -ExePath "D:\RealDWG\RD27\RealDWG 2027\leaktest.exe" `
#       -Iterations 10 -Mode writeread -Tag leak -OutDir .\evidence [-AcadSymSrv] [-OpenWpa]
#
# Usage (AutoCAD):
#   .\run_with_wpa.ps1 -ExePath "C:\...\acad.exe" `
#       -AcadScript "D:\...\run_leak.scr" -Tag acad_leak -OutDir .\evidence [-AcadSymSrv] [-OpenWpa]
#
# WPA analysis after capture:
#   Graph: Memory > VirtualAlloc Commit Lifetime  -> Outstanding Commits by Stack
#   Graph: Memory > Heap Allocations Outstanding  -> Outstanding Heap Allocations by Stack
#   Filter Process = <your exe>, sort Size descending.
#   Top frame inside the Autodesk DLL = leaking allocator site.

param(
    [Parameter(Mandatory = $true)][string]$ExePath,
    [int]   $Iterations    = 10,
    [string]$Mode          = "writeread",
    [string]$Tag           = "leak",
    [string]$Dwg           = "",
    [string]$AcadScript    = "",   # AutoCAD: path to .scr file, passed as /b <script>
    [string]$OutDir        = ".",
    [switch]$AcadSymSrv,           # add https://symbols.autodesk.com (Autodesk public symbol server)
    [switch]$OpenWpa               # auto-launch WPA after capture
)

# Locate wpr.exe
$wptRoot = "C:\Program Files (x86)\Windows Kits\10\Windows Performance Toolkit"
$wpr = (Get-Command wpr.exe -ErrorAction SilentlyContinue)?.Source
if (-not $wpr) { $wpr = Join-Path $wptRoot "wpr.exe" }
if (-not (Test-Path $wpr)) { throw "wpr.exe not found. Install Windows Performance Toolkit (Windows SDK)." }
$wpa = Join-Path (Split-Path $wpr) "wpa.exe"

# Must be admin
$principal = [Security.Principal.WindowsPrincipal][Security.Principal.WindowsIdentity]::GetCurrent()
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Run as Administrator (ETW kernel providers require elevation)."
}

if (-not (Test-Path $ExePath)) { throw "Not found: $ExePath" }
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force $OutDir | Out-Null }

$etl    = Join-Path $OutDir "${Tag}.etl"
$csv    = Join-Path $OutDir "${Tag}.csv"
$stdout = Join-Path $OutDir "${Tag}.stdout.txt"
$stdin  = Join-Path $OutDir "${Tag}.stdin.txt"
Set-Content -Path $stdin -Value "" -Encoding ascii

# Write minimal WPR profile
$wprpPath = Join-Path $env:TEMP "acad_leak.wprp"
@'
<?xml version="1.0" encoding="utf-8"?>
<WindowsPerformanceRecorder Version="1.0" Author="acad-memory-leak-skill">
  <Profiles>
    <SystemCollector Id="EC.Kernel" Name="KernelCollector">
      <BufferSize Value="1024"/>
      <Buffers Value="128"/>
    </SystemCollector>
    <SystemProvider Id="SP.VirtAlloc">
      <Keywords>
        <Keyword Value="VirtualAllocation"/>
        <Keyword Value="SampledProfile"/>
      </Keywords>
      <Stacks>
        <Stack Value="VirtualAllocation"/>
        <Stack Value="SampledProfile"/>
      </Stacks>
    </SystemProvider>
    <HeapEventProvider Id="HEP.Heap">
      <HeapProcessIds>
        <HeapProcessId Value="0"/>
      </HeapProcessIds>
    </HeapEventProvider>
    <Profile Id="AcadLeak.Verbose.File"
             Name="AcadLeak"
             Description="VirtualAlloc + heap stack tracking for AutoCAD/RealDWG leak repro"
             LoggingMode="File"
             DetailLevel="Verbose">
      <Collectors>
        <SystemCollectorId Value="EC.Kernel">
          <SystemProviderId Value="SP.VirtAlloc"/>
        </SystemCollectorId>
      </Collectors>
    </Profile>
  </Profiles>
</WindowsPerformanceRecorder>
'@ | Set-Content -Path $wprpPath -Encoding utf8

& $wpr -cancel 2>$null | Out-Null

Write-Host "Starting ETW trace (VirtualAlloc + heap stacks)..."
& $wpr -start "$wprpPath!AcadLeak" -filemode
if ($LASTEXITCODE -ne 0) { throw "wpr -start failed (exit $LASTEXITCODE)" }

# Build argument list
$argList = @("$Iterations", "$Mode")
if ($Dwg)        { $argList += "`"$Dwg`"" }
if ($AcadScript) { $argList += "/b", "`"$AcadScript`"" }

Write-Host "Launching: $ExePath $argList"
$sw   = [System.Diagnostics.Stopwatch]::StartNew()
$proc = Start-Process -FilePath $ExePath -ArgumentList $argList `
    -WorkingDirectory (Split-Path $ExePath) `
    -RedirectStandardOutput $stdout -RedirectStandardInput $stdin `
    -NoNewWindow -PassThru

$samples = [System.Collections.Generic.List[object]]::new()
while (-not $proc.HasExited) {
    Start-Sleep -Milliseconds 500
    try {
        $proc.Refresh()
        $samples.Add([pscustomobject]@{
            t_ms       = [int]$sw.ElapsedMilliseconds
            private_mb = [math]::Round($proc.PrivateMemorySize64 / 1MB, 1)
            working_mb = [math]::Round($proc.WorkingSet64 / 1MB, 1)
        })
    } catch {}
    if ($sw.Elapsed.TotalMinutes -gt 60) { $proc.Kill(); break }
}
$proc.WaitForExit()
$sw.Stop()

Write-Host "Stopping ETW trace -> $etl"
& $wpr -stop $etl
$samples | Export-Csv -NoTypeInformation -Path $csv

$valid = $samples | Where-Object { $_.private_mb -gt 0 }
$first = if ($valid) { $valid[0].private_mb } else { "n/a" }
$peak  = if ($valid) { ($valid | Measure-Object private_mb -Maximum).Maximum } else { "n/a" }
$last  = if ($valid) { $valid[-1].private_mb } else { "n/a" }

Write-Host ""
Write-Host "=== [$Tag] memory ==="
Write-Host "  Private Bytes: $first MB -> peak $peak MB -> last $last MB"
Write-Host "  ETL: $etl"
Write-Host "  CSV: $csv"
Write-Host ""
Write-Host "=== WPA analysis steps ==="
Write-Host "  1. Open: $etl"
Write-Host "  2. Memory > VirtualAlloc Commit Lifetime -> Outstanding Commits by Stack"
Write-Host "  3. Memory > Heap Allocations Outstanding -> Outstanding Heap Allocations by Stack"
Write-Host "  4. Filter Process = $(Split-Path $ExePath -Leaf), sort Size desc"
Write-Host "  5. Top Autodesk frame = leaking call site"

# Build symbol path
$symCache = "C:\symbols"
$symPath  = if ($env:_NT_SYMBOL_PATH) { $env:_NT_SYMBOL_PATH }
            else { "srv*$symCache*https://msdl.microsoft.com/download/symbols" }
if ($AcadSymSrv -and $symPath -notmatch 'autodesk\.com') {
    $symPath = "srv*$symCache*https://symbols.autodesk.com;$symPath"
}
$localPaths = @((Split-Path $ExePath)) | Where-Object { Test-Path $_ }
$symPath = ($localPaths + $symPath) -join ";"

Write-Host ""
Write-Host "_NT_SYMBOL_PATH:"
$symPath -split ";" | ForEach-Object { Write-Host "  $_" }
Write-Host ""
Write-Host "NOTE: If Autodesk frames show as raw addresses (no function names),"
Write-Host "      stripped PDBs may not be published yet for this build."
Write-Host "      The ETL still shows WHICH DLL is leaking by address range."
Write-Host "      Raise a support ticket at https://aps.autodesk.com/get-help"
Write-Host "      and attach: evidence CSV + $etl + DLL version."

if ($OpenWpa -and (Test-Path $wpa)) {
    $env:_NT_SYMBOL_PATH = $symPath
    Start-Process $wpa -ArgumentList "`"$etl`""
}
