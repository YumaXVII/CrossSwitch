param([Parameter(Mandatory)][string]$OutputFile, [switch]$TestSpacing)
$assembly=[IO.Path]::ChangeExtension($OutputFile,"dll")
$framework="$env:windir/Microsoft.NET/Framework64/v4.0.30319"
$refs='Foundation','Graphics','Media','Globalization','Storage' | ForEach-Object {"/r:$env:windir/System32/WinMetadata/Windows.$_.winmd"}
$source=(Resolve-Path "$PSScriptRoot/../src/Translate.cs").Path
$stats=(Resolve-Path "$PSScriptRoot/../src/TranslateStats.cs").Path
if($TestSpacing){
    $test=(Resolve-Path "$PSScriptRoot/../02_verify/spacing_test.cs").Path
    & "$framework/csc.exe" /nologo /optimize+ /platform:x64 /codepage:65001 /target:exe "/out:$OutputFile" /r:System.Drawing.dll /r:System.Runtime.dll /r:System.Runtime.WindowsRuntime.dll /r:System.Web.Extensions.dll @refs $source $stats $test
    if($LASTEXITCODE){throw 'OCR spacing test build failed'}
    & $OutputFile
    if($LASTEXITCODE){throw "OCR spacing test failed ($LASTEXITCODE)"}
    return
}
& "$framework/csc.exe" /nologo /optimize+ /platform:x64 /codepage:65001 /target:library "/out:$assembly" /r:System.Drawing.dll /r:System.Runtime.dll /r:System.Runtime.WindowsRuntime.dll /r:System.Web.Extensions.dll @refs $source $stats
if($LASTEXITCODE){throw 'OCR worker build failed'}
$bytes=[IO.File]::ReadAllBytes($assembly)
$rows=for($offset=0;$offset -lt $bytes.Length;$offset+=64){
    ($bytes[$offset..([Math]::Min($bytes.Length-1,$offset+63))] -join ",")+","
}
Set-Content -LiteralPath $OutputFile -Encoding ascii -Value (@("static constexpr unsigned char translationBytes[]={") + $rows + @("};"))
