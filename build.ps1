# Compile Atlas Menu et lance ses tests. Ne copie rien dans VODKA.
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
New-Item -ItemType Directory -Force build | Out-Null
$zig = if ($env:ZIG) { $env:ZIG } else { "$PSScriptRoot\..\Outils\zig-windows-x86_64-0.13.0\zig.exe" }
# Le contrat avec les autres mods doit être le même partout.
foreach ($partage in 'atlas_link.h', 'pad.h') { foreach ($mod in 'VI_Speedometer', 'VI_Ringtones', 'VI_Markers') {
    if ($mod -eq 'VI_Markers' -and $partage -eq 'pad.h') { continue } # le sien lit Triangle et Carré
    $copie = "$PSScriptRoot\..\$mod\src\$partage"
    if ((Test-Path $copie) -and (Get-FileHash $copie).Hash -ne (Get-FileHash "src\$partage").Hash) { throw "$partage différent dans $mod" }
} }
$libs = '-luser32 -lgdi32 -lgdiplus -lwinhttp -lbcrypt'
$flags = 'cc -target x86_64-windows.win10-gnu -O2 -Wall -Wextra -Werror'
$jobs = "$flags -shared src/atlas_menu.c $libs -o build/Atlas_Menu.dll",
    "$flags tests/test_atlas_menu.c $libs -o build/test_atlas_menu.exe",
    "$flags -Wno-unused-function tests/test_shop.c $libs -lws2_32 -o build/test_shop.exe",
    "$flags tests/test_pad.c -luser32 -o build/test_pad.exe" |
    ForEach-Object { $p = Start-Process $zig $_ -NoNewWindow -PassThru; $null = $p.Handle; $p }
$jobs | ForEach-Object { $_.WaitForExit() }
if ($jobs | Where-Object ExitCode -ne 0) { throw 'compilation' }
Move-Item build\Atlas_Menu.dll build\Atlas_Menu.asi -Force
# Les parties du menu et le téléchargement en même temps ; une copie par partie, donc un fichier de réglages chacune.
'menu', 'mods', 'carte' | ForEach-Object { Copy-Item build\test_atlas_menu.exe "build\test_$_.exe" -Force }
$tests = 'menu', 'fenetre', 'mods', 'carte', 'shop', 'pad' | ForEach-Object {
    $exe = if ($_ -eq 'fenetre') { 'build\test_atlas_menu.exe' } else { "build\test_$_.exe" }
    $p = Start-Process $exe $_ -NoNewWindow -PassThru -RedirectStandardOutput "build\test-$_.txt"; $null = $p.Handle; $p
}
$tests | ForEach-Object { $_.WaitForExit() }
Get-Content build\test-menu.txt, build\test-fenetre.txt, build\test-mods.txt, build\test-carte.txt, build\test-shop.txt, build\test-pad.txt
if ($tests | Where-Object ExitCode -ne 0) { throw 'tests' }
# Démarrage avec le vrai code VISE 0.9.1.
$essai = "$PSScriptRoot\..\Outils\essai-vise.ps1"
if (Test-Path $essai) { & $essai build\Atlas_Menu.asi '\[Atlas_Menu\] .* loaded, End' } else { 'VISE 0.9.1 : NON VERIFIE, outil absent' }
