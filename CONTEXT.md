# ICM geliştirme akışı

Bir değişiklik, kaynak koddan doğrulanmış Windows paketine kadar tek sırada ilerler.

1. [Derleme](01_build/CONTEXT.md)
2. [Doğrulama](02_verify/CONTEXT.md)
3. [Paketleme](03_package/CONTEXT.md)

[Otomasyon](_tools/build.ps1) her koşuda önce eski sonuçları geçersiz kılar. İlk başarısız aşamada durur. Üretilen `check.md` dosyaları son koşuyu gösterir.

CMake ve mevcut yerel yollarla uyumluluk için kaynaklar src altında kalır. Numaralı aşamalar ortak build dizinindeki çıktıları kullanır. Kaynak arşivine derleme dosyaları girmez. Yeni bir aşama eklerken [şablonu](_tools/stage-template.md) kopyala.
