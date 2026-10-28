# Bench relay client for tools/bench/relay/relay_shield (Arduino Uno + 4 Relays Shield). PowerShell 5.1, no extra modules.
#   powershell -NoProfile -File tools/bench/relay/relay.ps1 <command> [args] [-Port COM5]
# Relays: 1 = board1 (board 1 power), 2 = board2 (board 2 power), 3 = can (CANH-CANL short), 4 = spare. Names or numbers.
# Commands:  status | on <relay> [ms] | off <relay> | alloff | cycle <relay> <off_ms> [-Wait] | short <ms> | timeout <ms> | hold <seconds> [-OffAtEnd] | test
# Notes: the sketch switches everything off if it hears nothing for its time-out (default 3 s), so a relay turned on by a one-shot
#        command drops again after 3 s unless something keeps sending: use `hold <seconds>` (heartbeat every 0.5 s) or `timeout <ms>` first.
#        The port is opened with DTR off, which does not reset the Uno; the Uno stray byte on open is flushed with an empty line.
param(
  [Parameter(Position = 0)][string]$Cmd = "status",
  [Parameter(Position = 1)][string]$A1 = "",
  [Parameter(Position = 2)][string]$A2 = "",
  [string]$Port = "",
  [switch]$Wait,
  [switch]$OffAtEnd
)
$ErrorActionPreference = "Stop"

function Find-Port {
  if ($Port) { return $Port }
  $d = Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'Arduino.*\((COM\d+)\)' } | Select-Object -First 1
  if (-not $d) { throw "No Arduino serial port found; pass -Port COMn" }
  [void]($d.Name -match '\((COM\d+)\)'); return $Matches[1]
}

function Open-Relay {
  $sp = New-Object System.IO.Ports.SerialPort (Find-Port), 115200, "None", 8, "One"
  $sp.NewLine = "`n"; $sp.ReadTimeout = 1500; $sp.WriteTimeout = 1000
  $sp.DtrEnable = $false; $sp.RtsEnable = $false
  $sp.Open()
  $sp.Write("`n"); Start-Sleep -Milliseconds 200; $sp.DiscardInBuffer()
  return $sp
}

function Send($sp, [string]$line) {
  $sp.Write($line + "`n")
  while ($true) {
    $r = $sp.ReadLine().Trim()
    if ($r.StartsWith("EVT")) { Write-Host $r -ForegroundColor Yellow; continue }
    return $r
  }
}

function Map-Relay([string]$s) {
  switch -Regex ($s.ToLower()) { '^(1|board1)$' { return 1 } '^(2|board2)$' { return 2 } '^(3|can)$' { return 3 } '^(4|spare)$' { return 4 } }
  throw "Unknown relay '$s' (1..4, board1, board2, can, spare)"
}

function Get-State($sp) {
  $r = Send $sp "STATE"
  $h = @{}; foreach ($t in $r.Split(" ")) { if ($t -match '^(\w+)=(\d+)$') { $h[$Matches[1]] = [int]$Matches[2] } }
  return $h
}

