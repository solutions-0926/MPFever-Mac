# How many instructions of the Windows game multiply and add in one step (FMA3), beside its plain multiplications (docs/NATIVE_INTEGRATION.md).
# It only READS the game's program and prints one line. A few hundred are chance (other bytes that look alike); a game built with them has thousands.
param([string]$Game = 'C:\Program Files (x86)\Steam\steamapps\common\Transport Fever 3\TransportFever3.exe')
$s = [Text.Encoding]::GetEncoding(28591).GetString([IO.File]::ReadAllBytes($Game))
$o = [Text.RegularExpressions.RegexOptions]::Singleline
$fma = [regex]::Matches($s, '\xC4[\xE2\xC2\x62\x42][\x00-\xFF][\x98-\x9F\xA8-\xAF\xB8-\xBF]', $o).Count
$mul = [regex]::Matches($s, '\xC5[\x00-\xFF]\x59', $o).Count
"MPFever count: fma=$fma mul=$mul size=$($s.Length)"
