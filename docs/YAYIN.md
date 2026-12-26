# Sürüm ve otomasyon

Windows iş akışı pull request’lerde ve `main` güncellemelerinde EXE’yi derler, yerel testleri çalıştırır ve paketi Actions çıktısı olarak saklar. `v*` etiketi gönderilirse aynı doğrulamadan geçen EXE, ZIP ve SHA-256 listesi GitHub Releases’e yüklenir. Etiket, EXE’nin gömülü sürümüyle eşleşmelidir.

| Araç | Kullanım |
| --- | --- |
| [mstorsjo/llvm-mingw](https://github.com/mstorsjo/llvm-mingw) | Windows x64 derleyicisi. CI, sürümü ve arşiv özetini sabitler. |
| [actions/runner-images](https://github.com/actions/runner-images) | GitHub’ın Windows çalıştırıcısındaki araçların ve imajın referansı. |
| [actions/checkout](https://github.com/actions/checkout) | Kaynak ağacını iş akışına alır. |
| [actions/upload-artifact](https://github.com/actions/upload-artifact) | Test edilmiş EXE ve paketi Actions çıktısı olarak saklar. |
| [GitHub CLI](https://github.com/cli/cli) | Etiketli Windows sürümünü Releases’te yayımlar. |
| [rhysd/actionlint](https://github.com/rhysd/actionlint) | İş akışının sözdizimini ve ifadelerini yerelde doğrular. |

[softprops/action-gh-release](https://github.com/softprops/action-gh-release) etiket ve dosya dağıtımı için değerlendirildi. İlk iş akışı, Windows çalıştırıcısındaki GitHub CLI’yi kullanır.
