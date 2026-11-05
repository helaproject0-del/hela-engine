$path = 'C:\Users\Risidu\Desktop\hela\assets\motion\motorica.emp'
$f = [System.IO.File]::OpenRead($path)
$br = New-Object System.IO.BinaryReader($f)
$magic = [System.Text.Encoding]::ASCII.GetString($br.ReadBytes(4))
$nj = $br.ReadUInt32()
for ($i=0; $i -lt $nj; $i++) {
    $l = $br.ReadByte()
    $name = [System.Text.Encoding]::ASCII.GetString($br.ReadBytes($l))
    $br.ReadBytes(4 + 12 + 16) | Out-Null
}
$nc = $br.ReadUInt32()
Write-Host "Magic: $magic, Joints: $nj, Clips: $nc"
for ($c=0; $c -lt $nc; $c++) {
    $nl = $br.ReadByte()
    $cname = [System.Text.Encoding]::ASCII.GetString($br.ReadBytes($nl))
    $dur = $br.ReadSingle()
    $fps = $br.ReadSingle()
    $loop = $br.ReadByte()
    $nch = $br.ReadUInt32()
    Write-Host ("[{0}] {1} (dur={2:F2}s, fps={3}, loop={4})" -f $c, $cname, $dur, $fps, $loop)
    for ($ch=0; $ch -lt $nch; $ch++) {
        $j = $br.ReadInt32()
        $np = $br.ReadUInt32()
        $br.ReadBytes($np * 4) | Out-Null
        $nr = $br.ReadUInt32()
        $br.ReadBytes($nr * 4) | Out-Null
    }
}
$f.Close()
