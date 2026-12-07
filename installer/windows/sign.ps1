# Authenticode signing helper (used by the CI workflow). Needs WIN_CERT_PFX_BASE64 (base64 of the .pfx) and WIN_CERT_PASSWORD.
$ErrorActionPreference = "Stop"
$script:PfxPath = $null

function Find-SignTool {
    $c = Get-ChildItem "C:\Program Files (x86)\Windows Kits\10\bin\*\x64\signtool.exe" -ErrorAction SilentlyContinue |
         Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $c) { throw "signtool.exe not found (Windows SDK missing)" }
    return $c.FullName
}

function Sign-File([string]$Path) {
    if (-not $script:PfxPath) {
        $script:PfxPath = Join-Path $env:RUNNER_TEMP "codesign.pfx"
        [IO.File]::WriteAllBytes($script:PfxPath, [Convert]::FromBase64String($env:WIN_CERT_PFX_BASE64))
    }
    $signtool = Find-SignTool
    # SHA-256 signature with an RFC 3161 timestamp, so the signature stays valid after the certificate expires
    & $signtool sign /f $script:PfxPath /p $env:WIN_CERT_PASSWORD /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 /d "CoGem Pro" $Path
    if ($LASTEXITCODE -ne 0) { throw "signtool failed for $Path" }
    & $signtool verify /pa $Path
}
