# CAN bus-off with the relay-3 short (T-2026-10-28 series, board 2 target). Starts host_busoff_relay on board 2's probe in the background, then raises
# short.flag (the Tcl script injects SDO reads while it exists) and closes relay 3 for each pulse. Timeline (epoch ms) goes to <out>.timeline.csv, the OpenOCD rows to <out>.log.
#   powershell -NoProfile -File tools/bench/busoff_relay.ps1 -Phase A|B|C [-Out name] [-Elf path-to-hook-elf]
# A: DISABLED, pulses 0.5 / 2 / 5 s x3, 10 s between.  B: one 10 s pulse.  C: energized velocity 0 (needs the CAN_SDO_HB_MS=100 image on board 1): 0.5 s, then 2 s.
# Relay 3 also releases by itself (sketch limit 30 s). Stop early with a file abort.flag in the run directory. Board 1 and board 2 stay powered by relays 1 and 2.
param([Parameter(Mandatory)][ValidateSet("A", "B", "C")][string]$Phase, [string]$Out = "", [string]$Elf = "", [string]$Board = "board2")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$work = if ($env:BENCH_WORK) { $env:BENCH_WORK } else { Join-Path $env:TEMP "motor-bench" }
$run = Join-Path $work "busoff_run"; New-Item -ItemType Directory -Force $run | Out-Null
if (-not $Out) { $Out = Join-Path $run ("busoff_" + $Phase + "_" + (Get-Date -Format "HHmmss")) }
if (-not $Elf) { $Elf = Join-Path $work "build\custom-motor-controller-fw.elf" }
Remove-Item (Join-Path $run "short.flag"), (Join-Path $run "abort.flag"), (Join-Path $run "energize.flag") -ErrorAction SilentlyContinue
function Now { [DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds() }
$pulses = switch ($Phase) {
  "A" { 1..3 | ForEach-Object { 500, 2000, 5000 } }
  "B" { @(10000) }
  "C" { @(500, 2000) }
}
$lead = 8; $gap = if ($Phase -eq "C") { 9 } elseif ($Phase -eq "B") { 15 } else { 10 }
$total = $lead + ($pulses | ForEach-Object { $_ / 1000 + $gap } | Measure-Object -Sum).Sum + 4
if ($Phase -eq "C") { Set-Content (Join-Path $run "energize.flag") "1" }

# serial port to the relay Uno (DTR off, as relay.ps1)
$d = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'Arduino.*\((COM\d+)\)' } | Select-Object -First 1
[void]($d.Name -match '\((COM\d+)\)'); $com = $Matches[1]
$sp = New-Object System.IO.Ports.SerialPort $com, 115200, "None", 8, "One"
$sp.NewLine = "`n"; $sp.ReadTimeout = 1500; $sp.WriteTimeout = 1000; $sp.DtrEnable = $false; $sp.RtsEnable = $false; $sp.Open()
$sp.Write("`n"); Start-Sleep -Milliseconds 200; $sp.DiscardInBuffer()
function Send([string]$l) { $sp.Write($l + "`n"); while ($true) { $r = $sp.ReadLine().Trim(); if ($r.StartsWith("EVT")) { continue }; return $r } }
$tl = New-Object System.Collections.Generic.List[string]; $tl.Add("event,epoch_ms,detail")
try {
  $h = Send "HELLO"; if ($h -notmatch '^OK relay_shield') { throw "relay: $h" }
  [void](Send "TIMEOUT 600000")
  $st = Send "STATE"; $tl.Add("state_at_start,$(Now),$st")
  if ($st -notmatch 'r1=1' -or $st -notmatch 'r2=1' -or $st -notmatch 'r3=0') { throw "relays not in the expected state: $st" }
  $log = "$Out.log"
  $args = "-NoProfile -File `"$here\run_tcl.ps1`" host_busoff_relay.cfg.tmpl -Arg $([int]$total) -Elf `"$Elf`" -Board $Board"
  $proc = Start-Process powershell -ArgumentList $args -WorkingDirectory $run -RedirectStandardOutput $log -NoNewWindow -PassThru
  $tl.Add("openocd_started,$(Now),total_s=$([int]$total)")
  $t1 = (Get-Date).AddSeconds(25)
  while (-not (Select-String -Path $log -Pattern "BRSTART|BRABORT" -Quiet -ErrorAction SilentlyContinue) -and (Get-Date) -lt $t1) { Start-Sleep -Milliseconds 300 }
  if ($Phase -eq "C") { Start-Sleep -Seconds 3 }
  if (Select-String -Path $log -Pattern "BRABORT" -Quiet) { throw "script aborted at start: see $log" }
  $tl.Add("script_running,$(Now),")
  Start-Sleep -Seconds $lead
  $i = 0
  foreach ($ms in $pulses) {
    $i++
    if (Test-Path (Join-Path $run "abort.flag")) { $tl.Add("aborted,$(Now),"); break }
    Set-Content (Join-Path $run "short.flag") "1"; $tl.Add("flag_up,$(Now),pulse=$i ms=$ms")
    Start-Sleep -Milliseconds 100
    $a = Now; $r = Send "ON 3 $ms"; $b = Now; $tl.Add("relay_on_cmd,$a,pulse=$i ms=$ms reply=$r returned=$b")
    Start-Sleep -Milliseconds ($ms + 300)
    $s = Send "STATE"; $tl.Add("relay_state_after,$(Now),pulse=$i $s")
    Remove-Item (Join-Path $run "short.flag") -ErrorAction SilentlyContinue; $tl.Add("flag_down,$(Now),pulse=$i")
    Start-Sleep -Seconds $gap
  }
  $proc.WaitForExit(([int]($total + 60)) * 1000) | Out-Null
  $tl.Add("openocd_done,$(Now),exit=$($proc.HasExited)")
}
finally {
  try { [void](Send "OFF 3") } catch {}
  try { $s = Send "STATE"; $tl.Add("state_at_end,$(Now),$s") } catch {}
  $sp.Close()
  Remove-Item (Join-Path $run "short.flag") -ErrorAction SilentlyContinue
  $tl | Set-Content "$Out.timeline.csv"
  Write-Output "log: $Out.log"; Write-Output "timeline: $Out.timeline.csv"
}
