# run_with_metering.ps1
# Launch a process and sample Private Bytes / Working Set every 200 ms.
# Writes a time-series CSV + stdout capture for offline analysis.
# No elevation required.
#
# Usage (RealDWG):
#   .\run_with_metering.ps1 -ExePath "D:\RealDWG\RD27\RealDWG 2027\leaktest.exe" `
#       -Iterations 50 -Mode writeread -Tag leak -OutDir .\evidence
#
# Usage (AutoCAD — monitor acad.exe launched by a wrapper):
#   .\run_with_metering.ps1 -ExePath "C:\...\acad.exe" `
#       -AcadScript "D:\...\run_leak.scr" -Tag acad_leak -OutDir .\evidence
#
# Pass env vars before calling:
#   $env:PAUSE_BEFORE_MS = "3000"   # sleep before loop (for baseline snapshot)
#   $env:PAUSE_AFTER_MS  = "5000"   # sleep after loop  (for peak snapshot)

param(
    [Parameter(Mandatory = $true)][string]$ExePath,
    [int]$Iterations    = 50,
    [string]$Mode       = "writeread",
    [string]$Tag        = "run",
    [string]$Dwg        = "",
    [string]$AcadScript = "",   # AutoCAD only: /b <script>
    [string]$OutDir     = "."
)

if (-not (Test-Path $ExePath)) { throw "Not found: $ExePath" }
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force $OutDir | Out-Null }

$stdout = Join-Path $OutDir "run_${Tag}.stdout.txt"
$stdin  = Join-Path $OutDir "run_${Tag}.stdin.txt"
$csv    = Join-Path $OutDir "run_${Tag}.csv"
Set-Content -Path $stdin -Value "" -Encoding ascii

# Build argument list
$argList = @("$Iterations", "$Mode")
if ($Dwg)        { $argList += "`"$Dwg`"" }
if ($AcadScript) { $argList += "/b", "`"$AcadScript`"" }

$proc = Start-Process -FilePath $ExePath -ArgumentList $argList `
    -WorkingDirectory (Split-Path $ExePath) `
    -RedirectStandardOutput $stdout -RedirectStandardInput $stdin `
    -NoNewWindow -PassThru

$samples = [System.Collections.Generic.List[object]]::new()
$sw = [System.Diagnostics.Stopwatch]::StartNew()

while (-not $proc.HasExited) {
    Start-Sleep -Milliseconds 200
    try { $proc.Refresh() } catch {}
    try {
        $pb = $proc.PrivateMemorySize64
        $ws = $proc.WorkingSet64
        $samples.Add([pscustomobject]@{
            t_ms       = [int]$sw.ElapsedMilliseconds
            private_mb = [math]::Round($pb / 1MB, 1)
            working_mb = [math]::Round($ws / 1MB, 1)
        })
    } catch {}
    if ($sw.Elapsed.TotalMinutes -gt 60) { try { $proc.Kill() } catch {}; break }
}

$proc.WaitForExit() | Out-Null
$samples | Export-Csv -NoTypeInformation -Path $csv

$valid = $samples | Where-Object { $_.private_mb -gt 0 }
$first = if ($valid) { $valid[0].private_mb } else { "n/a" }
$peak  = if ($valid) { ($valid | Measure-Object private_mb -Maximum).Maximum } else { "n/a" }
$last  = if ($valid) { $valid[-1].private_mb } else { "n/a" }

Write-Host ""
Write-Host "=== [$Tag] ==="
Write-Host "Iterations:        $Iterations"
Write-Host "Exit code:         $($proc.ExitCode)"
Write-Host "Wall time s:       $([math]::Round($sw.Elapsed.TotalSeconds,1))"
Write-Host "First Private MB:  $first"
Write-Host "Peak  Private MB:  $peak"
Write-Host "Last  Private MB:  $last"
Write-Host "CSV:               $csv"
Write-Host "Stdout:            $stdout"
Write-Host ""
Write-Host "PASS if Last ~= First (flat). FAIL if Last >> First (leak)."
