# Installs the built plugins into a D2R folder (a test slot or a frozen install copy), and optionally a modkit
# project's data into its mods folder. The game must be closed.
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -Game <slot or D2R copy>
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -Game <slot> -Data tests\game\fixtures\split-throw
#   powershell -ExecutionPolicy Bypass -File tools\install.ps1 -Game <slot> -Data . [-DryRun]
#
# Which folders are test slots comes from the toolkit's testing config (MODKIT_TESTING_CONFIG), never from the path, so a
# slot may live anywhere (#2523). The toolkit's testing\install_target.py decides before anything is written: a slot needs its lock held
# by MODKIT_RUN; the config's install_dir (the source game), a slot of another config and a backup inside -Game are
# refused. Any other D2R folder is a manual development install. -DryRun prints what would be copied and moved and stops.
#
# Plugins are mod-scoped (#1180): <Game>\mods\<mod>\d2rloader\plugins\. -Data runs `modkit build` and `modkit install` and then
# puts back each modinfo.json savepath, because modkit install resets it (a slot would otherwise play other saves).
# A test slot of the testing config installs through the toolkit's testing\slot_install.py instead (modkit install
# refuses slots): set MODKIT_TESTING_CONFIG, and MODKIT_RUN to the slot lock's owner.
# modkit install writes only the out\data files that differ from the slot's, and touches nothing
# outside <Game>\mods\<mod>, so swapping a slot between builds takes seconds.
# -Data always validates: modkit build exits non-zero on a validation error or a validator crash, and the install stops before writing to -Game (#171).
param(
    [Parameter(Mandatory)] [string]$Game,
    [string]$Data = "",
    [string]$Toolkit = "",  # d2rAI-toolkit checkout (default: the toolkit's finder: D2R_TOOLKIT, else a walk up, so worktrees find it)
    [switch]$NoCartographer,  # no-op since Cartographer's retirement (#2367); kept so older lane briefs still run
    [switch]$NoValidate,  # no-op since #171 (validation is mandatory); kept so older lane briefs still run
    [switch]$KeepExtras,  # keep third-party plugins in <Game>\d2rloader\plugins on a slot (a manual install always keeps them)
    [string]$BackupDir = "",  # where moved plugins go (default: MODKIT_BACKUPS, else <testing config folder>\backups, else ~\.d2r-modkit\backups)
    [string]$LootFilterBundle = "",  # replace only the installed Pyre-compatible DLL from a local test bundle
    [switch]$DryRun  # print what would be installed and moved; write nothing
)
$ErrorActionPreference = 'Stop'
if (-not $Toolkit) {
    # The finder lives in the toolkit: D2R_TOOLKIT, else the first d2rAI-toolkit up the tree, gives its script; it then decides
    # (and warns when toolkit.version differs from the toolkit's HEAD).
    $boot = if ($env:D2R_TOOLKIT) { $env:D2R_TOOLKIT } else {
        $dir = Split-Path $PSScriptRoot -Parent
        while ($dir -and -not (Test-Path (Join-Path $dir "d2rAI-toolkit\tools\ToolkitPath.ps1"))) { $dir = Split-Path $dir -Parent }
        if ($dir) { Join-Path $dir "d2rAI-toolkit" }
    }
    if (-not $boot) { throw "d2rAI-toolkit not found beside any parent folder: set D2R_TOOLKIT or pass -Toolkit" }
    . (Join-Path $boot "tools\ToolkitPath.ps1")
    $Toolkit = Find-D2rToolkit -From $PSScriptRoot
}
$Game = (Resolve-Path $Game).Path.TrimEnd('\')
if (-not (Test-Path (Join-Path $Game "D2R.exe"))) { throw "$Game is not a D2R folder" }
# A test slot belongs to one run: refuse before writing anything unless MODKIT_RUN holds its lock (#1241, #2523)
$gate = @(py -3 (Join-Path $Toolkit "testing\install_target.py") --game $Game "--backup-dir=$BackupDir")
if ($LASTEXITCODE -ne 0) { throw (($gate -join "`n") + "`nnothing written") }
$slot = ($gate | Where-Object { $_ -like 'slot=*' }) -replace '^slot=', ''
$backup = ($gate | Where-Object { $_ -like 'backup=*' }) -replace '^backup=', ''
$config = ($gate | Where-Object { $_ -like 'config=*' }) -replace '^config=', ''
Write-Output $(if ($slot) { "test slot $slot of $config, locked by $env:MODKIT_RUN" } else { "manual development install (not a test slot)" })
if (Get-Process D2R, D2RLoader -ErrorAction SilentlyContinue | Where-Object { $_.Path -and $_.Path.StartsWith($Game, 'OrdinalIgnoreCase') }) {
    throw "the game is running from ${Game}: close it first"
}

# Our plugins are mod-scoped (#1180): <Game>\mods\<mod>\d2rloader\plugins, beside the companions. File-name order
# runs core-rules before Cast Triggers (d2rl-ruffneckk-cast-triggers.dll) with no load_order.
$repoMod = (Get-Content (Join-Path $PSScriptRoot "..\mod.json") -Raw | ConvertFrom-Json).name
$plugins = Join-Path $Game "mods\$repoMod\d2rloader\plugins"
# A compatible local build keeps the existing DLL name, settings namespace, sounds and tables.
# Run separately from the data overlay so it cannot rewrite a profile or its selection.
if ($LootFilterBundle) {
    if ($Data) { throw "Install data first. Run -LootFilterBundle on its own." }
    $leaf = "pyre-lootfilter.dll"
    $target = Join-Path $plugins $leaf
    $globalPlugins = Join-Path $Game "d2rloader\plugins"
    foreach ($other in @((Join-Path $globalPlugins $leaf), (Join-Path $globalPlugins "loot-filter.dll"),
                          (Join-Path $plugins "loot-filter.dll"))) {
        if (Test-Path -LiteralPath $other) { throw "Conflicting loot filter at $other" }
    }
    if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { throw "Missing installed companion: $target" }
    $source = Join-Path $LootFilterBundle $leaf
    $digest = (Get-Content -LiteralPath "$source.sha256" -Raw).Trim()
    if ($digest -notmatch '^[0-9a-f]{64}$' -or (Get-FileHash -LiteralPath $source).Hash -ne $digest) {
        throw "Loot filter bundle checksum mismatch"
    }
    if ((Get-FileHash -LiteralPath $target).Hash -eq $digest) { Write-Output "Loot filter is current"; return }
    if ($DryRun) { Write-Output "would replace $target with verified $digest"; return }
    $id = [guid]::NewGuid().ToString('N')
    $temp = "$target.$id.new"
    $savedDll = Join-Path $backup "pyre-lootfilter-$id.dll"
    New-Item -ItemType Directory -Force $backup | Out-Null
    try {
        [IO.File]::Copy((Resolve-Path -LiteralPath $source).Path, $temp)
        if ((Get-FileHash -LiteralPath $temp).Hash -ne $digest) { throw "Staged filter checksum mismatch" }
        # Replace requires a same-volume backup. Copy first so a failed backup leaves the game untouched.
        [IO.File]::Copy($target, $savedDll)
        [IO.File]::Replace($temp, $target, [System.Management.Automation.Language.NullString]::Value)
    } finally {
        if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force }
    }
    Write-Output "Loot filter installed $digest"
    Write-Output "previous=$savedDll"
    return
}
$hudMpq = Join-Path $plugins "d2rl-buffhud.mpq"
$installHud = ($Data -and (Test-Path (Join-Path $Data "companions\manifest.json"))) -or
    ((Test-Path $hudMpq -PathType Leaf) -and
     (Get-FileHash -LiteralPath $hudMpq -Algorithm SHA256).Hash -eq "b2fcaebfc0840e421bc9901d10442ed2eea2e1ca817eae912b7707a0f9037950")
