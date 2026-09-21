param([string]$FixturePath = 'x64\FlatExportValidation')
$ErrorActionPreference = 'Stop'
$repoPath = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$fixture = (Resolve-Path -LiteralPath (Join-Path $repoPath $FixturePath)).Path

function Read-Entities([string]$Path) {
    $lines = [IO.File]::ReadAllLines($Path)
    if ($lines.Length % 2 -ne 0) { throw "Invalid DXF group pairs: $Path" }
    $section = ''; $previous = ''; $entity = $null
    for ($i = 0; $i -lt $lines.Length; $i += 2) {
        $code = $lines[$i].Trim(); $value = $lines[$i + 1].Trim()
        if ($code -eq '2' -and $previous -eq 'SECTION') { $section = $value }
        if ($section -eq 'ENTITIES') {
            if ($code -eq '0') {
                if ($null -ne $entity) { $entity }
                $entity = $null
                if ($value -ne 'ENDSEC') {
                    $entity = [pscustomobject]@{ Type = $value; Layer = ''; Pairs = [Collections.Generic.List[string]]::new() }
                }
            }
            if ($null -ne $entity) {
                if ($code -eq '8') { $entity.Layer = $value }
                # Handles can change when annotations are removed; geometry cannot.
                if ($code -notin @('5', '330', '360')) { $entity.Pairs.Add($code + '=' + $value) }
            }
        }
        if ($code -eq '0' -and $value -eq 'ENDSEC') { $section = '' }
        $previous = $value
    }
}

foreach ($size in '300_600', '900_1600', '2000_3000', '1000_1000') {
    $before = @(Read-Entities (Join-Path $fixture "before_$size.dxf"))
    $after = @(Read-Entities (Join-Path $fixture "after_$size.dxf"))
    $repeat = @(Read-Entities (Join-Path $fixture "repeat_$size.dxf"))
    $notes = @($before | Where-Object Layer -eq 'NOTES')
    $geometry = @($before | Where-Object Layer -eq '0')
    if ($notes.Count -eq 0 -or $geometry.Count -eq 0) { throw "Fixture does not reproduce the problem: $size" }
    # This fixture uses the user's blank template and turns datum display off.
    # Its outline consists of 20 lines, with no other intended drawing entities.
    if ($geometry.Count -ne 20) { throw "Unexpected fixture outline: $size" }
    foreach ($result in @(@{ Name = 'after'; Entities = $after }, @{ Name = 'repeat'; Entities = $repeat })) {
        $entities = $result.Entities
        if ($entities.Count -ne $geometry.Count) { throw "Unexpected entities in $($result.Name): $size" }
        for ($i = 0; $i -lt $geometry.Count; ++$i) {
            if ($entities[$i].Layer -ne '0' -or $entities[$i].Type -ne 'LINE' -or
                ($entities[$i].Pairs -join "`n") -cne ($geometry[$i].Pairs -join "`n")) {
                throw "Contour changed or non-geometric entity remains in $($result.Name): $size, entity $i"
            }
        }
    }
    Write-Output "DXF_GEOMETRY_PASS $size contour=20 removed_annotation_entities=$($notes.Count) repeat=unchanged"
}
