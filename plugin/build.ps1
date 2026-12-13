# Builds every plugin (Visual Studio generator, x64, Release) into plugin\build\Release\ with the toolkit's template
# build script (plugin-template\build.ps1) over this folder's CMakeLists.txt, which lists the plugins (modkit_add_plugin).
#   powershell -ExecutionPolicy Bypass -File plugin\build.ps1 [-Tests]
# The toolkit is found as docs/toolkit-finder.md (in the toolkit) says: D2R_TOOLKIT, else the nearest d2rAI-toolkit up the tree.
param([switch]$Tests)
$ErrorActionPreference = 'Stop'
$boot = if ($env:D2R_TOOLKIT) { $env:D2R_TOOLKIT } else {
    $dir = Split-Path $PSScriptRoot -Parent
    while ($dir -and -not (Test-Path (Join-Path $dir "d2rAI-toolkit\tools\ToolkitPath.ps1"))) { $dir = Split-Path $dir -Parent }
    if ($dir) { Join-Path $dir "d2rAI-toolkit" }
}
if (-not $boot) { throw "d2rAI-toolkit not found beside any parent folder: set D2R_TOOLKIT" }
. (Join-Path $boot "tools\ToolkitPath.ps1")
# Strict: a toolkit off the toolkit.version pin fails here, not later as a missing d2r::sig at compile time.
try { $toolkit = Find-D2rToolkit -From $PSScriptRoot -Strict } catch {
    $msg = $_.Exception.Message
    $pin = @(Get-Content (Join-Path $PSScriptRoot "..\toolkit.version") | ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })[0]
    if ($msg -match ' pins ' -and $pin -match '^[0-9a-fA-F]{12,40}$') {
        # The found checkout may be shared by other projects: never move it, add a detached worktree at the pin.
        $wt = "$($boot.TrimEnd('\', '/'))-$($pin.Substring(0, 12))"
        $msg += "`nBuild against a pinned worktree (the found checkout is left alone), then rerun:`n" +
            "  git -C `"$boot`" fetch -q`n  git -C `"$boot`" worktree add --detach `"$wt`" $pin`n  `$env:D2R_TOOLKIT = '$wt'`n" +
            "Then check the rest of the setup: py -3 `"$wt\tools\doctor.py`" --project `"$(Split-Path $PSScriptRoot -Parent)`" --capability plugin"
    }
    throw $msg
}
$previousNoTestsAction = $env:CTEST_NO_TESTS_ACTION
try {
    # The pinned toolkit's CTest invocation uses the default empty-suite behavior.
    if ($Tests) { $env:CTEST_NO_TESTS_ACTION = 'error' }
    & (Join-Path $toolkit "plugin-template\build.ps1") -Source $PSScriptRoot -Name "core-rules", "core-events", "core-ui", "aa-settings-host", "pd2r-buffhud" -Toolkit $toolkit -Tests:$Tests
    if ($LASTEXITCODE -ne 0) { throw "plugin build failed ($LASTEXITCODE)" }
} finally {
    if ($Tests) { $env:CTEST_NO_TESTS_ACTION = $previousNoTestsAction }
}
