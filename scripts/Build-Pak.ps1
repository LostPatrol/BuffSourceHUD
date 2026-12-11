# Author, cook, and verify Buff Source HUD with UE 4.27.2.
#Requires -Version 7.4
[CmdletBinding()]
param(
    [string]$EngineRoot = (Join-Path $env:ProgramFiles 'Epic Games/UE_4.27'),
    [string]$BuildRoot = 'D:/DRGModBuild/BuffSourceHUD'
)

$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false
$projectRoot = Split-Path $PSScriptRoot -Parent
$source = Join-Path $projectRoot 'engine/FSD'
$evidence = Join-Path $BuildRoot ('evidence-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$project = Join-Path $BuildRoot 'FSD.uproject'
$engine = Join-Path $EngineRoot 'Engine'
$editor = Join-Path $engine 'Binaries/Win64/UE4Editor-Cmd.exe'
$unrealPak = Join-Path $engine 'Binaries/Win64/UnrealPak.exe'
$dist = Join-Path $projectRoot 'dist'
$null = New-Item -ItemType Directory -Path $BuildRoot,$evidence,$dist -Force
Copy-Item -LiteralPath (Join-Path $source 'FSD.uproject'),(Join-Path $source 'Source') -Destination $BuildRoot -Recurse -Force
Write-Host "Build evidence $evidence"

# Record each tool's output and identify the failing stage.
function Invoke-Stage([string]$Tool, [string]$Stage, [string[]]$Arguments) {
    $log = Join-Path $evidence "$Stage.log"
    & $Tool @Arguments *> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log -Tail 45 | Write-Host
        throw "$Stage failed. See $log"
    }
}

$common = @($project,'-unattended','-nullrhi','-nosplash','-nosound','-nocrashreports')
Invoke-Stage (Join-Path $engine 'Build/BatchFiles/Build.bat') 'compile' @(
    'FSDEditor','Win64','Development',"-Project=$project",'-WaitMutex','-NoHotReloadFromIDE')
Invoke-Stage $editor 'author' ($common + @('-run=BuffSourceAuthor',"-abslog=$evidence/author-editor.log"))
if (!(Select-String -LiteralPath "$evidence/author-editor.log" -SimpleMatch 'BUFF_SOURCE_HUD_GENERATED' -Quiet)) {
    throw "Authoring did not finish. See $evidence/author-editor.log"
}

$cooked = Join-Path $evidence 'Cooked'
Invoke-Stage $editor 'cook' ($common + @('-run=Cook','-TargetPlatform=WindowsNoEditor','-NoDefaultMaps',
    '-NoGameAlwaysCook','-unversioned',"-CookDir=$BuildRoot/Content/BuffSourceHUD", "-OutputDir=$cooked", "-abslog=$evidence/cook-editor.log"))
$registry = Join-Path $evidence 'AssetRegistry.bin'
Invoke-Stage $editor 'registry' ($common + @('-run=BuffSourceAuthor',"-RegistryInput=$cooked/FSD/AssetRegistry.bin",
    "-RegistryOutput=$registry","-abslog=$evidence/registry-editor.log"))

# Package only the new Blueprints and their registry. Cooked stock-name fixtures stay here.
$files = [ordered]@{ 'AssetRegistry.bin' = $registry }
foreach ($name in 'InitCave','WBP_BuffSources','BP_BuffSourceSnapshot','BPI_BuffSedi','BP_BuffSediResolver') {
    foreach ($extension in 'uasset','uexp') {
        $relative = "Content/BuffSourceHUD/$name.$extension"
        $files[$relative] = Join-Path $cooked "FSD/$relative"
    }
}
$response = Join-Path $evidence 'pak-response.txt'
$files.GetEnumerator() | ForEach-Object {
    if (!(Test-Path -LiteralPath $_.Value -PathType Leaf)) { throw "Missing $($_.Value)" }
    '"{0}" "../../../FSD/{1}"' -f $_.Value, $_.Key
} | Set-Content -LiteralPath $response -Encoding utf8NoBOM
$pak = Join-Path $evidence 'BuffSourceHUD_P.pak'
Invoke-Stage $unrealPak 'pack' @($pak,"-Create=$response",'-abslog=NUL')
Invoke-Stage $unrealPak 'verify' @($pak,'-Verify','-abslog=NUL')
Invoke-Stage $unrealPak 'list' @($pak,'-List','-abslog=NUL')
$list = Get-Content -LiteralPath "$evidence/list.log" -Raw
$entries = @([regex]::Matches($list, '"([^"\r\n]+)" offset: \d+, size: \d+ bytes') | ForEach-Object { $_.Groups[1].Value })
if ($list -notmatch '(?m)Mount point \.\./\.\./\.\./FSD/\r?$' -or
    (Compare-Object @($files.Keys) $entries -CaseSensitive) -or
    !(Select-String -LiteralPath "$evidence/verify.log" -SimpleMatch "healthy, $($files.Count) files checked." -Quiet)) {
    throw "The Pak differs from the expected payload. See $evidence."
}
Copy-Item -LiteralPath $pak -Destination $dist -Force
Get-FileHash -LiteralPath (Join-Path $dist (Split-Path $pak -Leaf)) -Algorithm SHA256

# Archive the tested runtime package with its notices at the ZIP root.
$notice = Join-Path $projectRoot 'LICENSES.txt'
$zip = Join-Path $dist 'BuffSourceHUD-1.1.2.zip'
Compress-Archive -LiteralPath (Join-Path $dist 'BuffSourceHUD_P.pak'),$notice -DestinationPath $zip -Force
Get-FileHash -LiteralPath $zip -Algorithm SHA256
