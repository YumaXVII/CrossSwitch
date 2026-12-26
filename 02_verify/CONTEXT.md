# Hareket ve yerel çeviri doğrulaması

## Inputs

`../01_build/check.md`, [hareket testi](gesture_test.cpp), [PoE2 çeviri testi](poe_test.cpp) ve [görüntü yakalama testi](capture_test.cpp).

## Process

[Kök komutunun](../_tools/CONTEXT.md) 02_verify adımını kullan. Testi derleyip çalıştır. Test sonuçlarını ve yerel Markdown bağlantılarını doğrula.

## Outputs

`../build/gesture_test.exe`, `../build/poe_test.exe`, `../build/capture_test.exe` ve `check.md`

## Check

Merkez, yön değiştirme, yan menü ve alternatif atama testleri geçmeli. Yerel çeviri sayıları, aralıkları, koşulları ve terimleri korumalı. Desteklenmeyen koşullar satırı İngilizce bırakmalı. Üretilen `check.md` başarısızsa dur.

Siyah GPU karesi mevcut görüntüyü değiştirmemeli. Koyu ama okunabilir bir karede piksel sırası ve satır dolgusu korunmalı.