$sp = Open-Relay
try {
  $hello = Send $sp "HELLO"
  if ($hello -notmatch '^OK relay_shield') { throw "Unexpected reply to HELLO: $hello" }
  switch ($Cmd.ToLower()) {
    "status"  { Write-Output $hello; Write-Output (Send $sp "STATE") }
    "on"      { $n = Map-Relay $A1; $c = "ON $n"; if ($A2) { $c += " $A2" }; Write-Output (Send $sp $c) }
    "off"     { Write-Output (Send $sp ("OFF " + (Map-Relay $A1))) }
    "alloff"  { Write-Output (Send $sp "ALLOFF") }
    "timeout" { Write-Output (Send $sp "TIMEOUT $A1") }
    "short"   { Write-Output (Send $sp "ON 3 $A1") }
    "cycle"   {
      $n = Map-Relay $A1
      Write-Output (Send $sp "CYCLE $n $A2")
      if ($Wait) {
        $t1 = (Get-Date).AddMilliseconds([int]$A2 + 3000)
        while ((Get-Date) -lt $t1) { Start-Sleep -Milliseconds 300; Write-Output (Send $sp "HB") | Out-Null }
        Write-Output (Send $sp "STATE")
      }
    }
    "hold"    {
      $secs = [int]$A1; $t1 = (Get-Date).AddSeconds($secs)
      Write-Output "Holding the failsafe quiet for $secs s (Ctrl+C to stop; relays then drop after the time-out)"
      try { while ((Get-Date) -lt $t1) { [void](Send $sp "HB"); Start-Sleep -Milliseconds 500 } }
      finally { if ($OffAtEnd) { Write-Output (Send $sp "ALLOFF") } }
    }
    "test"    {
      $fails = 0
      function Check($ok, $what) { if ($ok) { Write-Host "PASS  $what" -ForegroundColor Green } else { Write-Host "FAIL  $what" -ForegroundColor Red; $script:fails++ } }
      Write-Output (Send $sp "TIMEOUT 3000") | Out-Null
      $s = Get-State $sp; Check (($s.r1 + $s.r2 + $s.r3 + $s.r4) -eq 0) "all relays off at the start"
      for ($n = 1; $n -le 4; $n++) {
        $r = Send $sp "ON $n"; Check ($r -match "^OK r$n=1") "relay $n on: $r"
        $s = Get-State $sp; Check (($s["r$n"] -eq 1) -and (($s.r1 + $s.r2 + $s.r3 + $s.r4) -eq 1)) "relay $n is the only one on"
        Start-Sleep -Milliseconds 700
        $r = Send $sp "OFF $n"; Check ($r -match "^OK r$n=0") "relay $n off: $r"
        $s = Get-State $sp; Check (($s.r1 + $s.r2 + $s.r3 + $s.r4) -eq 0) "all off after relay $n"
      }
      $r = Send $sp "ON 1"; Check ($r -match '^ERR minoff') "relay 1 refuses to turn on right after off: $r"
      Start-Sleep -Milliseconds 3200
      $r = Send $sp "ON 1"; Check ($r -match '^OK r1=1') "relay 1 turns on after the minimum off time: $r"
      [void](Send $sp "OFF 1")
      $r = Send $sp "ON 3 600"; Check ($r -match 'auto_off_in_ms') "relay 3 with a 600 ms hold: $r"
      Start-Sleep -Milliseconds 1200; $buf = $sp.ReadExisting(); $s = Get-State $sp
      Check (($s.r3 -eq 0) -and ($buf -match 'EVT auto_off 3')) "relay 3 released itself (EVT auto_off 3)"
      $r = Send $sp "ON 3"; Check ($r -match 'auto_off_in_ms=(2\d{4}|30000)') "relay 3 alone is limited to 30 s: $r"
      [void](Send $sp "OFF 3")
      [void](Send $sp "TIMEOUT 500"); [void](Send $sp "ON 4")
      Start-Sleep -Milliseconds 1500; $buf = $sp.ReadExisting()
      Check ($buf -match 'EVT failsafe all_off') "failsafe fired after 500 ms of silence"
      $s = Get-State $sp; Check (($s.r4 -eq 0) -and ($s.failsafe -eq 0)) "relay 4 off after the failsafe, flag cleared by the next command"
      [void](Send $sp "TIMEOUT 3000")
      [void](Send $sp "ON 4"); $r = Send $sp "CYCLE 4 1200"; Check ($r -match '^OK cycle') "cycle relay 4: $r"
      $s = Get-State $sp; Check ($s.r4 -eq 0) "relay 4 off during the cycle"
      Start-Sleep -Milliseconds 1600; [void](Send $sp "HB"); $s = Get-State $sp; Check ($s.r4 -eq 1) "relay 4 back on after the cycle"
      $r = Send $sp "ALLOFF"; $s = Get-State $sp; Check (($s.r1 + $s.r2 + $s.r3 + $s.r4) -eq 0) "ALLOFF leaves every relay off"
      if ($fails -eq 0) { Write-Host "ALL PASSED" -ForegroundColor Green } else { Write-Host "$fails FAILED" -ForegroundColor Red; exit 1 }
    }
    default   { throw "Unknown command '$Cmd'" }
  }
}
finally { $sp.Close(); $sp.Dispose() }
