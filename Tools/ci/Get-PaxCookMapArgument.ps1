function Get-PaxCookMapArgument {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$ProjectRoot)

    $maps = @('/Game/Pax/Maps/Galaxy', '/Game/Pax/Demo/DemoRound')
    $config = Join-Path $ProjectRoot 'Config/DefaultGame.ini'
    $version = if (Test-Path -LiteralPath $config -PathType Leaf) {
        [regex]::Match([IO.File]::ReadAllText($config), '(?m)^[ \t]*ProjectVersion[ \t]*=[ \t]*(\d+\.\d+\.\d+)(?:[-+][^ \t\r\n;]+)?[ \t]*\r?$')
    }
    if ($version -and $version.Success -and [version]$version.Groups[1].Value -ge [version]'0.6.9') {
        $arena = Join-Path $ProjectRoot 'Content/Pax/Maps/SectorSurvival.umap'
        if (!(Test-Path -LiteralPath $arena -PathType Leaf)) {
            throw 'SectorSurvival.umap is required for the 0.6.9 and later package cook.'
        }
        $maps += '/Game/Pax/Maps/SectorSurvival'
    }
    return '-map=' + ($maps -join '+')
}
