# T-2026-10-29-07: power cut of board 2 (relay 2) while the rotor spins in velocity mode (no load), then re-power and read the boot state.
#   powershell -NoProfile -File t06_spincut.ps1 -Elf <hook elf> -Trials 3 -Speed 10 -Out <file>
# Needs: board 2 on a hook image with the CAN injection hook (t_tx_*), relay board, STLINK of board 2, board 1 OFF. -Speed is the rotor rad/s (host units x 15; keep it low: the cut leaves the rotor
# turning with the bridge dead, its back-EMF is the only energy). Aborts the series if the 3-tick peak exceeds 3 A while spinning. The relay sketch's 3 s minimum off time is respected.
param([string]$Elf, [int]$Trials = 3, [double]$Speed = 10.0, [string]$Out)
$ErrorActionPreference = "Stop"
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here "probes.ps1")
$sn = Get-ProbeSerial "board2"
$p = if ($env:CUBEIDE_PLUGINS) { $env:CUBEIDE_PLUGINS } else { "C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins" }
$ocd = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.openocd*" | Select-Object -First 1).FullName + "\tools\bin\openocd.exe"
$scr = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.debug.openocd*" | Select-Object -First 1).FullName + "\resources\openocd\st_scripts"
$nm = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32*" | Select-Object -First 1).FullName + "\tools\bin\arm-none-eabi-nm.exe"
$sym = @{}; & $nm $Elf | ForEach-Object { $x = "$_".Split(" "); if ($x.Count -ge 3) { $sym[$x[2]] = [Convert]::ToUInt32($x[0], 16) } }
$work = Join-Path $env:TEMP "motor-bench"
$runtcl = Join-Path $here "run_tcl.ps1"

$port = (Get-CimInstance Win32_PnPEntity | Where-Object { $_.Name -match 'Arduino.*\((COM\d+)\)' } | Select-Object -First 1).Name
[void]($port -match '\((COM\d+)\)'); $com = $Matches[1]
$sp = New-Object System.IO.Ports.SerialPort $com, 115200, "None", 8, "One"
$sp.NewLine = "`n"; $sp.ReadTimeout = 1500; $sp.WriteTimeout = 1000; $sp.DtrEnable = $false; $sp.RtsEnable = $false; $sp.Open()
$sp.Write("`n"); Start-Sleep -Milliseconds 200; $sp.DiscardInBuffer()
function RSend([string]$line) { $sp.Write($line + "`n"); while ($true) { $r = $sp.ReadLine().Trim(); if ($r.StartsWith("EVT")) { continue }; return $r } }
function F32Bits([double]$f) { return [BitConverter]::ToUInt32([BitConverter]::GetBytes([single]$f), 0) }
function BitsF32([uint32]$u) { return [BitConverter]::ToSingle([BitConverter]::GetBytes($u), 0) }

function Start-Ocd {
  $a = @("-s", "`"$scr`"", "-f", "interface/stlink-dap.cfg", "-c", "`"adapter serial $sn`"", "-f", "target/stm32g4x.cfg", "-c", "`"tcl_port 6666`"", "-c", "`"gdb_port disabled`"", "-c", "`"telnet_port disabled`"", "-c", "init")
  $proc = Start-Process -FilePath $ocd -ArgumentList $a -WindowStyle Hidden -PassThru -RedirectStandardError (Join-Path $work "t06_ocd.err") -RedirectStandardOutput (Join-Path $work "t06_ocd.out")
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
function ReadWord($o, [string]$name, [int]$off = 0) { $r = (Tcl $o ("read_memory {0} 32 1" -f ($sym[$name] + $off))).Trim(); return [uint32]([int64]$r -band 0xFFFFFFFFL) }
function Send($o, [uint32]$id, [uint32]$size, [uint32]$lo, [uint32]$hi) {
  [void](Tcl $o ("mww {0} {1}" -f $sym['t_tx_id'], $id)); [void](Tcl $o ("mww {0} {1}" -f $sym['t_tx_size'], $size))
  [void](Tcl $o ("mww {0} {1}" -f $sym['t_tx_lo'], $lo)); [void](Tcl $o ("mww {0} {1}" -f $sym['t_tx_hi'], $hi))
  [void](Tcl $o ("mww {0} 1" -f $sym['t_tx_request']))
}

"trial,speed_before_cut,ipk3_before_cut,boot" | Set-Content -Encoding ascii $Out
[void](RSend "TIMEOUT 600000")
$abortAll = $false
try {
  for ($i = 1; $i -le $Trials -and -not $abortAll; $i++) {
    [void](RSend "TIMEOUT 600000")
    $st = RSend "STATE"
    if ($st -notmatch "r2=1") { Write-Output (RSend "ON 2"); Start-Sleep -Milliseconds 4000 }
    $o = Start-Ocd
    $v = 0.0; $ipk = 0.0; $cut = $false
    try {
      Send $o 1 2 0x0101 0; Start-Sleep -Milliseconds 300       # NMT IDLE
      [void](Tcl $o ("mww {0} 0" -f $sym['s_error'])); [void](Tcl $o ("mww {0} 0" -f $sym['t_ipk3']))
      Send $o 1 2 0x0112 0; Start-Sleep -Milliseconds 150       # NMT velocity
      $hv = F32Bits ($Speed / 15.0)
      $t0 = Get-Date
      while ($true) {
        Send $o 0x301 8 0 $hv
        $v = BitsF32 (ReadWord $o 's_pc' 68); $ipk = BitsF32 (ReadWord $o 't_ipk3')
        if ($ipk -gt 3.0) { Send $o 1 2 0x0101 0; $abortAll = $true; Write-Output "ipk3 $ipk > 3 A: abort"; break }
        if ([math]::Abs($v) -ge 0.92 * $Speed) { break }
        if (((Get-Date) - $t0).TotalSeconds -gt 6) { $abortAll = $true; Write-Output "no spin-up (v=$v): abort"; Send $o 1 2 0x0101 0; break }
      }
      if (-not $abortAll) {
        for ($k = 0; $k -lt 8; $k++) { Send $o 0x301 8 0 $hv; $v = BitsF32 (ReadWord $o 's_pc' 68); $ipk = BitsF32 (ReadWord $o 't_ipk3') }
        $sp.Write("OFF 2`n"); $cut = $true
        try { $r = $sp.ReadLine().Trim() } catch { $r = "no reply" }
      }
    } finally { Stop-Ocd $o }
    if (-not $cut) { break }
    Start-Sleep -Milliseconds 3500
    [void](RSend "TIMEOUT 600000")
    $on = RSend "ON 2"
    Start-Sleep -Milliseconds 4000
    $res = & powershell -NoProfile -File $runtcl host_bootcheck.cfg.tmpl -Elf $Elf -Board board2 2>&1 | Out-String
    $res = ($res -replace "\r?\n(?!SOAK)", "")
    $boot = ($res -split "`n" | Where-Object { $_ -match "SOAK BOOT" } | Select-Object -First 1)
    "$i,$([math]::Round($v,1)),$([math]::Round($ipk,2)),$boot" | Add-Content -Encoding ascii $Out
    Write-Output ("trial {0}: v={1:N1} ipk3={2:N2} -> {3}" -f $i, $v, $ipk, $boot)
    if (-not $boot) { Write-Output "no boot report: stopping"; break }
  }
} finally {
  [void](RSend "TIMEOUT 600000")
  $st = RSend "STATE"; if ($st -notmatch "r2=1") { Start-Sleep -Milliseconds 3300; Write-Output (RSend "ON 2") }
  $sp.Close()
}
