$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\env.ps1"
Push-Location "$PSScriptRoot\.."
try {
    & "$PSScriptRoot\opus.ps1"
    $generator = if (Get-Command ninja -ErrorAction SilentlyContinue) { @('-G','Ninja') } else { @('-A','x64') }
    cmake -S . -B build @generator -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release
    if ($LASTEXITCODE) { throw 'CMake configuration failed' }
    cmake --build build --config Release --parallel 3
    if ($LASTEXITCODE) { throw 'Compilation failed' }
    if (!(Test-Path 'build\en-ru.db')) {
        if (Test-Path '.tools\en.jsonl.gz') { python scripts\dictionary.py --source .tools\en.jsonl.gz }
        else { python scripts\dictionary.py }
        if ($LASTEXITCODE) { throw 'Dictionary build failed' }
    }
    ctest --test-dir build -C Release --output-on-failure
    if ($LASTEXITCODE) { throw 'Tests failed' }
} finally { Pop-Location }
