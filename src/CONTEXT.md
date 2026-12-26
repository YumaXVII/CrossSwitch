# Windows uygulama kodu

## Inputs

- İşlem ve ayarlar için [main.cpp](main.cpp), hareket için [seçim](gesture_choice.hpp) ve [çizim](gesture_hud.hpp).
- Çeviri için [sonuç kutusu](translation_box.hpp) ve [yardımcı](../src/Translate.cs).
- Görsel kurallar için [tasarım](../DESIGN.md).

## Process

Yalnız ilgili modülü ve çağrıldığı giriş noktasını oku. Kayıtlı işlem numaralarını koru. Davranış değişikliğini [testte](../02_verify/gesture_test.cpp) örnekle.

## Outputs

Güncellenen kaynaklar ve gerekiyorsa [kullanım yönergeleri](../README.md).

## Check

[Derleme adımını](../01_build/CONTEXT.md) çalıştır. Görsel değişikliklerde gerçek boyutta menü yerleşimini kontrol et.


Giriş oturumları [input.hpp](input.hpp), kayıt işlemleri [capture.hpp](capture.hpp), kullanıcı ayarları [preferences.hpp](preferences.hpp) ve [settings.hpp](settings.hpp) içinde yönetilir. Çeviri işi [translation_job.hpp](translation_job.hpp) üzerinden yardımcıya aktarılır.
Ekran kaydının Windows yakalama ve kodlama akışı [recording.hpp](recording.hpp), yardımcı süreç kanalı [recording_job.hpp](recording_job.hpp), paylaşılan süreç başlatma kodu [internal_process.hpp](internal_process.hpp) dosyasındadır.
Yerel çeviri kuralları [poe_translation.hpp](poe_translation.hpp) içinde, güvenli çevrimiçi geçiş ve OCR işi [translation_job.hpp](translation_job.hpp) içinde yer alır.
OCR satırları ve kelime konumları [visual_translation.hpp](visual_translation.hpp) içinde ekrana yerleştirilir. İngilizce harflerin kapladığı zemin [visual_background.hpp](visual_background.hpp) içinde komşu piksellerden tahmin edilir.
