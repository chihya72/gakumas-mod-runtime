#requires -Version 7.0
[CmdletBinding()]
param([string]$Editor = 'C:\Program Files\Unity\Hub\Editor\6000.0.67f1\Editor\Unity.exe')
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $PSScriptRoot).Parent.Parent.FullName
$project = Join-Path $root 'build\RC5ManagerUnity'
$log = Join-Path $root 'build\RC5ManagerUnity.log'
foreach ($dir in 'Assets\Editor', 'Packages', 'ProjectSettings') {
    [IO.Directory]::CreateDirectory((Join-Path $project $dir)) | Out-Null
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'manifest.json') -Destination (Join-Path $project 'Packages\manifest.json')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'ProjectVersion.txt') -Destination (Join-Path $project 'ProjectSettings\ProjectVersion.txt')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'BuildManager.cs') -Destination (Join-Path $project 'Assets\Editor\BuildManager.cs')
[string[]]$arguments = @('-batchmode','-quit','-projectPath',('"' + $project + '"'),'-executeMethod','BuildManager.Build','-logFile',('"' + $log + '"'))
$process = Start-Process -FilePath $Editor -ArgumentList $arguments -WindowStyle Hidden -PassThru
$process.WaitForExit()
if ($process.ExitCode -ne 0 -or !(Select-String -LiteralPath $log -SimpleMatch 'RC5 manager bundle checks passed' -Quiet)) {
    throw "Manager build or input checks failed. See $log"
}
Copy-Item -LiteralPath (Join-Path $project 'out\gmi_manager.bundle') -Destination (Join-Path $root 'packaging\gmi_manager.bundle')
Write-Output "Manager bundle verified. See $log"
