# Windows derlemesi

## Inputs

[Giriş noktası](../src/main.cpp), [modüller](../src/CONTEXT.md), [çeviri betiği](../src/Translate.cs)

## Process

[Kök komutunun](../_tools/CONTEXT.md) 01_build adımını kullan. C++17 Windows x64 uygulamasını derle ve OCR yardımcısını EXE’ye göm.

## Outputs

`../build/CrossSwitch.exe`, `sha256.txt` ve `check.md`

## Check

Derleyici sıfır koduyla çıkmalı ve dosyanın SHA-256 özeti okunabilmeli. Üretilen `check.md` başarısızsa dur.
