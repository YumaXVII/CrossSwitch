# CrossSwitch

CrossSwitch, Windows için fare hareketleriyle uygulama açan, ekran görüntüsü ve MP4 kaydı alan, ekrandaki İngilizce metni Türkçeye çeviren açık kaynaklı bir kısayol aracıdır.

**[Windows x64 için CrossSwitch.exe indir](https://github.com/YumaXVII/CrossSwitch/releases/latest/download/CrossSwitch.exe)** · [Yayımlanan sürümler](https://github.com/YumaXVII/CrossSwitch/releases) · [Görselli kullanım kılavuzu](docs/KULLANIM.md)

![Açık renkli örnek masaüstünde CrossSwitch yön menüsü ve dört varsayılan işlem](docs/images/yon-menusu-masaustu.png)

## İlk kullanım

1. Yukarıdaki indirme bağlantısından **CrossSwitch.exe** dosyasını indirip çalıştır.
2. Ortadaki **Ayarlar** düğmesinden tetik tuşunu ve her yönün işlemini seç. **Menüyü dene** ile hareketi işlem başlatmadan deneyebilirsin.
3. Varsayılan **F8** tuşunu basılı tut. Fareyi bir yöne götür ve tuşu bırak. Vazgeçmek için fareyi merkeze döndür.

| Yön | Varsayılan işlem |
| --- | --- |
| → Sağ | Alanı Türkçeye çevir |
| ← Sol | Ekran alıntısı. Yan menüden tam ekranı veya alanı seç |
| ↑ Yukarı | Ekrandaki metni panoya kopyala |
| ↓ Aşağı | Ekran kaydını başlat veya durdur |

EXE imzasızdır. İndirdiğin dosyanın SHA-256 değerini aynı sürümün `SHA256SUMS.txt` dosyasıyla karşılaştırabilirsin. PowerShell’de EXE’nin bulunduğu klasörde `Get-FileHash .\CrossSwitch.exe -Algorithm SHA256` çalıştır.

## Çeviri ve gizlilik

Windows OCR seçtiğin alanı bilgisayarında okur. Yerel PoE2 sözlüğünün tanıdığı satırlar otomatik çevrilir. Sığan satırlar ekranın üstünde kendi konumunda görünür. **Düzelt** düğmesi, OCR’ın okuduğu metni düzenlemek içindir. Eşleşmeyen satırlar İngilizce kalır.

**Çevrimiçi** düğmesini seçersen okunan metin MyMemory’ye gönderilir ve hizmet bu metni saklayabilir. Ekran görüntüsü bilgisayarında kalır. [MyMemory veri koşulları](https://mymemory.translated.net/terms-and-conditions)

## Kaynaktan derleme

Windows x64, PowerShell, .NET Framework 4.x ve [LLVM-MinGW](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215) gerekir. Proje kökünde:

```powershell
./_tools/build.ps1 -Compiler 'C:\llvm-mingw\bin\clang++.exe'
```

Betik `build/CrossSwitch.exe` dosyasını üretir, testleri çalıştırır ve Windows arşivini doğrular. [Sürüm ve otomasyon bilgisi](docs/YAYIN.md)

[MIT lisansı](LICENSE) · [Üçüncü taraf bildirimleri](THIRD_PARTY_NOTICES.txt)
