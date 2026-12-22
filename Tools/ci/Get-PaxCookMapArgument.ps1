function Get-PaxCookMapArgument {
    [CmdletBinding()]
    param([Parameter(Mandatory=$true)][string]$ProjectRoot)

    # The campaign cook always packages exactly the galaxy map and the demo round.
    return '-map=/Game/Pax/Maps/Galaxy+/Game/Pax/Demo/DemoRound'
}
