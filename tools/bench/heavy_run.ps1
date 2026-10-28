# Heavy frames in the Rx drain (D-FW-2026-10-28-03). Board 1 must run the CAN_SDO_HEAVY host image (build dir b1_heavy), board 2 the hook build. Starts host_heavy on board 2's probe,
# watches its log for an abort and always stops board 1's cycle and puts board 2 back to IDLE/DISABLED at the end.
#   powershell -NoProfile -File tools/bench/heavy_run.ps1 [-Secs 8] [-Out path-prefix] [-Energize]   (-Energize: steady variant, board 1 image with CAN_SDO_HEAVY_MODE=1 and a start delay)
param([int]$Secs = 8, [string]$Out = "", [string]$Host1Elf = "", [string]$Elf = "", [switch]$Energize)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$work = if ($env:BENCH_WORK) { $env:BENCH_WORK } else { Join-Path $env:TEMP "motor-bench" }
$run = Join-Path $work "heavy_run"; New-Item -ItemType Directory -Force $run | Out-Null
if (-not $Out) { $Out = Join-Path $run ("heavy_" + (Get-Date -Format "HHmmss")) }
if (-not $Elf) { $Elf = Join-Path $work "build\custom-motor-controller-fw.elf" }
if (-not $Host1Elf) { $Host1Elf = Join-Path $work "b1_heavy\custom-motor-controller-fw.elf" }
Remove-Item (Join-Path $run "abort.flag"), (Join-Path $run "energize.flag") -ErrorAction SilentlyContinue
if ($Energize) { Set-Content (Join-Path $run "energize.flag") "1" }
function Now { [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() }
$log = "$Out.log"; $tl = New-Object System.Collections.Generic.List[string]
function Stop-Heavy {
  $o = & powershell -NoProfile -File "$here\run_tcl.ps1" host_stop_heavy.cfg.tmpl -Elf $Host1Elf -Board board1
  $tl.Add("board1_stop,$(Now),$(($o | Out-String).Trim())")
  $o2 = & powershell -NoProfile -File "$here\run_tcl.ps1" host_safe_idle.cfg.tmpl -Elf $Elf -Board board2
  $tl.Add("board2_safe_idle,$(Now),$(($o2 | Out-String).Trim() -replace '\s+',' ')")
}
try {
  $total = 4 * $Secs + 70 + $(if ($Energize) { 100 } else { 0 })
  $args = "-NoProfile -File `"$here\run_tcl.ps1`" host_heavy.cfg.tmpl -Arg $Secs -Elf `"$Elf`" -Board board2"
  $proc = Start-Process powershell -ArgumentList $args -WorkingDirectory $run -RedirectStandardOutput $log -NoNewWindow -PassThru
  $tl.Add("openocd_started,$(Now),secs_per_window=$Secs")
  $t1 = (Get-Date).AddSeconds($total)
  while (-not $proc.HasExited -and (Get-Date) -lt $t1) {
    Start-Sleep -Milliseconds 500
    if (Select-String -Path $log -Pattern "HVABORT" -Quiet -ErrorAction SilentlyContinue) { $tl.Add("abort_seen,$(Now),"); break }
  }
  $tl.Add("openocd_done,$(Now),exited=$($proc.HasExited)")
}
finally {
  if ($proc -and -not $proc.HasExited) { Start-Sleep -Seconds 2; if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force } }
  Stop-Heavy
  $tl | Set-Content "$Out.timeline.csv"
  Write-Output "log: $log"; Write-Output "timeline: $Out.timeline.csv"
}
