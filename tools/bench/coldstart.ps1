# Cold-start soak through the relay board (D-FW-2026-10-28-01): power-cycle one board with the relays, wait for it to boot, read its state over its own
# ST-LINK (read-only, host_coldstate template), repeat, log one CSV row per cycle.
#   powershell -NoProfile -File tools/bench/coldstart.ps1 -Board board2 [-Cycles 5] [-OffMs 5000] [-SettleMs 4000] [-Elf path] [-Out file.csv] [-Force]
# Needs: relay board wired and verified (tools/bench/relay/README.md), the board running the image the -Elf belongs to (default: build/Debug).
# Interlock: refuses to cycle a board while the OTHER board is energized (mode above IDLE): they share one supply, a power-up inrush can dip the rail.
# -Force skips that check. At the end the relay failsafe time-out is left at 10 minutes (the boards stay powered); `relay.ps1 alloff` switches them off.
param(
  [Parameter(Mandatory = $true)][ValidateSet("board1", "board2")][string]$Board,
  [int]$Cycles = 5,
  [int]$OffMs = 5000,
  [int]$SettleMs = 4000,
  [string]$Elf = "",
  [string]$Out = "",
  [switch]$Force
)
$ErrorActionPreference = "Stop"
$here = $PSScriptRoot
$repo = (Resolve-Path (Join-Path $here "..\..")).Path
if (-not $Elf) { $Elf = Join-Path $repo "build\Debug\custom-motor-controller-fw.elf" }
if (-not (Test-Path $Elf)) { throw "Elf not found: $Elf" }
$relay = Join-Path $here "relay\relay.ps1"
$runTcl = Join-Path $here "run_tcl.ps1"
$other = if ($Board -eq "board1") { "board2" } else { "board1" }
$relayNo = @{ board1 = 1; board2 = 2 }

function Relay-State {
  $t = (& powershell -NoProfile -File $relay status 2>&1 | Out-String)
  $h = @{}; foreach ($m in [regex]::Matches($t, 'r(\d)=(\d)')) { $h[[int]$m.Groups[1].Value] = [int]$m.Groups[2].Value }
  return $h
}

function Read-Board([string]$b, [int]$tries = 4) {
  for ($i = 0; $i -lt $tries; $i++) {
    $t = (& powershell -NoProfile -File $runTcl host_coldstate.cfg.tmpl -Elf $Elf -Board $b 2>&1 | ForEach-Object { "$_".Trim() }) -join ""
    if ($t -match 'SOAK STATE,(.*?cfg_word=0x[0-9a-fA-F]+)') {
      $h = @{}; foreach ($kv in $Matches[1].Split(",")) { $p = $kv.Split("="); if ($p.Count -eq 2) { $h[$p[0]] = $p[1] } }
      return $h
    }
    Start-Sleep -Milliseconds 1000
  }
  return $null
}

$rs = Relay-State
if (-not $rs[$relayNo[$Board]]) { Write-Host "Relay for $Board is open: switching it on first (the board must be powered to be cycled)"; [void](& powershell -NoProfile -File $relay timeout 120000); [void](& powershell -NoProfile -File $relay on $Board); Start-Sleep -Seconds 4 }
if ($rs[$relayNo[$other]] -and -not $Force) {
  $o = Read-Board $other 2
  if ($o -and ([Convert]::ToInt32($o["mode"], 16) -gt 1)) { throw "$other is energized (mode $($o['mode'])): refusing to cycle $Board on the shared supply (use -Force to override)" }
}
[void](& powershell -NoProfile -File $relay timeout 120000)
$rows = @()
$hdr = "cycle,time,mode,s_error,error_param,dispatch_flags,rxf_reason,rxf_count,enc_raw,enc_status,enc_fault,vbus,term,cfg_word"
Write-Host $hdr
for ($c = 1; $c -le $Cycles; $c++) {
  [void](& powershell -NoProfile -File $relay cycle $Board $OffMs -Wait)
  Start-Sleep -Milliseconds $SettleMs
  $s = Read-Board $Board
  if ($s) {
    $row = "{0},{1},{2},{3},{4},{5},{6},{7},{8},{9},{10},{11},{12},{13}" -f $c, (Get-Date -Format "HH:mm:ss"), $s["mode"], $s["s_error"], $s["error_param"], $s["dispatch_flags"], $s["rxf_reason"], $s["rxf_count"], $s["enc_raw"], $s["enc_status"], $s["enc_fault"], $s["vbus"], $s["term"], $s["cfg_word"]
  } else { $row = "{0},{1},NO_CONNECT" -f $c, (Get-Date -Format "HH:mm:ss") }
  Write-Host $row; $rows += $row
}
[void](& powershell -NoProfile -File $relay timeout 600000)
if ($Out) { ($hdr, $rows) | ForEach-Object { $_ } | Set-Content -Encoding ascii $Out; Write-Host "written $Out" }
$bad = @($rows | Where-Object { $_ -match 'NO_CONNECT' }).Count
Write-Host ("{0} cycles of {1}: {2} could not be read" -f $Cycles, $Board, $bad)
if ($bad -gt 0) { exit 1 }