if (-not $installHud) { Write-Warning "Buff HUD skipped. Use -Data . to install the pinned companion MPQ." }
$dlls = foreach ($name in @("core-rules", "core-events", "core-ui", "aa-settings-host", "d2rl-buffhud")) {
    if ($name -eq "d2rl-buffhud" -and -not $installHud) { continue }
    $dll = Join-Path $PSScriptRoot "..\plugin\build\Release\$name.dll"
    if (-not (Test-Path $dll) -and -not $DryRun) { throw "$dll missing: run plugin\build.ps1 first" }
    $dll
}
# The game-wide folder: our old copies there (core-*, aa-settings-host, cartographer, the removed Charm Inventory, and the
# companions pre-#1180 installs put game-wide; names from this repo's companions/manifest.json) would load a second
# copy, so they always go; other strays (third-party plugins) would make the test run on an unclean install unless
# -KeepExtras; a manual development install keeps them (unrelated plugins stay). The removed Charm Inventory and the retired
# Cartographer (#2367: it would hook the native maps' sites) also go from the mod folder. Move, never delete.
$keepOthers = $KeepExtras -or -not $slot
$gamePlugins = Join-Path $Game "d2rloader\plugins"
$harness = @("test-harness.dll", "d2r-testharness-console.txt")  # the toolkit's test harness stays game-wide
function Get-CompanionTargets($manifest) {
    $manifest.companions | ForEach-Object { $_.files.PSObject.Properties.Value }
    $manifest.project_files.PSObject.Properties.Value
}
$repoManifest = Get-Content (Join-Path $PSScriptRoot "..\companions\manifest.json") -Raw | ConvertFrom-Json
$companionDlls = @(Get-CompanionTargets $repoManifest | Where-Object { $_ -like "d2rloader/plugins/*.dll" } | ForEach-Object { Split-Path $_ -Leaf })
# Both names export the same plugin ID. Never relocate a standalone installation
# shared by other mods, even on a slot that would normally move game-wide extras.
foreach ($name in @("death-recap.dll", "zz-death-recap.dll")) {
    $copy = Join-Path $gamePlugins $name
    if (Test-Path -LiteralPath $copy) {
        throw "Death Recap conflict: move $copy outside the game-wide plugins folder before installing. Keep your config and bindings."
    }
}
$upstreamRecap = Join-Path $plugins "death-recap.dll"
$installRecap = $false
$filterTarget = $null
# Refuse before overlay, including -KeepExtras. Never move a player's standalone filter or settings.
if ($Data -and (Test-Path (Join-Path $Data "companions\manifest.json"))) {
    $manifest = Get-Content (Join-Path $Data "companions\manifest.json") -Raw | ConvertFrom-Json
    $targets = @(Get-CompanionTargets $manifest)
    $filterTarget = "d2rloader/plugins/pyre-lootfilter.dll"
    $filterSource = "companions/pyre-lootfilter.dll"
    $filterPath = Join-Path $Data $filterSource
    if ($manifest.project_files.$filterSource -ne $filterTarget -or
        @($targets | Where-Object { $_ -eq $filterTarget }).Count -ne 1 -or
        !(Test-Path -LiteralPath $filterPath -PathType Leaf) -or
        (Get-FileHash -LiteralPath $filterPath).Hash -ne $manifest.loot_filter_sha256) {
        throw "Expected one verified project loot filter. Check the manifest and DLL."
    }
    $installRecap = $targets -contains "d2rloader/plugins/zz-death-recap.dll"
    if ($installRecap -and $targets -contains "d2rloader/plugins/death-recap.dll") {
        throw "Death Recap conflict: keep only zz-death-recap.dll in the companion manifest."
    }
    foreach ($pair in @("pyre-lootfilter.dll", "loot-filter.dll")) {
        if ($targets -notcontains "d2rloader/plugins/$pair") { continue }
        $other = if ($pair -eq "loot-filter.dll") { "pyre-lootfilter.dll" } else { "loot-filter.dll" }
        if ($targets -contains "d2rloader/plugins/$other" -or (Test-Path (Join-Path $plugins $other)) -or
            (Test-Path (Join-Path $gamePlugins $other)) -or (Test-Path (Join-Path $gamePlugins $pair))) {
            throw "Cannot install $pair alongside another loot filter. Keep only one loot filter active."
        }
    }
}
# Only a full install without -KeepExtras backs up the old mod DLL.
if ((Test-Path -LiteralPath $upstreamRecap) -and ($KeepExtras -or -not $installRecap)) {
    throw "Death Recap conflict: move $upstreamRecap outside the mod plugins folder or run the full -Data install without -KeepExtras. Keep death-recap.toml."
}
$isOurs = { param($n) $n -like "core-*.dll" -or $n -in @("aa-settings-host.dll", "pd2r-buffhud.dll", "pd2r-buffhud.mpq", "d2rl-buffhud.dll", "d2rl-buffhud.mpq") -or $companionDlls -contains $n -or $n -eq "cartographer.dll" -or $n -like "d2rl-charm-inv.*" }
$moved = @(Get-ChildItem $gamePlugins -Force -ErrorAction SilentlyContinue | Where-Object {
    $harness -notcontains $_.Name -and ((& $isOurs $_.Name) -or -not $keepOthers) })
