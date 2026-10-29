# T-2026-10-28-09: power cut of board 2 (relay 2) at a random delay after a FUNC_FLASH store request, then re-power, read what it booted with, restore.
#   powershell -NoProfile -File t09_powercut.ps1 -Elf <hook elf> -Trials 30 -Seed 1 -Out <csv>
# Needs: board 2 on a hook image with the CAN injection hook (t_tx_*), relay board, STLINK of board 2. The motor stays idle (PWM off). The relay sketch's 3 s minimum off time is respected.
param([string]$Elf, [int]$Trials = 30, [int]$Seed = 1, [string]$Out, [int]$MaxDelayMs = 45)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here "probes.ps1")
$sn = Get-ProbeSerial "board2"
$p = if ($env:CUBEIDE_PLUGINS) { $env:CUBEIDE_PLUGINS } else { "C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins" }
$ocd = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.openocd*" | Select-Object -First 1).FullName + "\tools\bin\openocd.exe"
$scr = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.debug.openocd*" | Select-Object -First 1).FullName + "\resources\openocd\st_scripts"
$nm = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32*" | Select-Object -First 1).FullName + "\tools\bin\arm-none-eabi-nm.exe"
$sym = @{}; & $nm $Elf | ForEach-Object { $x = "$_".Split(" "); if ($x.Count -ge 3) { $sym[$x[2]] = "0x" + $x[0] } }
$work = Join-Path $env:TEMP "motor-bench"
$runtcl = Join-Path $here "run_tcl.ps1"

# relay serial
$port = (Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'Arduino.*\((COM\d+)\)' } | Select-Object -First 1).Name
[void]($port -match '\((COM\d+)\)'); $com = $Matches[1]
$sp = New-Object System.IO.Ports.SerialPort $com, 115200, "None", 8, "One"
$sp.NewLine = "`n"; $sp.ReadTimeout = 1500; $sp.WriteTimeout = 1000; $sp.DtrEnable = $false; $sp.RtsEnable = $false; $sp.Open()
$sp.Write("`n"); Start-Sleep -Milliseconds 200; $sp.DiscardInBuffer()
function RSend([string]$line) { $sp.Write($line + "`n"); while ($true) { $r = $sp.ReadLine().Trim(); if ($r.StartsWith("EVT")) { continue }; return $r } }
function F32Bits([double]$f) { return [BitConverter]::ToUInt32([BitConverter]::GetBytes([single]$f), 0) }

function Start-Ocd {
  $a = @("-s", "`"$scr`"", "-f", "interface/stlink-dap.cfg", "-c", "`"adapter serial $sn`"", "-f", "target/stm32g4x.cfg", "-c", "`"tcl_port 6666`"", "-c", "`"gdb_port disabled`"", "-c", "`"telnet_port disabled`"", "-c", "init")
  $proc = Start-Process -FilePath $ocd -ArgumentList $a -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $work "t09_ocd.err") -RedirectStandardOutput (Join-Path $work "t09_ocd.out")
  $cl = New-Object System.Net.Sockets.TcpClient
  for ($k = 0; $k -lt 60; $k++) { try { $cl.Connect("127.0.0.1", 6666); break } catch { Start-Sleep -Milliseconds 150 } }
  if (-not $cl.Connected) { $proc.Kill(); throw "OpenOCD tcl port did not open" }
  $cl.NoDelay = $true
  return @{ proc = $proc; cl = $cl; st = $cl.GetStream() }
}
function Tcl($o, [string]$cmd) {
  $b = [Text.Encoding]::ASCII.GetBytes($cmd + [char]0x1a); $o.st.Write($b, 0, $b.Length)
  $buf = New-Object byte[] 4096; $sb = New-Object Text.StringBuilder
  while ($true) { $n = $o.st.Read($buf, 0, 4096); [void]$sb.Append([Text.Encoding]::ASCII.GetString($buf, 0, $n)); if ($buf[$n - 1] -eq 0x1a) { break } }
  return $sb.ToString().TrimEnd([char]0x1a)
}
function Stop-Ocd($o) { try { $o.cl.Close() } catch {}; try { $o.proc.Kill() } catch {}; Start-Sleep -Milliseconds 300 }

