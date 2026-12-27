# Transparent pixel cat head based on the original desktop sprite.
$rows=@(
'................',
'..XX........XX..',
'.XGGX......XGGX.',
'.XGPGXXXXXXGPGX.',
'.XGPPGGGGGGPPGX.',
'.XGGGGGGGGGGGGX.',
'.XGGGGGGGGGGGGX.',
'.XGGXGGGGGGXGGX.',
'.XGGXGGGGGGXGGX.',
'.XGGXGGPPGGXGGX.',
'.XGPPGGGGGGPPGX.',
'.XGGGGGXXGGGGGX.',
'..XGGGGGGGGGGX..',
'...XXXXXXXXXX...',
'................',
'................')
$colors=@{'X'='19202C';'G'='FFC76F';'P'='FF8277'}
$sizes=16,20,24,32,40,48,64,128
$b=[IO.BinaryWriter]::new([IO.File]::Create("$PWD\cat.ico"))
function Put16($v){$b.Write([uint16]$v)}
function Put32($v){$b.Write([uint32]$v)}
Put16 0;Put16 1;Put16 $sizes.Count
$offset=6+16*$sizes.Count
foreach($n in $sizes){
 $size=40+4*$n*$n+4*$n*[Math]::Ceiling($n/32)
 Put16 ($n*257);Put16 0;Put16 1;Put16 32;Put32 $size;Put32 $offset;$offset+=$size
}
foreach($n in $sizes){
 Put32 40;Put32 $n;Put32 (2*$n);Put16 1;Put16 32;Put32 0;Put32 (4*$n*$n);Put32 0;Put32 0;Put32 0;Put32 0
 $mask=[byte[]]::new(4*$n*[Math]::Ceiling($n/32))
 for($y=0;$y -lt $n;$y++){
  $row=$rows[([int][Math]::Floor(($n-$y-0.5)*16/$n))]
  for($x=0;$x -lt $n;$x++){
   $val=[string]$row[([int][Math]::Floor(($x+0.5)*16/$n))]
   if($val -eq '.'){
    Put32 0
    $idx=[int]($y*4*[Math]::Ceiling($n/32)+[Math]::Floor($x/8))
    $mask[$idx]=$mask[$idx] -bor (128 -shr ($x%8))
   }else{Put32 ([Convert]::ToUInt32(('FF'+$colors[$val]),16))}
  }
 }
 $b.Write($mask)
}
$b.Close()
