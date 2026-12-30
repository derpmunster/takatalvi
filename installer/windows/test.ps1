# Tests a finished Windows installer with real installs, into stand-in FL Studios: fresh, update, removal, each choice, a file in use.
# For GitHub's machines only: it installs into Program Files and takes things away there again. Adapted from TapparSAW's, MIT licence, see LICENSE.txt.
#
#   test.ps1 -Setup <the installer> -Files <the gathered folder it was made from> [-FLHost <the stand-in FL Studio, tkt_fl_host.exe>] [-Pluginval <exe>]
#
# The last two play and open the plugins that were installed. Exit code = failed checks.
param([Parameter(Mandatory)][string]$Setup, [Parameter(Mandatory)][string]$Files, [string]$FLHost, [string]$Pluginval)
$ErrorActionPreference = 'Stop'
if (!$env:GITHUB_ACTIONS) { throw 'Only for a GitHub machine: this installs and removes things in Program Files.' }
$Setup = (Resolve-Path $Setup).Path; $Files = (Resolve-Path $Files).Path.TrimEnd('\')
$Name = 'Takatalvi'; $FX = 'Takatalvi FX'; $AppId = [regex]::Match((Get-Content "$PSScriptRoot\setup.iss" -Raw), 'AppId=\{\{([0-9A-F-]{36})\}').Groups[1].Value; if (!$AppId) { throw 'setup.iss lacks its AppId' }
$ImageLine = "$env:ProgramFiles\Image-Line"; $App = "$env:ProgramFiles\$Name"; $Vst3 = "$env:CommonProgramFiles\VST3\$Name.vst3"; $Vst3FX = "$env:CommonProgramFiles\VST3\$FX.vst3"
$Start = "$env:ProgramData\Microsoft\Windows\Start Menu\Programs\$Name"; $Desktop = "$env:PUBLIC\Desktop\$Name.lnk"; $Docs = [Environment]::GetFolderPath('MyDocuments')
$Uninstall = 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall'; $Entry = "$Uninstall\{$AppId}_is1"
$Work = Join-Path ([IO.Path]::GetTempPath()) 'installer-test'; $Log = "$Work\setup.log"; New-Item -ItemType Directory -Force $Work | Out-Null
$script:bad = 0; $Clock = [Diagnostics.Stopwatch]::StartNew()

function Check([bool]$good, [string]$what) { if ($good) { "PASS  $what" } else { "FAIL  $what"; $script:bad++ } }
function Say([string]$what) { "`n[{0,4:0} s] {1}" -f $Clock.Elapsed.TotalSeconds, $what }
function Run([string]$exe, [string]$options) { $p = Start-Process $exe $options -PassThru; $null = $p.Handle; if ($p.WaitForExit(180000)) { $p.ExitCode } else { $p.Kill($true); 'no answer in three minutes' } }
function Install([string]$options, [string]$exe = $Setup) { Run $exe "/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOG=`"$Log`" $options" }
function Remove([string]$from = $App) { $c = Run "$from\unins000.exe" '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART'; for ($i = 0; $i -lt 100 -and $c -eq 0 -and (Test-Path "$from\unins000.exe"); $i++) { Start-Sleep -Milliseconds 100 }; $c }
function Place([string]$file, [string]$text = 'not ours') { New-Item -ItemType Directory -Force (Split-Path $file) | Out-Null; [IO.File]::WriteAllText($file, $text) }
function StandIn([string]$dir) { Place "$dir\FL64.exe"; Place "$dir\Plugins\Fruity\Generators\Sytrus\Sytrus_x64.dll" } # as much of an FL Studio as the installer looks at
function Plugin([string]$dir) { "$dir\Plugins\Fruity\Generators\$Name" }
function Effect([string]$dir) { "$dir\Plugins\Fruity\Effects\$FX" }
$script:hashes = @{}
function Hash([string]$file) { [Convert]::ToHexString([Security.Cryptography.SHA256]::HashData([IO.File]::ReadAllBytes($file))) }
function Built([string]$file) { if (!$script:hashes[$file]) { $script:hashes[$file] = Hash $file }; $script:hashes[$file] }

# Every file that must be in place after an install, and the built file it must equal
function Wanted([string[]]$studios, [bool]$withVst3 = $true, [bool]$withApp = $true) {
    $m = @{}
    foreach ($f in Get-ChildItem -LiteralPath $Files -Recurse -File) {
        $r = $f.FullName.Substring($Files.Length + 1)
        if ($r.StartsWith('FL Studio\')) { foreach ($d in $studios) { $m["$d\Plugins\Fruity" + $r.Substring('FL Studio'.Length)] = $f.FullName } }
        elseif ($r -match '^[^\\]+\.vst3\\') { if ($withVst3) { $m["$env:CommonProgramFiles\VST3\$r"] = $f.FullName } }
        elseif ($r.EndsWith('.exe')) { if ($withApp) { $m["$App\$r"] = $f.FullName } }
        else { $m["$App\$r"] = $f.FullName }
    }
    $m
}
function InPlace([string[]]$studios) { # what is in our places now, without the installer's own three files
    foreach ($d in @($App, $Vst3, $Vst3FX) + @($studios | ForEach-Object { Plugin $_; Effect $_ })) { if (Test-Path -LiteralPath $d) { Get-ChildItem -LiteralPath $d -Recurse -File -Force | ForEach-Object FullName } }
}
function Same([string]$what, $wanted, [string[]]$studios, [string[]]$foreign = @()) {
    $have = @(InPlace $studios | Where-Object { $_ -notin "$App\unins000.exe", "$App\unins000.dat", "$App\Installed files.txt" -and $_ -notin $foreign }); $set = [Collections.Generic.HashSet[string]]::new([string[]]$have)
    $missing = @($wanted.Keys | Where-Object { !$set.Contains($_) }); $extra = @($have | Where-Object { !$wanted.ContainsKey($_) }); $differ = @($wanted.Keys | Where-Object { $set.Contains($_) -and (Hash $_) -ne (Built $wanted[$_]) })
    Check ($wanted.Count -gt 0 -and !$missing -and !$extra -and !$differ) "${what}: $($wanted.Count) files in place, byte for byte as built"
    foreach ($k in 'missing', 'extra', 'differ') { $v = Get-Variable $k -ValueOnly; if ($v) { "      $k ($($v.Count)): $($v[0..2] -join ', ')" } }
}
function Mine { # everything of the user's that the synth keeps, and what it holds
    foreach ($d in "$Docs\$Name", "$Docs\$Name backups", "$env:APPDATA\$Name") { if (Test-Path $d) { Get-ChildItem $d -Recurse -File | ForEach-Object { "$($_.FullName) $(Hash $_.FullName)" } } }
    if (Test-Path "HKCU:\Software\$Name") { (Get-Item "HKCU:\Software\$Name").Property | ForEach-Object { "$_ $((Get-ItemProperty "HKCU:\Software\$Name").$_)" } }
}
function Gone([string]$what) { Check (!(Test-Path $App) -and !(Test-Path $Vst3) -and !(Test-Path $Vst3FX) -and !(Test-Path $Start) -and !(Test-Path $Desktop) -and !(Test-Path $Entry)) "${what}: our folders, Start menu entries and the entry in Windows' list of programs are gone" }
function Clear-All { foreach ($d in $ImageLine, $App, $Vst3, $Vst3FX, $Start, "$Work\old", 'C:\Äänet ja Öljy', 'C:\Elsewhere') { if (Test-Path -LiteralPath $d) { Remove-Item -LiteralPath $d -Recurse -Force } }; Remove-Item "$Uninstall\FL Studio 21" -ErrorAction Ignore }

Clear-All; $a = "$ImageLine\FL Studio 2025"; $b = "$ImageLine\FL Studio 2026"; $c = "$ImageLine\FL Studio 2027"
foreach ($f in "$Docs\$Name\Presets\Mine.txt", "$Docs\$Name backups\Mine.txt", "$env:APPDATA\$Name\Mine.txt") { Place $f 'made by the user' }
New-Item "HKCU:\Software\$Name" -Force | Out-Null; Set-ItemProperty "HKCU:\Software\$Name" Mine 'made by the user'; $mine = (Mine) -join "`n"

Say 'A fresh install with two FL Studios'
StandIn $a; StandIn $b; Place "$ImageLine\Downloader\Downloader.exe"
Check ((Install) -eq 0) 'it says it is done'
Same 'both FL Studios, VST3, app and the rest' (Wanted $a, $b) ($a, $b)
Check ((Test-Path "$Start\$Name.lnk") -and !(Test-Path "$Start\$FX.lnk") -and (Test-Path "$Start\$Name guide.lnk") -and !(Test-Path $Desktop)) 'the app and the guide are in the Start menu, and nothing is on the desktop'
$e = Get-ItemProperty $Entry; Check ($e.DisplayName -eq $Name -and (Split-Path $Setup -Leaf) -eq "$Name-$($e.DisplayVersion)-Windows-Setup.exe") "Windows lists it as $($e.DisplayName) $($e.DisplayVersion)"
Check (((Mine) -join "`n") -eq $mine) "the user's own files and settings are as they were"
if ($FLHost) { foreach ($t in @(, @((Plugin $b), $Name, 'generator'))) { New-Item -ItemType Directory -Force "$Work\$($t[2])" | Out-Null; & $FLHost "$($t[0])\$($t[1])_x64.dll" $t[2] "$Work\$($t[2])" | Select-Object -Last 1 | Out-Host; Check ($LASTEXITCODE -eq 0) "the installed FL Studio $($t[2]) opens and plays" } }
if ($Pluginval) { foreach ($v in @($Vst3)) { $code = Run $Pluginval "--strictness-level 5 --validate `"$v`""; Check ($code -eq 0) "the installed $(Split-Path $v -Leaf) opens and plays" } }
$mine = (Mine) -join "`n" # the hosts may have saved something, as a real one does

Say 'Updates'
Place "$App\Renamed since.txt"; Add-Content "$App\Installed files.txt" 'Renamed since.txt'; $own = "$App\My notes.txt"; Place $own; Set-Content "$(Plugin $a)\$((Get-ChildItem (Plugin $a))[0].Name)" 'an older plugin'
Check ((Install) -eq 0) 'an update says it is done'
Same 'after it' (Wanted $a, $b) ($a, $b) $own
Check ((Test-Path $own) -and !(Test-Path "$App\Renamed since.txt")) 'a file that is no longer part of it is gone, and one of the user''s in the same folder is left'

Say 'With other plugins beside it'
$others = "$env:CommonProgramFiles\VST3\Other Synth.vst3", "$b\Plugins\Fruity\Generators\Other Synth\Other_x64.dll", "$b\Plugins\Fruity\Effects\Other FX\Other_x64.dll"; $others | ForEach-Object { Place $_ 'another plugin' }

Say 'Removal, after one FL Studio has been deleted'
$foreign = "$(Plugin $b)\My notes.txt", "$Vst3\My notes.txt", $own; $foreign[0..1] | ForEach-Object { Place $_ }; Remove-Item $a -Recurse -Force
Check ((Remove) -eq 0) 'it says it is done'
$left = @(InPlace $a, $b); Check (($left.Count -eq 3) -and !($foreign | Where-Object { $_ -notin $left })) "nothing of ours is left, and the three files that are not ours are: $($left.Count)"
Check (!(Test-Path $Start) -and !(Test-Path $Entry) -and (Test-Path "$b\Plugins\Fruity\Generators\Sytrus\Sytrus_x64.dll")) 'the Start menu entries and the entry in Windows'' list are gone, and FL Studio''s own files are not'
Check (((Mine) -join "`n") -eq $mine) "the user's own files and settings are as they were"
Check (!($others | Where-Object { !(Test-Path $_) -or (Get-Content $_) -ne 'another plugin' })) 'the other plugins are untouched'
Remove-Item -LiteralPath $others[0]; Remove-Item -LiteralPath $foreign

Say 'No FL Studio'
Clear-All; Check ((Install) -eq 0) 'it says it is done'; Same 'all but the FL Studio plugin' (Wanted @()) @(); $null = Remove; Gone 'removed'

Say 'Each choice left out'
StandIn $b
foreach ($t in @(@('vst3,app', @(), $true, $true), @('fl,app', @($b), $false, $true), @('fl,vst3', @($b), $true, $false))) {
    Check ((Install "/COMPONENTS=`"$($t[0])`" /TASKS=`"desktopicon`"") -eq 0) "only $($t[0])"; Same 'just that' (Wanted $t[1] $t[2] $t[3]) $b; Check ((Test-Path $Desktop) -eq $t[3] -and (Test-Path "$Start\$Name.lnk") -eq $t[3]) "with $(if ($t[3]) { 'the shortcut asked for' } else { 'no shortcut to an app that is not there' })"; $null = Remove; Gone 'removed' }

Say 'It remembers the choices'
StandIn $a; $null = Install "/FL=`"$b`" /COMPONENTS=`"fl,app`""; Same 'one FL Studio of two, no VST3' (Wanted $b $false) ($a, $b); $null = Install; Same 'the same again without being told' (Wanted $b $false) ($a, $b)
StandIn $c; $null = Install; Same 'and a new FL Studio gets the plugin' (Wanted ($b, $c) $false) ($a, $b, $c); $null = Remove; Gone 'removed'; Check (!(InPlace $a, $b, $c)) 'from every FL Studio'

Say 'FL Studio in other places'
Clear-All; $far = 'C:\Äänet ja Öljy\FL Studio 2026'; StandIn $far; StandIn $b
Check ((Install '/FL="C:\Windows"') -eq 7) 'a folder without FL Studio is refused'; Check ((Get-Content $Log -Raw) -match 'There is no FL Studio in C:\\Windows' -and !(Test-Path $App) -and !(InPlace $b)) 'the log says why, and nothing was installed'
Check ((Install "/FL=`"$far`"") -eq 0) 'a folder with spaces, Ä and Ö is taken'; Same 'just there' (Wanted $far) ($far, $b); $null = Install; Same 'and again in an update' (Wanted $far) ($far, $b); $null = Remove; Gone 'removed'; Check (!(InPlace $far, $b)) 'also from there'
$d = 'C:\Elsewhere\FL Studio 21'; StandIn $d; New-Item "$Uninstall\FL Studio 21" -Force | Out-Null; Set-ItemProperty "$Uninstall\FL Studio 21" UninstallString "`"$d\uninstall.exe`""; $null = Install; Same 'one that only Windows'' list of programs knows of is found' (Wanted $b, $d) ($b, $d, $far); $null = Remove

Say 'A plugin that is in use'
Clear-All; StandIn $b; $null = Install; $dll = (Get-ChildItem (Plugin $b))[0].FullName
$state = { (InPlace $b | ForEach-Object { "$_ $((Get-Item -LiteralPath $_).LastWriteTimeUtc.Ticks) $(Hash $_)" }) -join "`n" }; $before = & $state
$user = Start-Process powershell "-NoProfile -Command `"Add-Type -Name N -Namespace N -MemberDefinition '[DllImport(\`"kernel32\`", CharSet = CharSet.Unicode)] public static extern IntPtr LoadLibrary(string f);'; if ([N.N]::LoadLibrary('$dll') -ne 0) { Set-Content '$Work\loaded' yes }; Start-Sleep 90`"" -PassThru -WindowStyle Hidden; for ($i = 0; $i -lt 100 -and !(Test-Path "$Work\loaded"); $i++) { Start-Sleep -Milliseconds 200 }
Check (Test-Path "$Work\loaded") 'another program has loaded it'
Check ((Install) -eq 7) 'the installer stops with its own exit code'; $said = [regex]::Match((Get-Content $Log -Raw), '\S+ \S+ +(.* is using .*)').Groups[1].Value; Check ($said -match 'PowerShell.* is using') "and says who: $said"
Check ((& $state) -eq $before) 'nothing was changed'
Check ((Remove) -ne 0) 'the uninstaller stops too'; Check ((& $state) -eq $before -and (Test-Path $Entry)) 'nothing was removed'
Check (!$user.HasExited) 'and the program still runs'; $user.Kill(); $user.WaitForExit(); Remove-Item "$Work\loaded"
$held = [IO.File]::Open("$App\$Name guide.html", 'Open', 'Read', 'Read'); Check ((Install) -eq 7 -and (& $state) -eq $before) 'the same with the guide open in a reader that holds on to it'; $held.Dispose()
Check ((Install) -eq 0) 'with both closed it installs'; $null = Remove; Gone 'removed'

Say 'Over a test build that was copied in by hand, with the effects version that builds up to 6 had'
Clear-All; StandIn $a; Copy-Item "$Files\FL Studio\*" "$a\Plugins\Fruity" -Recurse -Force; New-Item -ItemType Directory -Force (Split-Path $Vst3) | Out-Null; Copy-Item "$Files\$Name.vst3\Contents\x86_64-win\$Name.vst3" $Vst3; $old = "$Vst3FX\Contents\x86_64-win\$FX.vst3", "$(Effect $a)\$($FX)_x64.dll"; $old | ForEach-Object { Place $_ 'build 6' }; Add-Content "$(Plugin $a)\$($Name)_x64.dll" 'older'
Check ((Install) -eq 0) 'it says it is done'; Same 'the new files and none of the old' (Wanted $a) $a $old; $null = Remove; Check (!($old | Where-Object { !(Test-Path -LiteralPath $_) -or (Get-Content -LiteralPath $_) -ne 'build 6' })) 'the effects version is left as it was'; Remove-Item -LiteralPath $Vst3FX, (Effect $a) -Recurse -Force; Gone 'removed'; Check (!(Test-Path (Plugin $a))) 'with the folder that was made by hand'
Check (((Mine) -join "`n") -eq $mine) "after all of it the user's own files and settings are as they were"
Clear-All; Say "$($script:bad) failed"; exit $script:bad
