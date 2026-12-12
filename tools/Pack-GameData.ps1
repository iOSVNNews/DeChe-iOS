param(
  [Parameter(Mandatory=$true)][string]$InstallDir,
  [Parameter(Mandatory=$true)][string]$Output,
  [string]$ExtraInstallDir
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.IO.Compression
$packRoot = (Resolve-Path -LiteralPath $InstallDir).Path
$packOutput = [IO.Path]::GetFullPath($Output)
if ($packOutput.StartsWith($packRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
  throw 'Put the output ZIP outside the source install folder.'
}
$packFiles = [Collections.Generic.List[IO.FileInfo]]::new()
foreach ($folder in @('data','data2','sound','campaign','scenario','help','learn','Shaders','WEData')) {
  $path = Join-Path $packRoot $folder
  if (!(Test-Path -LiteralPath $path -PathType Container)) { continue }
  foreach ($item in Get-ChildItem -LiteralPath $path -File -Recurse) {
    if ($item.Name -match '\.(exe\d*|dll|com|bat|cmd|ps1)$') { continue }
    $packFiles.Add($item)
  }
}
foreach ($name in @('language.dll','languagex.dll')) {
  $packFiles.Add((Get-Item -LiteralPath (Join-Path $packRoot $name)))
}
# Keep a complete second installation's resources under a separate prefix.
# In particular, the alternate interfac.drs and language tables cannot replace the base files.
$extraRoot = $null
if ($ExtraInstallDir) {
  $extraRoot = (Resolve-Path -LiteralPath $ExtraInstallDir).Path
  if ($packOutput.StartsWith($extraRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Put the output ZIP outside both source folders.'
  }
  foreach ($folder in @('data','data2','sound','campaign','scenario')) {
    foreach ($item in Get-ChildItem -LiteralPath (Join-Path $extraRoot $folder) -File -Recurse) {
      if ($item.Extension -match '^\.(ai|aio|col|dat|drs|per|cr|cty|ply|rps|ttf|wav|mid|cpn|cpx|inf)$') { $packFiles.Add($item) }
    }
  }
  foreach ($name in @('language.dll','languagex.dll','languageh.dll')) {
    $packFiles.Add((Get-Item -LiteralPath (Join-Path $extraRoot $name)))
  }
}
[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($packOutput)) | Out-Null
$stream = [IO.File]::Create($packOutput)
$zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
try {
  foreach ($item in ($packFiles | Sort-Object FullName)) {
    $relative = $item.FullName.Substring($packRoot.Length + 1).Replace('\','/')
    if ($extraRoot -and $item.FullName.StartsWith($extraRoot + [IO.Path]::DirectorySeparatorChar, [StringComparison]::OrdinalIgnoreCase)) {
      $relative = 'AOEFULL/' + $item.FullName.Substring($extraRoot.Length + 1).Replace('\','/')
    }
    $entry = $zip.CreateEntry($relative, [IO.Compression.CompressionLevel]::Optimal)
    $entry.LastWriteTime = [DateTimeOffset]::new(1980,1,1,0,0,0,[TimeSpan]::Zero)
    $source = $item.OpenRead()
    $target = $entry.Open()
    try { $source.CopyTo($target) } finally { $source.Dispose(); $target.Dispose() }
  }
} finally { $zip.Dispose(); $stream.Dispose() }
$sha = (Get-FileHash -LiteralPath $packOutput -Algorithm SHA256).Hash.ToLowerInvariant()
[IO.File]::WriteAllText($packOutput + '.sha256', $sha + '  ' + [IO.Path]::GetFileName($packOutput) + "`n")
$manifest = [ordered]@{
  format = 'aoe1-ror-original-resources'
  files = $packFiles.Count
  unpackedBytes = ($packFiles | Measure-Object Length -Sum).Sum
  zipBytes = (Get-Item -LiteralPath $packOutput).Length
  sha256 = $sha
  folders = @('data','data2','sound','campaign','scenario','help','learn','Shaders','WEData')
  excluded = @('Windows executables and plugins','personal saved games')
}
if ($extraRoot) { $manifest.folders += 'AOEFULL' }
$json = $manifest | ConvertTo-Json
[IO.File]::WriteAllText($packOutput + '.manifest.json', $json)
$json
