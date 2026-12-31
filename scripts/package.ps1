param([switch] $SkipBuild)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"
Push-Location "$PSScriptRoot\.."
try {
    if (!$SkipBuild) { & "$PSScriptRoot\build.ps1" }
    $files = 'build\Slovo.exe','build\Translator.exe','build\TranslatorView.exe','build\en-ru.db','DICTIONARY.md','README.md'
    $opus = 'LICENSES.txt','OpusEngine.dll','ctranslate2.dll','libiomp5md.dll'
    $portable = 'dist\Slovo'
    $layout = 'build\msix-layout'
    New-Item -ItemType Directory -Path $portable,"$layout\Assets" -Force | Out-Null
    # Older builds bundled OPUS-MT Big. Never leak leftover model weights into either distribution.
    foreach ($dir in $portable,$layout) {
        foreach ($name in 'model.bin','source.spm','target.spm','config.json','shared_vocabulary.json','README.md') {
            $previous = Join-Path "$dir\opus" $name
            if (Test-Path -LiteralPath $previous) {
                $backup = Join-Path 'build\legacy-0.4' $dir
                New-Item -ItemType Directory -Force -Path $backup | Out-Null
                $dest = Join-Path $backup $name
                if (Test-Path -LiteralPath $dest) { throw "Already backed up: $dest" }
                Move-Item -LiteralPath $previous -Destination $dest
            }
        }
    }
    # A running tray process locks Translator.exe. Leave identical files in place on view-only updates.
    foreach ($file in $files) {
        $target = Join-Path $portable (Split-Path $file -Leaf)
        if ((Test-Path -LiteralPath $target) -and
            (Get-FileHash -LiteralPath $file).Hash -eq (Get-FileHash -LiteralPath $target).Hash) { continue }
        Copy-Item -LiteralPath $file -Destination $portable -Force
    }
    Copy-Item -LiteralPath $files -Destination $layout -Force
    $zipPath = Join-Path $PWD ("build\Slovo-" + [guid]::NewGuid().ToString("N") + ".zip")
    $archive = [IO.Compression.ZipFile]::Open($zipPath,[IO.Compression.ZipArchiveMode]::Create)
    try {
        foreach ($file in $files) {
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,(Resolve-Path $file).Path,(Split-Path $file -Leaf))
        }
        foreach ($dir in $portable,$layout) {
            New-Item -ItemType Directory -Path "$dir\opus" -Force | Out-Null
        }
        foreach ($name in $opus) {
            $file = (Resolve-Path "build\opus\$name").Path
            foreach ($dir in $portable,$layout) {
                Copy-Item -LiteralPath $file -Destination "$dir\opus" -Force
            }
            [void][IO.Compression.ZipFileExtensions]::CreateEntryFromFile($archive,$file,"opus/$name",[IO.Compression.CompressionLevel]::Fastest)
        }
    } finally { $archive.Dispose() }
    Move-Item -LiteralPath $zipPath -Destination 'dist\Slovo-x64.zip' -Force
    .\build\preview.exe build
    if ($LASTEXITCODE) { throw 'Preview failed' }
    Copy-Item -LiteralPath build\Slovo-preview.png -Destination dist -Force
    Copy-Item -LiteralPath build\launcher1.png -Destination dist\Launcher-preview.png -Force
    Copy-Item -LiteralPath build\launcher2.png -Destination dist\Providers-preview.png -Force
    Copy-Item -LiteralPath build\launcher3.png -Destination dist\Models-preview.png -Force
    Copy-Item -LiteralPath build\model-progress.png -Destination dist\Models-progress.png -Force
    Copy-Item -LiteralPath build\comparison.png -Destination dist\Comparison-preview.png -Force
    Copy-Item -LiteralPath packaging\AppxManifest.xml -Destination $layout -Force
    Copy-Item -LiteralPath "build\art\Icon.png","build\art\Tile.png","build\art\Store.png" -Destination "$layout\Assets" -Force
    makeappx.exe pack /d "$layout" /p build\Slovo-x64-unsigned.msix /o
    if ($LASTEXITCODE) { throw 'MSIX packaging failed' }
} finally { Pop-Location }
