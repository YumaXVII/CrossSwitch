# Windows paketleme

## Inputs

`../02_verify/check.md`, `../build/CrossSwitch.exe`, [lisans](../LICENSE), [üçüncü taraf bildirimleri](../THIRD_PARTY_NOTICES.txt) ve [kılavuz](../README.md).

## Process

[Kök komutunun](../_tools/CONTEXT.md) 03_package adımını kullan. EXE, lisans ve kılavuzu sıkıştırıp doğrulama klasörüne çıkar.

## Outputs

`../build/CrossSwitch-Windows-x64.zip` ve `sha256.txt` arşiv özeti

## Check

Çıkarılan her dosyanın SHA-256 değeri girdisiyle eşleşmeli. Üretilen `check.md` başarısızsa dur.
