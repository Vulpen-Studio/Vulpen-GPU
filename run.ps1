# Build and run Vulpen: .\run.ps1 [--debug | --release] [--cli | --ide | --<project> |
#                                  view.vlp] [vulpen's options], or .\run.ps1 --install-desktop
$ErrorActionPreference = 'Stop'

$default = '--ide' # what runs when no view is named; --cli runs the cli alone

# As run.sh's: live is release's flags with live swaps and validation, --debug and
# --release name the other two.
$preset = 'live'
$rest = @($args)
if ($rest.Count -gt 0 -and @('--debug', '--release') -contains $rest[0]) { $preset = $rest[0].Substring(2); $rest = @($rest | Select-Object -Skip 1) }
$recipes = Join-Path $PSScriptRoot 'src\runtime\recipes\vulpen'
$projects = Join-Path $PSScriptRoot 'projects'
# --install-desktop gives this checkout a Start menu entry, Vulpen with its icon, which
# runs this script in the PowerShell running it now, its console minimized; the taskbar
# and alt+tab take the icon from vulpen.exe itself (src\runtime\icon\vulpen.rc.in). It
# writes the one shortcut, names it, and runs nothing else; removing it takes it back.
if ($rest.Count -gt 0 -and $rest[0] -eq '--install-desktop') {
    $link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Vulpen.lnk'
    $shortcut = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
    $shortcut.TargetPath = (Get-Process -Id $PID).Path
    $shortcut.Arguments = "-NoProfile -File `"$PSCommandPath`""
    $shortcut.WorkingDirectory = $HOME
    $shortcut.IconLocation = Join-Path $PSScriptRoot 'src\runtime\icon\vulpen.ico'
    $shortcut.Description = 'Write C++ and GLSL side by side, wire them as a graph, change them while they run'
    $shortcut.WindowStyle = 7
    $shortcut.Save()
    Write-Output "wrote $link"
    exit 0
}
$options = '--log', '--log-file', '--frames', '--fps', '--first-frame', '--source', '--size', '--restart'
# An app's flag and a project's are the script's own and stand for views, so vulpen knows
# no app or project by name (V05): --cli for the cli's view.vlp, which vulpen starts
# with, and --ide for the cli's and the ide's, which vulpen then hosts beside the
# projects, as it hosts each view named after the first. vulpen's options come before a
# project, so one named like an option runs by its path; each takes a value, and any
# other word is a view. A view.vlp outside projects\, as a project in a repository of its
# own, builds as one there: its folder goes into the build tree's mounted-views, which the
# build reads (CMakeLists.txt). The tree holds one view of each name, so it takes the
# place of a folder of its name there, as a second checkout of a repository does the
# first's, and one named like a project in projects\ is refused, as it would run that
# project's code.
# vulpen's --log sets how much the build says too: all of it at debug, and at any other
# level its newest line, as progress while it builds, and all of it when it fails (C09),
# so a long build says what it builds and a quick one leaves nothing behind. Each run's
# log goes to docs\logs\, which git ignores, named for when it started, the newest 20
# kept, so a run on another machine leaves behind what went wrong, a failed build's
# output with it; --log-file names another file, and that one alone is written.
function App($flag) {
    @(Join-Path $recipes 'cli\view.vlp') + @(if ($flag -eq '--ide') { Join-Path $recipes 'ide\view.vlp' })
}
# The view.vlp of the project of that name in projects\, or in a folder there that groups
# projects, as triangles\ does; none when no project has it.
function ProjectOf($name) {
    @(Join-Path $projects "$name\view.vlp"
      Get-ChildItem -LiteralPath $projects -Directory -ErrorAction SilentlyContinue |
          ForEach-Object { Join-Path $_.FullName "$name\view.vlp" }) |
        Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
}
$arguments = @()
$opened = @() # the targets of the projects it opens, as nodes.cmake names them
$mounted = @() # the folders of those outside projects\
$named = $false
$verbose = $false
$log = $null
for ($i = 0; $i -lt $rest.Count; $i++) {
    if ($rest[$i] -in '--cli', '--ide') {
        $arguments += App $rest[$i]; $named = $true
    } elseif ($rest[$i] -in $options) {
        if ($rest[$i] -eq '--log' -and $rest[$i + 1] -eq 'debug') { $verbose = $true }
        if ($rest[$i] -eq '--log-file') { $log = $rest[$i + 1] }
        $arguments += $rest[$i]
        if ($i + 1 -lt $rest.Count) { $i++; $arguments += $rest[$i] }
    } elseif ($rest[$i] -like '--*') {
        $name = $rest[$i] -replace '^--'
        $project = ProjectOf $name
        # vulpen names an option it does not know.
        if ($project) {
            $arguments += $project; $named = $true; $opened += "vulpen_view_$name"
        } else { $arguments += $rest[$i] }
    } else {
        $arguments += $rest[$i]; $named = $true
        $folder = Split-Path -Parent ([System.IO.Path]::GetFullPath($rest[$i]))
        $above = Split-Path -Parent $folder
        if ($above -eq $projects -or ((Split-Path -Parent $above) -eq $projects -and
                -not (Test-Path -LiteralPath (Join-Path $above 'view.vlp')))) {
            $opened += "vulpen_view_$(Split-Path -Leaf $folder)"
        } elseif ((Test-Path -LiteralPath (Join-Path $folder 'view.vlp')) -and
                  -not $folder.StartsWith((Join-Path $PSScriptRoot 'src\'))) {
            if ($project = ProjectOf (Split-Path -Leaf $folder)) {
                throw "$folder is named like the project in $(Split-Path -Parent $project), and a build tree holds one view of each name: rename its folder to run it"
            }
            $mounted += $folder.Replace('\', '/')
            $opened += "vulpen_view_$(Split-Path -Leaf $folder)"
        }
    }
}
if (-not $named) { $arguments = @(App $default) + $arguments }
if (-not $log) {
    $logs = Join-Path $PSScriptRoot 'docs\logs'
    $log = Join-Path $logs "run-$([DateTime]::UtcNow.ToString("yyyyMMdd'T'HHmmss'Z'")).log"
    # By name, so oldest first.
    Get-ChildItem -LiteralPath $logs -Filter 'run-*.log' -ErrorAction SilentlyContinue |
        Sort-Object Name | Select-Object -SkipLast 19 | Remove-Item
    $arguments += '--log-file', $log
}
$folder = Split-Path -Parent $log
if ($folder) { New-Item -ItemType Directory -Force -Path $folder | Out-Null }

# What a build needs and this machine lacks, all of it at once, each with the line that
# installs it, as run.sh's; empty where it lacks nothing. Asked before a build folder is
# first configured, which it then stops, and after a build failed.
function Lacking {
    $has = { param($name) [bool](Get-Command $name -CommandType Application -ErrorAction SilentlyContinue) }
    $lines = @()
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $visual = if (Test-Path -LiteralPath $vswhere) {
        & $vswhere -latest -products * -requiresAny -property installationPath `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 Microsoft.VisualStudio.Component.VC.Tools.ARM64
    }
    if (-not $visual -and -not $env:CXX -and -not (& $has 'cl')) {
        $lines += "  a C++ compiler: Visual Studio's, or its Build Tools alone"
        $lines += '    winget install Microsoft.VisualStudio.2022.BuildTools --override "--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended"'
    }
    if (-not (& $has 'cmake')) { $lines += '  CMake', '    winget install Kitware.CMake' }
    if (-not (& $has 'glslangValidator') -or -not (& $has 'spirv-val') -or -not $env:VULKAN_SDK) {
        $lines += '  the Vulkan SDK', '    winget install KhronosGroup.VulkanSDK'
    }
    if (-not (PythonName)) { $lines += '  Python 3', '    winget install Python.PythonInstallManager' }
    if (-not $lines) { return }
    $lines = @('Vulpen builds itself as it starts, and this machine lacks:') + $lines
    $lines += 'Then open a new terminal, which sees what was installed, and start again.',
              'More: README.md, Prerequisites. Stuck here? Tell us which line:',
              '  https://github.com/Vulpen-Studio/Vulpen-GPU/issues/new?template=setup.yml'
    Add-Content -LiteralPath $log -Value $lines -Encoding utf8
    $lines
}
# How Python 3 is called here: python3, as the ide's parts and ai call it, else python or
# py; none where there is none. Asked its version, as Windows has a python3 of its own that
# only names the Store.
function PythonName {
    foreach ($name in 'python3', 'python', 'py') {
        if (Get-Command $name -CommandType Application -ErrorAction SilentlyContinue) {
            if ("$(try { & $name --version 2>&1 } catch { })" -match '^Python 3') { return $name }
        }
    }
}

