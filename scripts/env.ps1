# Optional project-local tools. A normal x64 Developer PowerShell also works.
$tools = Join-Path $PSScriptRoot '..\.tools'
if (Test-Path "$tools\VC\Tools\MSVC") {
    $vc = (Get-ChildItem "$tools\VC\Tools\MSVC" -Directory | Sort-Object Name -Descending | Select-Object -First 1).FullName
    $sdk = (Resolve-Path "$tools\c").Path
    $v = (Get-ChildItem "$sdk\Include" -Directory | Sort-Object Name -Descending | Select-Object -First 1).Name
    $env:PATH = "$vc\bin\Hostx64\x64;$sdk\bin\$v\x64;$tools\py\cmake\data\bin;$tools\py\bin;$env:PATH"
    $env:INCLUDE = "$vc\include;$sdk\Include\$v\ucrt;$sdk\Include\$v\shared;$sdk\Include\$v\um;$sdk\Include\$v\winrt;$sdk\Include\$v\cppwinrt"
    $env:LIB = "$vc\lib\x64;$sdk\ucrt\x64;$sdk\um\x64"
}
