param([string] $Browser='C:\Program Files\Google\Chrome\Application\chrome.exe')
$ErrorActionPreference = 'Stop'
Push-Location "$PSScriptRoot\.."
try {
    $page=([uri](Resolve-Path tests\browser.html).Path).AbsoluteUri
    $folder=(Resolve-Path build).Path
    $browserArgs=@('--headless','--disable-background-networking','--no-first-run','--no-default-browser-check',
        '--window-size=1024,720','--force-device-scale-factor=1',("--user-data-dir=""$folder\test-profile"""),
        ("--screenshot=""$folder\test-page.png"""),$page)
    $chrome=Start-Process -FilePath $Browser -ArgumentList $browserArgs -WindowStyle Hidden -PassThru
    if (!$chrome.WaitForExit(18000) -or $chrome.ExitCode) { throw 'Headless page rendering failed' }
    Add-Type -AssemblyName System.Drawing
    $bmp=[Drawing.Bitmap]::new("$folder\test-page.png")
    try {
        $bounds=[Drawing.Rectangle]::new(0,0,1024,720)
        $pixels=$bmp.LockBits($bounds,[Drawing.Imaging.ImageLockMode]::ReadOnly,[Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $data=[byte[]]::new(1024*720*4)
        [Runtime.InteropServices.Marshal]::Copy($pixels.Scan0,$data,0,$data.Length)
        $bmp.UnlockBits($pixels)
        [IO.File]::WriteAllBytes("$folder\test-page.bgra",$data)
    } finally { $bmp.Dispose() }
    .\build\view_test.exe --browser
    if ($LASTEXITCODE) { throw "Browser OCR test failed ($LASTEXITCODE)" }
} finally { Pop-Location }
