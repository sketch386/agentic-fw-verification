# Run one OpenOCD Tcl template against the board. @SYM:name@ is replaced from the elf's symbol table,
# @SECS@/@BITS@/@CYCLES@ from -Arg. Output is filtered to the lines the templates print (SOAK/HOST/...).
# usage: powershell -NoProfile -File run_tcl.ps1 host_step.cfg.tmpl [-Arg 60] [-Elf path] [-Board board1|board2|<serial>]
param([string]$Tmpl, [string]$Arg = "0", [string]$Elf = "", [string]$Board = "")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here "probes.ps1")
$sn = Get-ProbeSerial $Board   # -Board board1|board2|<serial>; default in probes.cfg (two ST-LINKs are connected)
$work = if ($env:BENCH_WORK) { $env:BENCH_WORK } else { Join-Path $env:TEMP "motor-bench" }
if (-not $Elf) { $Elf = Join-Path $work "build\custom-motor-controller-fw.elf" }
$p = if ($env:CUBEIDE_PLUGINS) { $env:CUBEIDE_PLUGINS } else { "C:\ST\STM32CubeIDE_2.2.0\STM32CubeIDE\plugins" }
$ocd = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.openocd*" | Select-Object -First 1).FullName + "\tools\bin\openocd.exe"
$s = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.debug.openocd*" | Select-Object -First 1).FullName + "\resources\openocd\st_scripts"
$nm = (Get-ChildItem $p -Directory -Filter "com.st.stm32cube.ide.mcu.externaltools.gnu-tools-for-stm32*" | Select-Object -First 1).FullName + "\tools\bin\arm-none-eabi-nm.exe"
$sym = @{}; & $nm $Elf | ForEach-Object { $x = "$_".Split(" "); if ($x.Count -ge 3) { $sym[$x[2]] = "0x" + $x[0] } }
$t = (Get-Content (Join-Path $here "templates\$Tmpl") -Raw).Replace('@BITS@', $Arg).Replace("@SECS@", $Arg).Replace("@CYCLES@", $Arg)
$t = [regex]::Replace($t, '@SYM:(\w+)@', { param($m) $sym[$m.Groups[1].Value] })
New-Item -ItemType Directory -Force $work | Out-Null
$cfg = Join-Path $work "run_tcl_tmp.cfg"
$t | Set-Content -Encoding ascii $cfg
& $ocd -s $s -f interface/stlink-dap.cfg -c "adapter serial $sn" -f target/stm32g4x.cfg -f ($cfg.Replace('\','/')) 2>&1 | ForEach-Object { "$_" } | Select-String "^WDG|^GAIN|^FL|^HOST|^SOAK|^RST|rror"
