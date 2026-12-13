# PowerShell stand-in for devtools/bin/texttoarray.pl (no perl on this machine).
#   texttoarray.pl <input file> <symbol name>  >  <output .h>
# Emits: static unsigned char <symbol>[] = { 0x..,.., 0x00 };
param(
    [Parameter(Mandatory, Position = 0)][string]$Script,
    [Parameter(Mandatory, Position = 1)][string]$InputPath,
    [Parameter(Mandatory, Position = 2)][string]$Name
)

$bytes = [IO.File]::ReadAllBytes($InputPath)
$sb = [Text.StringBuilder]::new()
[void]$sb.Append("static unsigned char $Name[] = {`n    ")
for ($i = 0; $i -lt $bytes.Length; $i++) {
    [void]$sb.Append(('0x{0:x2},' -f $bytes[$i]))
    if (($i % 20) -eq 19) { [void]$sb.Append("`n    ") }
}
[void]$sb.Append("0x00`n};`n")

$out = [Console]::OpenStandardOutput()
$tmp = [Text.Encoding]::ASCII.GetBytes($sb.ToString())
$out.Write($tmp, 0, $tmp.Length)
$out.Flush()
