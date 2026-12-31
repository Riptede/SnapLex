# Prepare a CPU-only deployment. Build dependencies stay in .tools.
$ErrorActionPreference='Stop'
function Get-SnapLexDependency([string]$Url, [string]$Path, [string]$Hash) {
    if ((Test-Path -LiteralPath $Path) -and (Get-FileHash -LiteralPath $Path).Hash -eq $Hash) { return }
    curl.exe -fsSL --retry 3 $Url -o "$Path.download"
    if ($LASTEXITCODE -or (Get-FileHash -LiteralPath "$Path.download").Hash -ne $Hash) {
        throw "Could not verify $Path"
    }
    Move-Item -LiteralPath "$Path.download" -Destination $Path -Force
}
New-Item -Type Directory -Force -Path '.tools','build\opus' | Out-Null
# Only the runtime ships with SnapLex. Model downloads are opt-in via the launcher.
Get-SnapLexDependency 'https://codeload.github.com/google/sentencepiece/tar.gz/refs/tags/v0.2.0' '.tools\sp-src.tar.gz' '9970F0A0AFEE1648890293321665E5B2EFA04EAEC9F1671FCF8048F456F5BB86'
Get-SnapLexDependency 'https://codeload.github.com/OpenNMT/CTranslate2/tar.gz/refs/tags/v4.9.5' '.tools\ct2-src.tar.gz' '8A98D73FC887FFC41562CACC28B49607DF3450B66B9517A57AC0B22A625471E5'
$wheel='ctranslate2-4.9.5-cp312-cp312-win_amd64.whl'
Get-SnapLexDependency "https://files.pythonhosted.org/packages/43/41/6de68c7fa81a76d9807dd548d3fea8f62d42fe2158adbb3886e427ffd72a/$wheel" ".tools\$wheel" '606B3B1CFE5A7ED4C67C1075F1D1EE64E7D0FB4827B290DA855BD12941CEBA30'
$sp='.tools\sentencepiece-0.2.0'
$ct='.tools\CTranslate2-4.9.5'
if (!(Test-Path "$ct\include\ctranslate2\translator.h")) {
    tar.exe -xf .tools\ct2-src.tar.gz -C .tools CTranslate2-4.9.5/include CTranslate2-4.9.5/LICENSE
    if ($LASTEXITCODE) { throw 'CTranslate2 extraction failed' }
}
if (!(Test-Path "$sp\src\sentencepiece_processor.h")) {
    tar.exe -xf .tools\sp-src.tar.gz -C .tools --exclude 'sentencepiece-0.2.0/python'
    if ($LASTEXITCODE) { throw 'SentencePiece extraction failed' }
}
if (!(Test-Path '.tools\sp-build\src\sentencepiece.lib')) {
    cmake -G Ninja -S $sp -B .tools\sp-build -DSPM_ENABLE_SHARED=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
    if ($LASTEXITCODE) { throw 'SentencePiece configure failed' }
    cmake --build .tools\sp-build --target sentencepiece-static --parallel 3
    if ($LASTEXITCODE) { throw 'SentencePiece build failed' }
}
# Extract just the official native libraries. No Python interpreter or GPU runtime is shipped.
$zip=[IO.Compression.ZipFile]::OpenRead((Resolve-Path ".tools\$wheel").Path)
try {
    foreach($file in 'ctranslate2.dll','libiomp5md.dll') {
        [IO.Compression.ZipFileExtensions]::ExtractToFile($zip.GetEntry("ctranslate2/$file"),(Join-Path $PWD "build\opus\$file"),$true)
    }
} finally { $zip.Dispose() }
if (!(Test-Path '.tools\ct2.lib')) {
    $exports = link.exe /dump /exports build\opus\ctranslate2.dll | ForEach-Object {
        if ($_ -match '^\s+\d+\s+\w+\s+\w+\s+(\?\S+)' -and $Matches[1].Contains('@ctranslate2@@')) { $Matches[1] }
    }
    @('LIBRARY ctranslate2.dll','EXPORTS') + $exports | Set-Content -Encoding ascii .tools\ct2.def
    lib.exe /nologo /def:.tools\ct2.def /out:.tools\ct2.lib /machine:x64
    if ($LASTEXITCODE) { throw 'CTranslate2 import library failed' }
}
$notices='build\opus\LICENSES.txt'
@('CTranslate2 4.9.5','JSON for Modern C++ (c) 2013-2022 Niels Lohmann (MIT)',
  'libiomp5md.dll (c) 1997-2025 Intel Corporation, included with the CTranslate2 Windows runtime.') | Set-Content $notices -Encoding utf8
Get-Content "$ct\LICENSE" | Add-Content $notices -Encoding utf8
Get-Content "$ct\include\half_float\half.hpp" -First 14 | Add-Content $notices -Encoding utf8
foreach($name in '','third_party\absl','third_party\darts_clone','third_party\esaxx','third_party\protobuf-lite') {
    Add-Content $notices "SentencePiece 0.2.0 $name" -Encoding utf8
    Get-Content "$sp\$name\LICENSE" | Add-Content $notices -Encoding utf8
}
