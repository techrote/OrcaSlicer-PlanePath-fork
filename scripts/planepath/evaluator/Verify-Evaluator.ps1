param([string]$Directory = $PSScriptRoot)
$ErrorActionPreference = 'Stop'
$root = [IO.Path]::GetFullPath($Directory).TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar
$manifestPath = Join-Path $root 'PLANEPATH-EVALUATOR.json'
$manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if ($manifest.schema -ne 1 -or $manifest.source_commit -notmatch '^[0-9a-f]{40}$') {
    throw 'Invalid evaluator manifest.'
}
if ($manifest.lua_profile.revision -notmatch '^5\.5\.1-pp[0-9]+$' -or
    $manifest.lua_profile.static_archive_sha256 -notmatch '^[0-9a-f]{64}$' -or
    $manifest.lua_profile.recipe_sha256 -notmatch '^[0-9a-f]{64}$' -or
    $manifest.lua_profile.upstream_archive_sha256 -notmatch '^[0-9a-f]{64}$') {
    throw 'Invalid or missing PlanePath Lua source identity.'
}
$count = 0
$seen = @{}
foreach ($entry in $manifest.files) {
    if ([IO.Path]::IsPathRooted($entry.path) -or $entry.path -match '(^|[\\/])\.\.([\\/]|$)' -or $entry.path -match ':' -or $entry.path -match '^userdata([\\/]|$)') {
        throw "Unsafe manifest path: $($entry.path)"
    }
    $path = [IO.Path]::GetFullPath((Join-Path $root $entry.path))
    if (-not $path.StartsWith($root, [StringComparison]::OrdinalIgnoreCase) -or $seen.ContainsKey($path)) {
        throw "Invalid or duplicate manifest path: $($entry.path)"
    }
    $seen[$path] = $true
    $file = Get-Item -LiteralPath $path
    if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Not a regular evaluator file: $($entry.path)"
    }
    $parent = $file.Directory
    while ($parent -and ($parent.FullName.TrimEnd('\') + '\') -ne $root) {
        if ($parent.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Linked evaluator directory: $($entry.path)"
        }
        $parent = $parent.Parent
    }
    if ($file.Length -ne $entry.bytes -or (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.sha256) {
        throw "Evaluator checksum mismatch: $($entry.path)"
    }
    $count++
}
if ($count -eq 0) { throw 'Empty evaluator manifest.' }
$userdata = Join-Path $root 'userdata'
foreach ($item in Get-ChildItem -LiteralPath $root -Force) {
    if ($item.FullName -eq $userdata -or $item.FullName -eq $manifestPath) { continue }
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Linked evaluator member: $($item.FullName)"
    }
    $members = if ($item.PSIsContainer) { Get-ChildItem -LiteralPath $item.FullName -Force -Recurse } else { @($item) }
    foreach ($member in $members) {
        if ($member.Attributes -band [IO.FileAttributes]::ReparsePoint) {
            throw "Linked evaluator member: $($member.FullName)"
        }
        if (-not $member.PSIsContainer -and -not $seen.ContainsKey($member.FullName)) {
            throw "Unexpected evaluator file: $($member.FullName)"
        }
    }
}
Write-Host "Verified $count packaged files. Source commit: $($manifest.source_commit)"
Write-Host 'This verifies delivered bytes; it does not establish print safety or manufacturing acceptance.'
