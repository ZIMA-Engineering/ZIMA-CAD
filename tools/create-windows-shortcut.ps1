# Desktop shortcut targets the GUI executable directly: no cmd.exe console.
param([string]$Destination = (Join-Path ([Environment]::GetFolderPath('Desktop')) 'zima-cad.lnk'))
$ErrorActionPreference = 'Stop'
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
# Match zima-cad.bat even if a previous build still exists beside CMakeCache.txt.
$cache = Join-Path $projectRoot 'build\cpp-windows-release\CMakeCache.txt'
$candidates = @(
    if (Test-Path -LiteralPath $cache -PathType Leaf) {
        $entry = Select-String -LiteralPath $cache -Pattern '^CMAKE_RUNTIME_OUTPUT_DIRECTORY:[^=]+=(.+)$' |
            Select-Object -First 1
        if ($entry) {
            [IO.Path]::Combine($entry.Matches[0].Groups[1].Value, 'zima-cad-cpp.exe')
        }
    }
    foreach ($directory in 'cpp-windows-release', 'cpp-release', 'cpp-debug') {
        Join-Path $projectRoot "build\$directory\zima-cad-cpp.exe"
    }
)
$executable = $candidates |
    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
    Select-Object -First 1
if (-not $executable) { throw 'Build zima-cad-cpp before creating the shortcut.' }
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut([IO.Path]::GetFullPath($Destination))
$shortcut.TargetPath = $executable
$shortcut.Arguments = '--working-directory "' + $projectRoot + '"'
$shortcut.WorkingDirectory = $projectRoot
$icon = Join-Path $projectRoot 'cpp\app\windows\app-icon.ico'
$shortcut.IconLocation = if (Test-Path -LiteralPath $icon -PathType Leaf) { "$icon,0" } else { "$executable,0" }
$shortcut.Description = 'ZIMA-CAD'
$shortcut.WindowStyle = 1
$shortcut.Save()
Write-Output "ZIMA-CAD shortcut: $Destination"
