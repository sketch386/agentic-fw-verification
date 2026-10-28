param([string]$Elf, [string]$Mode = "resume", [int[]]$Ks = @(0,1,2,3,4,5,6,7), [int]$Wait = 5, [string]$Board = "")
. (Join-Path $PSScriptRoot "probes.ps1")
$sn = Get-ProbeSerial $Board
# For each k: emulate an AS5600 cut off mid-read (CPU halted, bit-banged START + 0x81 + ACK, k unconditional clocks, then clocks until the slave holds SDA low),
# give the pins back, then "resume" (firmware finds the stuck bus) or "reset" (the MCU boots into it), wait, and judge: encoder fault == 0 and the bus is
# not stuck (SDA low in fewer than 90% of 300 samples). One line per k.
$p = "C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins"
$ocd = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.openocd*" | Select-Object -First 1).FullName + "\tools\bin\openocd.exe"
$s = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.debug.openocd*" | Select-Object -First 1).FullName + "\resources\openocd\st_scripts"
$nm = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32*" | Select-Object -First 1).FullName + "\tools\bin\arm-none-eabi-nm.exe"
$sym = @{}
& $nm $Elf | ForEach-Object { $x = "$_".Split(" "); if ($x.Count -ge 3) { $sym[$x[2]] = "0x" + $x[0] } }
$encw = "0x{0:x}" -f ([Convert]::ToInt32($sym["s_encoder"], 16) + 4)
$rc = if ($sym["t_rec_calls"]) { $sym["t_rec_calls"] } else { "0x20000000" }
$rr = if ($sym["t_rec_released"]) { $sym["t_rec_released"] } else { "0x20000000" }
$tmpl = @'
init
proc r1 {a} { return [lindex [read_memory $a 32 1] 0] }
proc sda {} { return [expr {([r1 0x48000410] >> 7) & 1}] }
proc sclhi {} { mww 0x48000418 [expr {1<<8}] }
proc scllo {} { mww 0x48000418 [expr {1<<(8+16)}] }
proc sdahi {} { mww 0x48000418 [expr {1<<7}] }
proc sdalo {} { mww 0x48000418 [expr {1<<(7+16)}] }
proc sendbit {b} { if {$b} { sdahi } else { sdalo }; sclhi; scllo }
set rc0 [r1 RC]
halt
set moder [r1 0x48000400]; set otyper [r1 0x48000404]; set cr1 [r1 0x40005400]
mww 0x40005400 [expr {$cr1 & ~1}]
mww 0x48000404 [expr {$otyper | (1<<7) | (1<<8)}]
mww 0x48000418 [expr {(1<<7)|(1<<8)}]
mww 0x48000400 [expr {($moder & ~((3<<14)|(3<<16))) | (1<<14) | (1<<16)}]
sdahi; sclhi; sdalo; scllo
foreach b {1 0 0 0 0 0 0 1} { sendbit $b }
sdahi; sclhi; scllo
for {set i 0} {$i < KK} {incr i} { sclhi; scllo }
set stuck 0
for {set i 0} {$i < 16} {incr i} { if {[sda] == 0} { set stuck 1; break }; sclhi; scllo }
sclhi
set sda_stuck [expr {[sda] == 0}]
mww 0x48000400 $moder
mww 0x48000404 $otyper
mww 0x40005400 $cr1
if {"MODE" == "reset"} { reset run } else { resume }
after [expr {WAIT * 1000}]
set low 0
for {set i 0} {$i < 300} {incr i} { if {([r1 0x48000410] >> 7) & 1} {} else { incr low } }
set w [r1 ENCW]
echo [format "RESULT k=%d slave_stuck=%d fault=%d status=0x%02x sda_low=%d/300 recoveries=%d released=%d" KK $sda_stuck [expr {($w>>24)&0xFF}] [expr {($w>>16)&0xFF}] $low [expr {[r1 RC] - $rc0}] [r1 RR]]
shutdown
'@
foreach ($k in $Ks) {
  $tcl = $tmpl.Replace("MODE", $Mode).Replace("WAIT", "$Wait").Replace("KK", "$k").Replace("ENCW", $encw).Replace("RC", $rc).Replace("RR", $rr)
  $f = Join-Path $env:TEMP "i2c_matrix.tcl"
  $tcl | Set-Content -Encoding ascii $f
  $out = & $ocd -s $s -f interface/stlink-dap.cfg -c "adapter serial $sn" -f target/stm32g4x.cfg -f ($f.Replace('\', '/')) 2>&1 | ForEach-Object { "$_" } | Select-String "^RESULT|rror"
  $line = "$out"
  $ok = $false
  if ($line -match "slave_stuck=(\d) fault=(\d) .* sda_low=(\d+)/300") { $ok = ($matches[1] -eq "1") -and ($matches[2] -eq "0") -and ([int]$matches[3] -lt 270) }
  "{0}  mode={1}  {2}" -f $(if ($ok) { "PASS" } else { "FAIL" }), $Mode, $line
}
