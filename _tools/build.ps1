param([string]$Compiler='clang++')
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
function Invoke-Stage([string]$Folder, [scriptblock]$Action) {
    try {
        & $Action
        Set-Content "$Folder/check.md" 'pass' -Encoding ascii
    } catch {
        Set-Content "$Folder/check.md" ("fail: "+$_.Exception.Message) -Encoding utf8
        throw
    }
}
try {
    foreach($stage in '01_build','02_verify','03_package'){
        Set-Content "$stage/check.md" 'fail: awaiting current build' -Encoding ascii
    }
    New-Item -ItemType Directory -Force build | Out-Null
    Invoke-Stage '01_build' {
        $libs='-lgdiplus','-lgdi32','-lshell32','-lole32','-luuid','-lcomdlg32','-ladvapi32','-luser32','-lshcore','-ldwmapi','-luxtheme','-lmfplat','-lmfreadwrite','-lmfuuid','-ld3d11','-ldxgi'
        & ./_tools/worker.ps1 -OutputFile (Join-Path $PWD "build/translation_bytes.hpp")
        $compilerPath = (Get-Command $Compiler -ErrorAction Stop).Source
        $windres = Join-Path (Split-Path $compilerPath) 'x86_64-w64-mingw32-windres.exe'
        & $windres -I src src/CrossSwitch.rc build/CrossSwitch.res.o
        if($LASTEXITCODE){throw 'Icon resource build failed'}
        & $Compiler -Ibuild -loleaut32 -std=c++17 -O2 -static -s -municode -mwindows src/main.cpp build/CrossSwitch.res.o -o build/CrossSwitch.exe @libs
        if($LASTEXITCODE){throw 'Windows build failed'}

        (Get-FileHash build/CrossSwitch.exe).Hash | Set-Content 01_build/sha256.txt -Encoding ascii
    }
    Invoke-Stage '02_verify' {
        & ./_tools/worker.ps1 -TestSpacing -OutputFile (Join-Path $PWD "build/spacing_test.exe")
        & $Compiler -std=c++17 -static 02_verify/gesture_test.cpp -o build/gesture_test.exe
        if($LASTEXITCODE){throw 'Test build failed'}
        & .\build\gesture_test.exe
        if($LASTEXITCODE){throw 'Gesture checks failed'}
        & $Compiler -std=c++17 -static 02_verify/poe_test.cpp -o build/poe_test.exe
        if($LASTEXITCODE){throw 'PoE2 test build failed'}
        & ./build/poe_test.exe
        if($LASTEXITCODE){throw 'PoE2 translation checks failed'}
        & $Compiler -std=c++17 -static 02_verify/capture_test.cpp -o build/capture_test.exe
        if($LASTEXITCODE){throw 'Capture test build failed'}
        & ./build/capture_test.exe
        if($LASTEXITCODE){throw "Capture pixel checks failed ($LASTEXITCODE)"}
        foreach($doc in Get-ChildItem -Recurse -File -Filter '*.md' | Where-Object FullName -NotLike "*\build\*"){
            foreach($m in [regex]::Matches((Get-Content $doc.FullName -Raw),'\]\(([^)]+)\)')){
                $target=($m.Groups[1].Value -split '#',2)[0]
                if($target -and $target -notmatch '^https?://' -and !(Test-Path -LiteralPath (Join-Path $doc.DirectoryName $target))){
                    throw "Broken link in $($doc.Name) to $target"
                }
            }
        }
    }
    Invoke-Stage '03_package' {
        $files='build/CrossSwitch.exe','LICENSE','THIRD_PARTY_NOTICES.txt','README.md','docs'
        $zip='build/CrossSwitch-Windows-x64.zip'
        Compress-Archive -LiteralPath $files -DestinationPath $zip -Force
        Expand-Archive $zip build/inspect -Force
        foreach($file in $files | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf }){
            $name=Split-Path $file -Leaf
            if((Get-FileHash $file).Hash -ne (Get-FileHash "build/inspect/$name").Hash){throw "Invalid package file $name"}
        }
        $docsRoot=(Resolve-Path docs).Path
        foreach($doc in Get-ChildItem -LiteralPath $docsRoot -File -Recurse){
            $relative=$doc.FullName.Substring($docsRoot.Length+1)
            $copied=Join-Path 'build/inspect/docs' $relative
            if((Get-FileHash -LiteralPath $doc.FullName).Hash -ne (Get-FileHash -LiteralPath $copied).Hash){
                throw "Invalid package guide $relative"
            }
        }
        (Get-FileHash $zip).Hash | Set-Content 03_package/sha256.txt -Encoding ascii
    }
} finally {Pop-Location}