$rnd = New-Object System.Random $Seed
"trial,delay_ms,req_ack_ms,off_reply,boot" | Set-Content -Encoding ascii $Out
[void](RSend "TIMEOUT 600000")
$fails = 0
try {
  for ($i = 1; $i -le $Trials; $i++) {
    [void](RSend "TIMEOUT 600000")
    $st = RSend "STATE"
    if ($st -notmatch "r2=1") { Write-Output (RSend "ON 2"); Start-Sleep -Milliseconds 3000 }
    $o = Start-Ocd
    try {
      # stage a new record (gear 7) in RAM: SDO write 0x01C, applied by the main loop
      [void](Tcl $o "mww $($sym['t_tx_id']) 0x601"); [void](Tcl $o "mww $($sym['t_tx_size']) 8"); [void](Tcl $o "mww $($sym['t_tx_lo']) 0x1C20"); [void](Tcl $o ("mww $($sym['t_tx_hi']) 0x{0:X}" -f (F32Bits 7.0)))
      [void](Tcl $o "mww $($sym['t_tx_request']) 1"); Start-Sleep -Milliseconds 300
      # stage the store frame
      [void](Tcl $o "mww $($sym['t_tx_id']) 0x681"); [void](Tcl $o "mww $($sym['t_tx_size']) 1"); [void](Tcl $o "mww $($sym['t_tx_lo']) 1"); [void](Tcl $o "mww $($sym['t_tx_hi']) 0")
      # d > 0: request first, relay OFF d ms later; d < 0: relay OFF first, request |d| ms later (the relay needs a few ms to open, so this reaches cuts inside the store window)
      $d = $rnd.Next(-$MaxDelayMs, $MaxDelayMs + 1)
      $sw = [Diagnostics.Stopwatch]::StartNew()
      if ($d -ge 0) {
        [void](Tcl $o "mww $($sym['t_tx_request']) 1")
        $ack = $sw.Elapsed.TotalMilliseconds
        while ($sw.Elapsed.TotalMilliseconds -lt $d) { }
        $sp.Write("OFF 2`
")
        $offAt = $sw.Elapsed.TotalMilliseconds
      } else {
        $sp.Write("OFF 2`
")
        $offAt = $sw.Elapsed.TotalMilliseconds
        while ($sw.Elapsed.TotalMilliseconds -lt (-$d)) { }
        [void](Tcl $o "mww $($sym['t_tx_request']) 1")
        $ack = $sw.Elapsed.TotalMilliseconds
      }
      $r = $sp.ReadLine().Trim()
    } finally { Stop-Ocd $o }
    Start-Sleep -Milliseconds 3300
    [void](RSend "TIMEOUT 600000")
    $on = RSend "ON 2"
    Start-Sleep -Milliseconds 3500
    $res = & powershell -NoProfile -File $runtcl host_cutcheck.cfg.tmpl -Elf $Elf -Board board2 2>&1 | Out-String
    $res = ($res -replace "\r?\n(?!SOAK)", "")
    $boot = ($res -split "`n" | Where-Object { $_ -match "CUT_BOOT" } | Select-Object -First 1)
    $rest = ($res -split "`n" | Where-Object { $_ -match "CUT_RESTORED" } | Select-Object -First 1)
    if (-not $boot) { $fails++ } else { $fails = 0 }
    "$i,$d,$([math]::Round($ack,1)),$r,$boot" | Add-Content -Encoding ascii $Out
    "$i,$d,RESTORED,$rest" | Add-Content -Encoding ascii $Out
    Write-Output ("trial {0} delay {1} ms ack {2:N1} ms off_at {3:N1} -> {4}" -f $i, $d, $ack, $offAt, $boot)
    if ($fails -ge 3) { Write-Output "3 trials in a row without a boot report: stopping"; break }
  }
} finally {
  [void](RSend "TIMEOUT 600000")
  $st = RSend "STATE"; if ($st -notmatch "r2=1") { Start-Sleep -Milliseconds 3300; Write-Output (RSend "ON 2") }
  $sp.Close()
}
