# Compila el runtime nativo en Windows con el entorno de Visual Studio (x64).
#
# Uso, desde una PowerShell normal (no hace falta la Developer PowerShell):
#   powershell -NoProfile -ExecutionPolicy Bypass -File C:\dev\gatcha-force\tools\win\build.ps1 [opciones]
# Desde WSL:
#   powershell.exe -NoProfile -ExecutionPolicy Bypass -File 'C:\dev\gatcha-force\tools\win\build.ps1' [opciones]
#
# Opciones:
#   -Check               solo carga el entorno y muestra las versiones de cl, clang-cl, cmake y ninja
#   -Compiler msvc|clang-cl|llvm-mingw   compilador (msvc por defecto). llvm-mingw es el de la release: no lleva
#                        código de Microsoft; la primera vez compila sus dependencias (tools/win/dependencias.py)
#   -Deps <carpeta>      dónde están o se dejan esas dependencias (build\win-deps por defecto)
#   -Salida <carpeta>    directorio de compilación (build\win-<compilador> por defecto)
#   -Config <tipo>       CMAKE_BUILD_TYPE (RelWithDebInfo por defecto)
#   -Clean               borra el directorio de compilación antes de configurar
#   -CMakeArgs <args>    argumentos extra para la configuración de CMake
#
# Localiza Visual Studio con vswhere, carga su entorno con Launch-VsDevShell.ps1 -Arch amd64
# -HostArch amd64 y llama a CMake con Ninja sobre runtime/. Sale con el código de error de CMake.
[CmdletBinding()]
param(
    [switch]$Check,
    [ValidateSet('msvc', 'clang-cl', 'llvm-mingw')][string]$Compiler = 'msvc',
    [string]$Config = 'RelWithDebInfo',
    [switch]$Clean,
    [string]$Deps = '',
    [string]$Salida = '',
    [string[]]$CMakeArgs = @()
)
$ErrorActionPreference = 'Stop'
# Salida en UTF-8 (también cuando se llama desde WSL, que la lee como UTF-8)
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$repo = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$source = Join-Path $repo 'runtime'
$build = if ($Salida) { $Salida } else { Join-Path $repo ("build\win-" + $Compiler) }

# 1. Visual Studio con las herramientas de C++ para x64
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path $vswhere)) { throw "No se encuentra vswhere: $vswhere" }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { throw 'vswhere no encuentra una instalación de Visual Studio con las herramientas de C++ x64' }
$devshell = Join-Path $vs 'Common7\Tools\Launch-VsDevShell.ps1'
if (-not (Test-Path $devshell)) { throw "No se encuentra Launch-VsDevShell.ps1 en $vs" }

# 2. Entorno de compilación x64 en esta sesión (sin cambiar de directorio)
& $devshell -Arch amd64 -HostArch amd64 -SkipAutomaticLocation | Out-Null
Write-Host "Visual Studio: $vs"

function Show-Tool($name, $versionArgs) {
    $cmd = Get-Command $name -ErrorAction SilentlyContinue
    if (-not $cmd) { Write-Host ("  {0,-9} no está en el PATH" -f $name); return $false }
    # cl escribe su cabecera por stderr: en Windows PowerShell 5.1, con 'Stop', eso sería un error
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
    $out = & $cmd.Source @versionArgs 2>&1 | ForEach-Object { "$_" } | Select-Object -First 1
    $ErrorActionPreference = $prev
    Write-Host ("  {0,-9} {1}  ({2})" -f $name, $out, $cmd.Source)
    return $true
}

$ok = $true
$ok = (Show-Tool 'cl' @()) -and $ok
$ok = (Show-Tool 'clang-cl' @('--version')) -and $ok
$ok = (Show-Tool 'cmake' @('--version')) -and $ok
$ok = (Show-Tool 'ninja' @('--version')) -and $ok
if ($Check) { if ($ok) { exit 0 } else { exit 1 } }
if (-not $ok) { throw 'Faltan herramientas en el entorno de Visual Studio (ver arriba)' }

# 3. Configurar y compilar
if (-not (Test-Path (Join-Path $source 'CMakeLists.txt'))) {
    [Console]::Error.WriteLine("No existe $source\CMakeLists.txt (el esqueleto del runtime es el paso 1 del M0).")
    exit 2
}
if ($Clean -and (Test-Path $build)) { Remove-Item -Recurse -Force $build }

if ($Compiler -eq 'llvm-mingw') {
    # De Visual Studio solo se usan cmake y ninja: ni su compilador ni el SDK de Windows.
    if (-not $Deps) { $Deps = Join-Path $repo 'build\win-deps' }
    $prev = $ErrorActionPreference; $ErrorActionPreference = 'Continue'  # git y cargo cuentan su avance por stderr
    & python (Join-Path $PSScriptRoot 'dependencias.py') --salida $Deps
    $ErrorActionPreference = $prev
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $d = (Resolve-Path $Deps).Path -replace '\\', '/'
    $env:PATH = "$d/llvm-mingw/bin;$env:PATH"
    foreach ($v in 'INCLUDE', 'LIB', 'LIBPATH', 'CL') { Remove-Item "env:$v" -ErrorAction SilentlyContinue }
    $cc = 'x86_64-w64-mingw32-clang.exe'; $cxx = 'x86_64-w64-mingw32-clang++.exe'
    $CMakeArgs = @('-DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres.exe', "-DCMAKE_PREFIX_PATH=$d/inst/dawn;$d/inst/sdl;$d/inst/nod",
        '-DAURORA_DAWN_PROVIDER=system', '-DAURORA_SDL3_PROVIDER=system', '-DAURORA_NOD_PROVIDER=system') + $CMakeArgs
} else {
    $cc = if ($Compiler -eq 'msvc') { 'cl' } else { 'clang-cl' }; $cxx = $cc
}
& cmake -S $source -B $build -G Ninja "-DCMAKE_BUILD_TYPE=$Config" "-DCMAKE_C_COMPILER=$cc" "-DCMAKE_CXX_COMPILER=$cxx" @CMakeArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& cmake --build $build
exit $LASTEXITCODE
