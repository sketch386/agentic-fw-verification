# Scripted soak (T-2026-10-28-07): runs host_soak2 on board 2's probe for -Mins minutes while this driver re-arms the relay failsafe every 60 s, watches the log, and in the finally path
# puts board 2 in IDLE/DISABLED and reads board 1's SDO reply table. Board 1 must run the soak host image (b1_soak), board 2 the hook build given with -Elf. Powers the boards through the relays if they are off.
#   powershell -NoProfile -File tools/bench/soak_run.ps1 -Elf <hook elf> -Mins 32 -Out <prefix> [-Host1Elf <b1 elf>]
param([Parameter(Mandatory)][string]$Elf, [int]$Mins = 32, [Parameter(Mandatory)][string]$Out, [string]$Host1Elf = "")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$work = if ($env:BENCH_WORK) { $env:BENCH_WORK } else { Join-Path $env:TEMP "motor-bench" }
if (-not $Host1Elf) { $Host1Elf = Join-Path $work "b1_soak\custom-motor-controller-fw.elf" }
$run = Join-Path $work "soak_run"; New-Item -ItemType Directory -Force $run | Out-Null
Remove-Item (Join-Path $run "abort.flag") -ErrorAction SilentlyContinue
$relay = Join-Path $here "relay\relay.ps1"
function Arm { & powershell -NoProfile -File $relay timeout 600000 | Out-Null }
$tl = New-Object System.Collections.Generic.List[string]
function Now { [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() }
$proc = $null
try {
  Arm
  $st = (& powershell -NoProfile -File $relay status) -join " "
  if ($st -notmatch 'r1=1') { & powershell -NoProfile -File $relay on board1 | Out-Null; Start-Sleep -Seconds 2 }
  if ($st -notmatch 'r2=1') { & powershell -NoProfile -File $relay on board2 | Out-Null }
  Start-Sleep -Seconds 12   # board 1 host starts its heartbeats 8 s after boot
  Arm
  $log = "$Out.log"
  $args = "-NoProfile -File `"$here\run_tcl.ps1`" host_soak2.cfg.tmpl -Arg $($Mins * 60) -Elf `"$Elf`" -Board board2"
  $proc = Start-Process powershell -ArgumentList $args -WorkingDirectory $run -RedirectStandardOutput $log -NoNewWindow -PassThru
  $tl.Add("start,$(Now),mins=$Mins")
  $t1 = (Get-Date).AddMinutes($Mins + 4)
  while (-not $proc.HasExited -and (Get-Date) -lt $t1) {
    Start-Sleep -Seconds 60
    Arm
    if (Select-String -Path $log -Pattern "SK_ABORT" -Quiet -ErrorAction SilentlyContinue) { $tl.Add("abort_seen,$(Now),"); break }
  }
  $tl.Add("end,$(Now),exited=$($proc.HasExited)")
}
finally {
  if ($proc -and -not $proc.HasExited) { New-Item -ItemType File (Join-Path $run "abort.flag") -Force | Out-Null; Start-Sleep -Seconds 6; if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force } }
  Arm
  $o2 = & powershell -NoProfile -File "$here\run_tcl.ps1" host_safe_idle.cfg.tmpl -Elf $Elf -Board board2
  $tl.Add("board2_safe_idle,$(Now),$(($o2 | Out-String).Trim() -replace '\s+',' ')")
  $o1 = & powershell -NoProfile -File "$here\run_tcl.ps1" host_sdotbl.cfg.tmpl -Elf $Host1Elf -Board board1
  $tl.Add("board1_sdo,$(Now),$(($o1 | Out-String).Trim() -replace '\s+',' ')")
  $tl | Set-Content "$Out.timeline.csv"
  Write-Output "log: $Out.log"
}
