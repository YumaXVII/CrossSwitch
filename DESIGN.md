# Oyun içi çeviri kutusu

Fluent 2’nin Popover kılavuzunun masaüstü sayfası ve tam sayfa ekran görüntüsü incelendi. Dikey taşma örneğinde içerik sınırlı bir yüzey içinde kaydırılıyor. Yerleşim yönergesi kutunun ilgili öğeye yakın olmasını ve önemli içeriği açıkta bırakmasını öneriyor. [Fluent 2 Popover](https://fluent2.microsoft.design/components/web/react/core/popover/usage)

## Windows uygulamasındaki kararlar

- Çeviri kutusunun genişliği 310 DIP, seçimle arasındaki boşluk 9 DIP. Önce sağda, ardından solda yer aranır. Yanlar doluysa alt veya üst kenar kullanılır. Son konum seçimin bulunduğu monitörün çalışma alanına sığdırılır.
- Koyu zemin (#1E2228), açık metin (#F8F9FB) ve soluk yeşil dil etiketi (#A7DCD4) oyun üstünde okunabilirlik için seçildi. Segoe UI metin boyutu 16 DIP. Bu renkler ve ölçüler uygulamaya özgüdür.
- İlk satırdaki dil yönü, Kopyala ve Kapat düğmeleri sabit kalır. Metin alanı kısa çevirilerde içeriğe göre küçülür. 165 DIP üst sınırını aşan metin dikey kaydırılır.
- Alan seçilirken kutu gizlenir. Seçim tamamlanınca kutu yeni konumda önce “Çevriliyor…” durumunu, ardından çeviriyi veya hata mesajını gösterir. Sonuç geldiğinde klavye odağı alınmaz.
- Sistem düğmeleri, yazı tipi ve düz renkler kullanılır. Bileşen görsel dosya gerektirmez.
- Seçim bitince OCR ve yerel çeviri otomatik başlar. Kelime sınırlarında İngilizce harflere ait pikseller belirlenir. Komşu piksellerden zemin yönü ve renk geçişi tahmin edilir. Türkçe yazı, zemin kontrastına göre açık veya koyu renkte çizilir. Onarılan pikseller ve Türkçe harfler dışındaki katman şeffaftır. Görsel olarak yerleştirilemeyen çeviri yan kutuda okunur.

## Yön atamaları ekranı

Fluent 2 Button kılavuzundaki seçili durum, metin etiketi ve tek vurgu kullanımı incelendi. Bu ekranda seçili tuş koyu yeşil dolguyla, düzenlenen yön ise işlem listesinin üzerindeki başlıkla belirtilir. [Fluent 2 Button](https://fluent2.microsoft.design/components/web/react/core/button/usage)

Dört kart imleç menüsüyle aynı artı düzeninde yer alır. Her kartta işlemin simgesi ve adı bulunur. Sağdaki ortak düzenleyici seçilen yönü değiştirir. Uygulama atamasında dosya yolu ve seçim düğmesi görünür. Kayıt ve çeviri izni ayarları alt bölümde yer alır. 100 × 70 birim tuş boyutu, koyu yeşil vurgu ve düzen bu uygulama için seçildi.

## İmleç çevresindeki buzlu cam menüsü

Dört yarı saydam, yuvarlatılmış kartın ortası açıktır. Seçili kart nane yeşiline döner. Her kart yönüne atanmış işlemin simgesini ve kısa adını gösterir. Menü açıldığında arka planın küçük bir örneği belleğe alınır ve kartların içine yumuşatılarak çizilir. Örnek tuş bırakıldığında serbest bırakılır.

## Ekran görüntüsü yan menüsü

Ana kartlar sabit kalır. İki satırlı seçim paneli imlecin bulunduğu monitörde boşluk olan tarafta açılır. Yukarı ok tüm masaüstünü, aşağı ok alan seçimini temsil eder. Seçili satırda yeşil dolgu ve onay işareti birlikte kullanılır. Hareket eşiği ve yön değiştirme kuralları [seçim kodunda](src/gesture_choice.hpp) tanımlıdır.


## CrossSwitch 0.4

Dört yön kartı, ayarlar ve ekran görüntüsü yan paneli aynı cam yüzeyi kullanır.
Seçimde cam kenarı turkuazdan açık maviye ve mora geçer. Koyu dolgu metnin
kontrastını korur. Seçili alt menü satırı ayrıca onay işareti taşır.
Dört parçalı tek renkli işaret Windows simgesine ve arayüzün orta tuşuna işlenir.

## CrossSwitch 0.20

Ayarlar, yön menüsü ve çeviri kutusu aynı koyu mavi yüzeyi ve turkuaz vurguyu kullanır.
Ayarlar yön atamalarını kayıt seçeneklerinden ayırır. Yön kartlarının köşesindeki oklar hareketi gösterir.
Alan seçilirken çerçevenin dışı hafifçe kararır ve boyut, çerçeveye yakın görünür.
Çeviri kutusu başlığı, kaydırılabilir metni ve alt sıradaki işlemleri ayrı alanlarda gösterir.