# The ide's parts and ai call python3, which python.org's installer does not make: where
# Python answers to python or py alone, a python3.exe that starts it goes into out\python3,
# first on the PATH of this run, and nowhere else. It is the one a virtual environment has
# as its python, which starts the Python that made it whatever its own name.
function NamePython3 {
    $python = PythonName
    if (-not $python -or $python -eq 'python3') { return }
    $folder = Join-Path $PSScriptRoot 'out\python3'
    $scripts = Join-Path $folder 'Scripts'
    $named = Join-Path $scripts 'python3.exe'
    if (-not (Test-Path -LiteralPath $named)) {
        try { & $python -m venv --without-pip $folder 2>&1 | Out-Null } catch { }
        $made = Join-Path $scripts 'python.exe'
        if (Test-Path -LiteralPath $made) { Move-Item -LiteralPath $made -Destination $named }
    }
    $env:PATH = $scripts + [System.IO.Path]::PathSeparator + $env:PATH
    if ((PythonName) -ne 'python3') {
        Write-Host "Vulpen's ide calls python3, and only $python answers here: copy python.exe as python3.exe beside it."
    }
}

# CMake reads the presets from the current folder; vulpen itself runs from the
# caller's, since nothing in it may depend on the working directory. One build at a time
# on a tree, as two at once corrupt it: the build folder's build.lock, opened unshared,
# which a running vulpen's builds open so too, and let go before vulpen starts.
# vulpen's target builds the engine, the library and the apps, which vulpen needs; a
# project's builds its nodes, and only for the projects it opens, so one broken never
# keeps vulpen from starting: its nodes name why, as run.sh says. A release vulpen links
# every project's nodes, so its target builds them all.
$built = Join-Path $PSScriptRoot "out\build\$preset"
New-Item -ItemType Directory -Force -Path $built | Out-Null
if (-not (Test-Path -LiteralPath (Join-Path $built 'CMakeCache.txt'))) {
    if ($lacking = @(Lacking)) { $lacking | Out-Host; exit 2 }
}
NamePython3
# Before the build, which reads them as it configures, each in place of a line of its
# name, as Live.cpp writes them too; with no byte order mark, which no path starts with.
$mounts = Join-Path $built 'mounted-views'
foreach ($mount in $mounted) {
    $lines = @(if (Test-Path -LiteralPath $mounts) { Get-Content -LiteralPath $mounts })
    if ($mount -notin $lines) {
        $kept = @($lines | Where-Object { $_ -and (Split-Path -Leaf $_) -ne (Split-Path -Leaf $mount) })
        [System.IO.File]::WriteAllLines($mounts, [string[]]($kept + $mount))
    }
}
$lock = $null
while (-not $lock) {
    try { $lock = [System.IO.File]::Open((Join-Path $built 'build.lock'), 'OpenOrCreate', 'ReadWrite', 'None') }
    catch [System.IO.IOException] { Start-Sleep -Milliseconds 100 }
}
Push-Location -LiteralPath $PSScriptRoot
try {
    # Continue: a native command's stderr is part of what the build said, not a failure.
    $ErrorActionPreference = 'Continue'
    # As run.sh's: vulpen's build, failing, runs once more from a clean tree before it
    # fails, the cache and every output dropped, as a tree an older or failed build left
    # can fail where a clean one builds; the first failure goes to the log too.
    function Build($target, $clean) {
        # What --fresh drops, dropped by hand, as run.sh's: a CMake before 3.24 refuses
        # --fresh, and its retry would then name the flag in place of the version asked for.
        if ($clean) {
            Remove-Item -LiteralPath (Join-Path $built 'CMakeCache.txt'), (Join-Path $built 'CMakeFiles') `
                -Recurse -Force -ErrorAction SilentlyContinue
        }
        & {
            if ($target -eq 'vulpen') { cmake --preset $preset }
            if ($LASTEXITCODE -eq 0) {
                cmake --build --preset $preset --parallel --target $target @(if ($clean) { '--clean-first' })
            }
        } 2>&1 | ForEach-Object {
            if ($verbose) { "$_" | Out-Host } elseif ("$_") { Write-Progress -Activity 'build' -Status "$_" }
            "$_"
        }
        Write-Progress -Activity 'build' -Completed
    }
    $said = Build 'vulpen'
    $engine = $LASTEXITCODE
    $first = @()
    if ($engine -ne 0) {
        $retry = 'the build failed; building once more from a clean tree'
        Write-Host $retry
        $first = @($said) + $retry
        $said = Build 'vulpen' $true
        $engine = $LASTEXITCODE
    }
    if ($engine -ne 0 -and -not $verbose) { $said | Out-Host }
    $failed = @()
    if ($engine -eq 0) {
        foreach ($target in $opened) {
            $project = Build $target
            if ($LASTEXITCODE -ne 0) { $failed += $target; $said += $project }
            elseif ($verbose) { $said += $project }
        }
    }
    $ErrorActionPreference = 'Stop'
} finally { Pop-Location; $lock.Dispose() }
# From the caller's folder, as vulpen names it.
if ($engine -ne 0 -or $failed -or $verbose -or $first) {
    Add-Content -LiteralPath $log -Value (@($first) + @($said)) -Encoding utf8
}
if ($engine -ne 0) {
    Lacking | Out-Host
    exit $engine
}
foreach ($target in $failed) {
    Write-Host "$($target -replace '^vulpen_view_') failed to build, so its nodes say why as vulpen starts; the build said it in $log"
}

& "$PSScriptRoot\out\build\$preset\vulpen.exe" @arguments
exit $LASTEXITCODE
