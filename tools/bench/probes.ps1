# Dot-source from the bench PowerShell scripts: Get-ProbeSerial board1|board2|<serial>|"" (empty = the default board in probes.cfg).
function Get-ProbeSerial([string]$Board) {
  $cfg = @{}
  Get-Content (Join-Path $PSScriptRoot "probes.cfg") | ForEach-Object { if ($_ -match '^\s*(\w+)\s*=\s*(\S+)\s*$') { $cfg[$Matches[1]] = $Matches[2] } }
  if (-not $Board) { $Board = $cfg["default"] }
  if ($cfg.ContainsKey($Board)) { return $cfg[$Board] }
  if ($Board -match '^[0-9A-Fa-f]{24}$') { return $Board }
  throw "Unknown board '$Board' (board1, board2 or a 24-digit ST-LINK serial number)"
}