$moved += @(Get-ChildItem $plugins -Force -ErrorAction SilentlyContinue | Where-Object {
    $_.Name -like "d2rl-charm-inv.*" -or $_.Name -eq "cartographer.dll" -or
    ($installHud -and $_.Name -in @("pd2r-buffhud.dll", "pd2r-buffhud.mpq")) })
if ($DryRun) {
    foreach ($dll in $dlls) { Write-Output "would install $(Split-Path $dll -Leaf) -> $plugins$(if (-not (Test-Path $dll)) { ' (missing: run plugin\build.ps1 first)' })" }
    foreach ($f in $moved) { Write-Output "would move $($f.FullName) -> $backup" }
    if ($Data) { Write-Output "would build $Data and install it $(if ($slot) { "with testing\slot_install.py --slot $slot (the slot's own savepath)" } else { 'with modkit install (savepath kept)' })" }
    Write-Output "dry run: nothing written"
    return
}
if ($Data) {
    $Data = (Resolve-Path $Data).Path
    # files/data holds the committed tables (ADR 0007); a leftover generated/data would be copied over them by modkit build.
    if ((Test-Path (Join-Path $Data "files\data\global\excel\levels.txt")) -and (Test-Path (Join-Path $Data "generated\data"))) {
        throw "$Data\generated\data would override the committed tables in files\data: delete generated\ (only tools/pd2_import.py writes it)"
    }
    # Build and validate (out\ only) before anything in $Game changes: a validation error or a validator crash
    # leaves the install as it was (#171). The toolkit folder makes `py -3 -m modkit` resolve.
    Push-Location $Toolkit
    try {
        # files\data's older 2.5D image copies would reach out\ through the build: clear only them here (a MOD_DATA that
        # cannot exist, so nothing in $Game changes); the game's image folders are unlinked after validation, below.
        $maps25d = Join-Path $Data "tools\pd2_25d_install.py"
        if (Test-Path $maps25d) {
            py -3 $maps25d --unlink (Join-Path ([IO.Path]::GetTempPath()) "pd2r-no-mod-$([guid]::NewGuid())") --data $Data
            if ($LASTEXITCODE -ne 0) { throw "pd2_25d_install --unlink (files\data) failed ($LASTEXITCODE)" }
        }
        if ($NoValidate) { Write-Warning "-NoValidate is ignored: the build always validates (#171)" }
        py -3 -m modkit build $Data
        if ($LASTEXITCODE -ne 0) { throw "modkit build or validation failed ($LASTEXITCODE): see $Data\out\validation.md" }
        # Classic and LoD read excel/base/: give them our tables too (#1853)
        py -3 (Join-Path $PSScriptRoot "mirror_base_bank.py") --root $Data
        if ($LASTEXITCODE -ne 0) { throw "mirror_base_bank failed ($LASTEXITCODE)" }
    } finally { Pop-Location }
}
New-Item -ItemType Directory -Force $plugins | Out-Null
if ($moved) {
    New-Item -ItemType Directory -Force $backup | Out-Null
    foreach ($f in $moved) {
        $dest = Join-Path $backup $f.Name
        if (Test-Path $dest) { $dest = Join-Path $backup "$($f.BaseName)-$(Get-Date -Format HHmmss)$($f.Extension)" }
        Move-Item -LiteralPath $f.FullName $dest
        Write-Output "moved $(if (& $isOurs $f.Name) { 'old' } else { 'stray' }) $($f.Name) -> $dest"
    }
}

$companionsInstalled = $false
if ($Data) {
    $mod = (Get-Content (Join-Path $Data "mod.json") -Raw | ConvertFrom-Json).name
    $root = Join-Path $Game "mods\$mod"
    $modinfos = @((Join-Path $root "modinfo.json"), (Join-Path $root "$mod.mpq\modinfo.json"))
    # Both toolkit overlays copy shipped defaults over the player's choices.
    $playerFiles = @{}
    if ($filterTarget) {
        $configDir = Join-Path $root "d2rloader/config"
        $settings = Join-Path $configDir "pyre-lootfilter.toml"
        if (Test-Path -LiteralPath $settings -PathType Leaf) { $playerFiles[$settings] = [IO.File]::ReadAllBytes($settings) }
        Get-ChildItem (Join-Path $configDir "filter") -File -Filter *.json -ErrorAction SilentlyContinue | ForEach-Object {
            if (!(Test-Path -LiteralPath (Join-Path $Data "companions/config/filter/$($_.Name)"))) {
                $playerFiles[$_.FullName] = [IO.File]::ReadAllBytes($_.FullName)
            }
        }
    }
    $saved = @{}
    foreach ($f in $modinfos) { if (Test-Path $f) { $saved[$f] = (Get-Content $f -Raw | ConvertFrom-Json).savepath } }
    # Fetch the companions before modkit install: a network failure must not leave the savepath reset by modkit install (#1188).
    $companions = (Test-Path (Join-Path $Data "companions\manifest.json"))
    Push-Location $Toolkit
    try {
        # modkit install refuses a test slot of the testing config (MODKIT_TESTING_CONFIG), so a slot ($slot, from the gate)
        # goes through the toolkit's slot_install.py, which sets the slot's own savepath and needs the lock held by MODKIT_RUN (#602).
        if ($companions) {
            Push-Location $Data
            try {
                py -3 (Join-Path $Toolkit "release\companions.py") fetch
                if ($LASTEXITCODE -ne 0) { throw "companions fetch failed ($LASTEXITCODE)" }
            } finally { Pop-Location }
        }
        # The 2.5D maps' models and textures are built from this D2R's own files, not kept in git (#2418), once per
        # build key into the shared cache; the mod's image folders are junctions to it (#2489). Modkit's sync walks into
        # a junction and would delete the shared images through it, so they go first and come back after the install.
        $maps25d = Join-Path $Data "tools\pd2_25d_install.py"
        $modData = Join-Path $root "$mod.mpq\data"
        if (Test-Path $maps25d) {
            py -3 $maps25d --unlink $modData --data $Data
            if ($LASTEXITCODE -ne 0) { throw "pd2_25d_install --unlink failed ($LASTEXITCODE)" }
        }
        if ($slot) {
            if (-not $env:MODKIT_RUN) { throw "$Game is test slot ${slot}: set MODKIT_RUN to the owner of its lock (testing\game_slots.py lock $slot <owner>)" }
            py -3 testing\slot_install.py --slot $slot $Data
            if ($LASTEXITCODE -ne 0) { throw "slot_install failed ($LASTEXITCODE)" }
            $saved = @{}  # slot_install wrote the slot's savepath
            # modkit install is skipped for a slot, so lay the companions into the slot's mod folder ourselves
            if ($companions) {
                Push-Location $Data
                try {
                    py -3 -c "import sys; sys.path.insert(0, sys.argv[1]); from pathlib import Path; from release.companions import overlay; overlay(Path('.'), Path(sys.argv[2]), prune=True)" $Toolkit $root
                    if ($LASTEXITCODE -ne 0) { throw "companions overlay failed ($LASTEXITCODE)" }
                    $companionsInstalled = $true
                } finally { Pop-Location }
            }
        } elseif ($companions) {
            # The companion plugins are mandatory to play (#1188). companions.py install runs modkit install itself,
            # so it is the one base install (#2617).
            Push-Location $Data
            try {
                py -3 (Join-Path $Toolkit "release\companions.py") install --game $Game
                if ($LASTEXITCODE -ne 0) { throw "companions install failed ($LASTEXITCODE)" }
                $companionsInstalled = $true
            } finally { Pop-Location }
        } else {
            py -3 -m modkit --game $Game install $Data
            if ($LASTEXITCODE -ne 0) { throw "modkit install failed ($LASTEXITCODE)" }
        }
        if ($companionsInstalled -and (Get-FileHash -LiteralPath (Join-Path $root $filterTarget)).Hash -ne $manifest.loot_filter_sha256) {
            throw "Installed loot filter checksum mismatch"
        }
        # The Cosmetics tab's art is derived from Blizzard art and not in git: the release package carries it, and a dev
        # install without it renders it once (tools\cosmetics_art.py, cached). Without it the plugin keeps the tab off.
        if (-not (Test-Path (Join-Path $modData "hd\global\ui\panel\pd2r\cosmetics_backdrop.sprite"))) {
            py -3 (Join-Path $Data "tools\cosmetics_art.py") --game $Game --out $modData --toolkit $Toolkit
            if ($LASTEXITCODE -ne 0) { Write-Warning "cosmetics_art failed ($LASTEXITCODE): the Cosmetics tab stays off" }
        }
        if (Test-Path $maps25d) {
            # Link maps that are already built; building them is pd2_25d_install.py's job (#3054)
            py -3 (Join-Path $Data "tools\link_maps.py") $modData
            if ($LASTEXITCODE -eq 2) {   # a first install on this machine: build them once
                py -3 $maps25d --game $Game --data $Data --toolkit $Toolkit --link $modData
            }
            if ($LASTEXITCODE -ne 0) { throw "2.5D maps failed ($LASTEXITCODE)" }
            # Under 150 GB free, prune the 2.5D cache in the background (#3032); its failure never fails the install
            py -3 (Join-Path $Data "tools\prune_25d_cache.py") --auto --game $Game --toolkit $Toolkit
        }
    } finally {
        Pop-Location
        # Put the savepaths back even when a later step failed: modkit install already reset them (#2617)
        foreach ($f in $saved.Keys) {
            if (-not (Test-Path $f)) { continue }
            $info = Get-Content $f -Raw | ConvertFrom-Json
            $info.savepath = $saved[$f]
            [IO.File]::WriteAllText($f, ($info | ConvertTo-Json))  # UTF-8 without a BOM, as modkit writes it
            Write-Output "savepath kept: $($saved[$f]) in $f"
        }
        foreach ($path in $playerFiles.Keys) {
            [IO.File]::WriteAllBytes($path, $playerFiles[$path])
        }
    }
}

# A previous companions-installed.json can still own d2rl-buffhud.dll. Let both
# install paths prune that record before publishing our replacement (#2138).
if ($installHud -and -not $companionsInstalled) {
    $notices = Join-Path $Game "mods\$repoMod\licenses\pd2r-buffhud"
    New-Item -ItemType Directory -Force $notices | Out-Null
    Copy-Item (Join-Path $PSScriptRoot "..\plugin\buffhud\licenses\*.txt") $notices -Force
}
foreach ($dll in $dlls) {
    Copy-Item $dll $plugins -Force
    Write-Output "installed $(Split-Path $dll -Leaf) -> $plugins"
}

if ($companionsInstalled -and -not $KeepExtras) {
    # Companions the manifest dropped but the toolkit's recorded-file prune never knew (#1920): every unlisted DLL that is
    # not ours, with its config, goes to the backup through the toolkit's move_retired (#2875), never deleted. A dropped
    # companion's config is named after its plugin id, not its DLL, and the prune may delete the DLL first, so those
    # configs are listed by the DLL that wrote them (#2687). Add a row when a companion is dropped or replaced.
    $retiredConfigs = @{ "Item Roll Ranges.dll" = "item-roll-ranges.toml"; "d2rl-celestialrayone-left-click-auras.dll" = "celestialrayone.left-click-auras.toml" }
    $m = Get-Content (Join-Path $Data "companions\manifest.json") -Raw | ConvertFrom-Json
    $listed = @($m.companions | ForEach-Object { $_.files.PSObject.Properties.Value }) + @($m.project_files.PSObject.Properties.Value) |
        Where-Object { $_ } | ForEach-Object { Split-Path $_ -Leaf }
    $stray = @(Get-ChildItem $plugins -Filter *.dll -File -Force -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -notlike "core-*" -and $_.Name -notin @("aa-settings-host.dll", "d2rl-buffhud.dll") -and $listed -notcontains $_.Name })
    $rels = @($stray | ForEach-Object { "d2rloader/plugins/$($_.Name)"; "d2rloader/config/$($_.BaseName -replace '^d2rl-', '').toml" })
    $rels += @($retiredConfigs.Keys | Where-Object { $listed -notcontains $_ } | ForEach-Object { "d2rloader/config/$($retiredConfigs[$_])" })
    # Never moved (-ne ignores case): the retained Bind And Summon still reads the original BindAndSummon.dll's settings.
    $rels = @($rels | Where-Object { $_ -ne "d2rloader/config/bindandsummon.toml" })
    # Both DLL names use death-recap.toml. The new companion still reads the player's settings.
    if ($installRecap) { $rels = @($rels | Where-Object { $_ -ne "d2rloader/config/death-recap.toml" }) }
    if ($rels) {
        py -3 -c "import sys; sys.path.insert(0, sys.argv[1]); from pathlib import Path; from release.companions import move_retired; [print('moved unlisted companion ' + m) for m in move_retired(Path(sys.argv[2]), sys.argv[4:], set(), Path(sys.argv[3]))]" $Toolkit (Split-Path (Split-Path $plugins -Parent) -Parent) $backup @rels
        if ($LASTEXITCODE -ne 0) { throw "moving unlisted companions failed ($LASTEXITCODE)" }
    }
}
if (-not $companionsInstalled) { Write-Warning "companions were not installed or updated: pass -Data <project with companions/manifest.json>" }
