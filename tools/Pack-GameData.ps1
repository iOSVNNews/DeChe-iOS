param(
  [Parameter(Mandatory=$true)][string]$InstallDir,
  [Parameter(Mandatory=$true)][string]$Output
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
[IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($packOutput)) | Out-Null
$stream = [IO.File]::Create($packOutput)
$zip = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)
try {
  foreach ($item in ($packFiles | Sort-Object FullName)) {
    $relative = $item.FullName.Substring($packRoot.Length + 1).Replace('\','/')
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
$json = $manifest | ConvertTo-Json
[IO.File]::WriteAllText($packOutput + '.manifest.json', $json)
$json
