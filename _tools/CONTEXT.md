# Yerel derleme aracı

## Inputs

[Kaynaklar](../src/CONTEXT.md) ve [iş akışı](../CONTEXT.md). Windows PowerShell veya PowerShell 7 ve LLVM-MinGW gerekir.

## Process

Proje kökünde `./_tools/build.ps1 -Compiler clang++.exe` çalıştır. Derleyici PATH üzerinde yoksa tam dosya yolunu ver.

## Outputs

build dizinindeki Windows paketi ve üç aşamanın sonuç dosyaları.

## Check

[Betik](build.ps1) hata verirse başarısız aşamayı düzeltip baştan çalıştır. Başarılı koşuda üç sonuç da pass ile başlar.
