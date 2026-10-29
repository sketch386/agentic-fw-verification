# Runs one OpenOCD template on board 2 for a long time while this driver re-arms the relay failsafe every 60 s and, in the finally path, puts board 2 in IDLE/DISABLED.
#   powershell -NoProfile -File longrun.ps1 -Tmpl host_hold.cfg.tmpl -Arg 1200 -Elf <hook elf> -Out <log> -MaxMins 40
# Board 1 should be OFF (relay 1) unless the template wants real heartbeats. abort.flag in the working directory (tools/bench by default) stops the template.
param([Parameter(Mandatory)][string]$Tmpl, [Parameter(Mandatory)][string]$Arg, [Parameter(Mandatory)][string]$Elf, [Parameter(Mandatory)][string]$Out, [int]$MaxMins = 40)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$work = if ($env:BENCH_WORK) { $env:BENCH_WORK } else { Join-Path $env:TEMP "motor-bench" }
$run = Join-Path $work "long_run"; New-Item -ItemType Directory -Force $run | Out-Null
Remove-Item (Join-Path $run "abort.flag") -ErrorAction SilentlyContinue
$relay = Join-Path $here "relay\relay.ps1"
function Arm { & powershell -NoProfile -File $relay timeout 600000 | Out-Null }
$proc = $null
try {
  Arm
  $st = (& powershell -NoProfile -File $relay status) -join " "
  if ($st -notmatch 'r2=1') { & powershell -NoProfile -File $relay on board2 | Out-Null; Start-Sleep -Seconds 5 }
  Arm
  $args = "-NoProfile -File `"$here\run_tcl.ps1`" $Tmpl -Arg $Arg -Elf `"$Elf`" -Board board2"
  $proc = Start-Process powershell -ArgumentList $args -WorkingDirectory $run -RedirectStandardOutput $Out -NoNewWindow -PassThru
  $t1 = (Get-Date).AddMinutes($MaxMins)
  while (-not $proc.HasExited -and (Get-Date) -lt $t1) { Start-Sleep -Seconds 30; Arm }
}
finally {
  if ($proc -and -not $proc.HasExited) { New-Item -ItemType File (Join-Path $run "abort.flag") -Force | Out-Null; Start-Sleep -Seconds 6; if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force } }
  Arm
  & powershell -NoProfile -File "$here\run_tcl.ps1" host_safe_idle.cfg.tmpl -Elf $Elf -Board board2 | Out-Null
  Write-Output "done: $Out"
}
