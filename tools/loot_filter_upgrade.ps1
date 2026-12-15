# Run only after install_target.py has admitted a closed install and an external backup folder.
function Assert-LootFilterFolders([string]$GameRoot, [string]$ModRoot) {
    foreach ($leaf in "loot-filter.dll", "pyre-lootfilter.dll", "unhoarder.dll") {
        if (Test-Path -LiteralPath (Join-Path $GameRoot "d2rloader/plugins/$leaf")) {
            throw "Cannot install loot-filter.dll with a game-wide $leaf. Move it outside the game first."
        }
    }
    $plugins = Join-Path $ModRoot "d2rloader/plugins"
    if ((Test-Path -LiteralPath (Join-Path $plugins "unhoarder.dll")) -or
        ((Test-Path -LiteralPath (Join-Path $plugins "pyre-lootfilter.dll")) -and
         (Test-Path -LiteralPath (Join-Path $plugins "loot-filter.dll")))) {
        throw "Cannot install loot-filter.dll with conflicting mod filters. Resolve the duplicate first."
    }
}

function Invoke-LootFilterOverlay([string]$ModRoot, [string]$BackupRoot, [string]$Digest, [scriptblock]$Overlay) {
    $base = Join-Path $ModRoot "d2rloader"
    $config = Join-Path $base "config"
    $current = Join-Path $base "plugins/loot-filter.dll"
    $legacy = Join-Path $base "plugins/pyre-lootfilter.dll"
    $oldConfig = Join-Path $config "pyre-lootfilter.toml"
    $newConfig = Join-Path $config "loot-filter.toml"
    $savedFiles = @{}
    foreach ($path in $oldConfig, $newConfig, (Join-Path $config "filter.json")) {
        if (Test-Path -LiteralPath $path -PathType Leaf) { $savedFiles[$path] = [IO.File]::ReadAllBytes($path) }
    }
    # Shipped names can contain player edits too. Existing files win, missing presets are seeded.
    Get-ChildItem -LiteralPath (Join-Path $config "filter") -File -Filter *.json -Force -ErrorAction SilentlyContinue |
        ForEach-Object { $savedFiles[$_.FullName] = [IO.File]::ReadAllBytes($_.FullName) }
    $migrated = $null
    if (!$savedFiles.ContainsKey($newConfig) -and $savedFiles.ContainsKey($oldConfig)) {
        $utf8 = [Text.UTF8Encoding]::new($false, $true)
        $text = $utf8.GetString($savedFiles[$oldConfig])
        $section = [regex]'(?m)^(\uFEFF?[ \t]*)\[pyre-lootfilter\](?=[ \t]*(?:#.*)?\r?$)'
        if ($section.Matches($text).Count -ne 1) { throw "Cannot migrate the old loot filter section safely." }
        $migrated = $utf8.GetBytes($section.Replace($text, '$1[loot-filter]'))
    }
    $previous = if (Test-Path -LiteralPath $legacy -PathType Leaf) { $legacy }
                elseif (Test-Path -LiteralPath $current -PathType Leaf) { $current }
    $archive = Join-Path $BackupRoot ("loot-filter-" + [guid]::NewGuid().ToString("N"))
    if ($previous -or $savedFiles.Count) {
        New-Item -ItemType Directory -Path $archive -Force | Out-Null
        foreach ($path in $savedFiles.Keys) {
            $copy = Join-Path $archive $path.Substring($base.Length + 1)
            New-Item -ItemType Directory -Force (Split-Path $copy) | Out-Null
            [IO.File]::WriteAllBytes($copy, $savedFiles[$path])
        }
        Write-Output "Loot filter backup: $archive"
    }
    # Retire before recorded-file pruning. No plugin backup may be visible to the loader.
    if ($previous) {
        $savedDll = Join-Path $archive (Split-Path $previous -Leaf)
        Copy-Item -LiteralPath $previous -Destination $savedDll
        if ((Get-FileHash -LiteralPath $previous).Hash -ne (Get-FileHash -LiteralPath $savedDll).Hash) {
            throw "Loot filter backup verification failed"
        }
        Remove-Item -LiteralPath $previous
    }
    try {
        & $Overlay
        if (!(Test-Path -LiteralPath $current -PathType Leaf) -or (Get-FileHash -LiteralPath $current).Hash -ne $Digest -or
            (Test-Path -LiteralPath $legacy)) { throw "Installed loot filter checksum or identity mismatch" }
        if ($migrated) { [IO.File]::WriteAllBytes($newConfig, $migrated) }
    } catch {
        if (Test-Path -LiteralPath $current -PathType Leaf) {
            New-Item -ItemType Directory -Path $archive -Force | Out-Null
            Move-Item -LiteralPath $current -Destination (Join-Path $archive "failed.dll")
        }
        if ($previous) { Copy-Item -LiteralPath $savedDll -Destination $previous }
        if (!$savedFiles.ContainsKey($newConfig) -and (Test-Path -LiteralPath $newConfig -PathType Leaf)) {
            New-Item -ItemType Directory -Path $archive -Force | Out-Null
            Move-Item -LiteralPath $newConfig -Destination (Join-Path $archive "failed.toml")
        }
        throw
    } finally {
        foreach ($path in $savedFiles.Keys) { [IO.File]::WriteAllBytes($path, $savedFiles[$path]) }
    }
}
