# Sürüm ve otomasyon

Windows iş akışı pull request’lerde ve `main` güncellemelerinde EXE’yi derler, testleri çalıştırır ve paketi Actions çıktısı olarak saklar. `v*` etiketi gönderildiğinde doğrulanan EXE ve SHA-256 özeti GitHub Releases’e yüklenir. Etiket, EXE’nin gömülü sürümüyle eşleşmelidir.

## Dosya doğrulama

Sürüm sayfasından `CrossSwitch.exe` ve `SHA256SUMS.txt` dosyalarını indir. PowerShell’de EXE’nin özetini hesapla ve `SHA256SUMS.txt` içindeki değerle karşılaştır.

```powershell
Get-FileHash .\CrossSwitch.exe -Algorithm SHA256
```

GitHub CLI ile EXE’nin bu depodaki etiketli derlemeden geldiğini kontrol edebilirsin.

```powershell
gh attestation verify CrossSwitch.exe --repo YumaXVII/CrossSwitch
```

GitHub derleme kaydı, EXE’yi kaynak depoya bağlar. Windows yayıncı doğrulaması için ayrıca Authenticode imzası ve Windows’un güvendiği bir sertifika gerekir. İmzalı sürümlerde dahi SmartScreen itibarı zamanla oluşabilir. [Microsoft SmartScreen kılavuzu](https://learn.microsoft.com/en-us/windows/apps/package-and-deploy/smartscreen-reputation)

| Araç | Kullanım |
| --- | --- |
| [mstorsjo/llvm-mingw](https://github.com/mstorsjo/llvm-mingw) | Windows x64 derleyicisi. CI, sürümü ve arşiv özetini sabitler. |
| [actions/runner-images](https://github.com/actions/runner-images) | GitHub’ın Windows çalıştırıcısındaki araçların ve imajın referansı. |
| [actions/checkout](https://github.com/actions/checkout) | Kaynak ağacını iş akışına alır. |
| [actions/upload-artifact](https://github.com/actions/upload-artifact) | Test edilmiş EXE ve paketi Actions çıktısı olarak saklar. |
| [GitHub CLI](https://github.com/cli/cli) | Etiketli Windows sürümünü Releases’te yayımlar. |
| [rhysd/actionlint](https://github.com/rhysd/actionlint) | İş akışının sözdizimini ve ifadelerini yerelde doğrular. |

[softprops/action-gh-release](https://github.com/softprops/action-gh-release) etiket ve dosya dağıtımı için değerlendirildi. İlk iş akışı, Windows çalıştırıcısındaki GitHub CLI’yi kullanır.
