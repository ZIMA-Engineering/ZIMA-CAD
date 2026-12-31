# CAM

## Başlamadan önce başlamadan önce

Hesaplanmış stoklar ve hedef Bodies bir bölümde, artı fikstürler gerektiğinde. Mevcut Vücut'ı ulaşmak için devre dışı bırakmak **CAM Create**. Cebi veya kondüktör için, önceki bir yerli profil Sketch hazırlamak.

## Adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım at adımları

1. Select seçin **CAM Create**. Borsaları, hedef ve fikstürleri seçin, sonra kurulumun iş çerçevesini yerleştirin.
2. Aç **Machine Machine Machine** Ve ve **CAM araçları**. Seyahat limitleri, araç geometrisi, kesme koşulları ve iş-origin dengeleme. Gerekli olduğunda, temas ve çene top Sketches ve onların odaklı tarafları tanımlayın **Flashing Sketches**.
3. In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **İşgücü operasyonları**, seçin **Yüz yüzen Add face**, **Ekle cebi ekleyin**, **Ekle Paket Ekle Ekle** veya **Ekle manuel operasyon**. Bir cebi veya kontur için, tıklayın **İşleme profili** Referans alanı ve Ağaçta Önceki Bir Sketch veya View. Aracı, üst ve alt seviyeleri, derinlik artışları, ödenekler, izinler ve araç-path yönlerini ayarlayın. Set Set Set **Adım Over Step over** Bir cebi için; bir konfeksiyon için, seçin **İç içeride** veya **Dışarıdan dış dışında**. Inceleme işlemi siparişi. Editörün editörleri **OK** Kurulum taslağına değişiklikler döndürür; kurulumu onaylayın **OK** Onları taahhüt etmek için.
4. Select seçin **Hesaplamak CAM**. Denetim altına alın **Generic NC programı**Bununla birlikte, ilişkili araç hareketi ve kalan stokları hesapladı.
5. İnceleme çarpışması ve tırnak raporları. Use Use Use Use Use **Export general NC text…** Sadece onun ifade edilen genel program anlamı ile.

## Ne kontrol etmek için

Hesaplamadan sonra, basın **Başlangıç Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start Start** vurguladı NC bloğu ve aracı takip etmek.
**Duraklama** pozisyonu tutar. **Dur Dur Dur Dur Dur** İlk harekete geri döner. Program boyunca veya tek bir hareketi denetlemek için üst kaydırıcıyı sürükleyin. Playback speed, 0.25×'dan 50 ×'a kadar aralıklar. Zaman tahminleri hızlılar ve programlanmış yemler dahil olmak üzere yol uzunluklarını kullanır. Bu, araç değişikliklerini dışlıyor ve ölçüm. Kalan stok, oyun gerisi boyunca son hesaplanan sonucu gösterir.

Bir dönüm kurulumunu gözden geçirmek için, ithalat `Machines/Turning/Two_axis_lathe.prtz` Makine editöründe. Aç `Fixtures/Chucks/Spindle_three_jaw.prtz` Ayrıca, chuck ve üç çeneleri incelemek için ayrı olarak. Her iki örnek de düzenlenebilir. Yerleme manuel ve yolların hesaplanamaz.

Sarı yollar beslemeyi temsil eder; kırmızı yolları hızla hareket eder. Explicit hesaplama kontrolleri makine limitlerini kontrol eder ve süpürülen materyali taklit eder; Sonuç üzerinden adım yeniden hesaplanamaz.

Pocket ve kondüktör üç eksenli, kapalı yerel Sketch bölgelerin 2.5D işlemesi adalar da dahil olmak üzere XY uçağına paralel olarak monte edilir. Bir silindirik düz kesim bölümü gerektirir. Giriş, kesintiye uğratılır ve transferleri kontrol etmeye geri döndürür. **Pat toleransı** Halkalı olmayan eğrilerin yakınlaştırılması; çizgiler ve dairesel yaylar analitik yolları korur.

Sketches'in sıkıştırılması/iletişim bölgeleri ve çene üstü kontrolleri tanımlanıyor. Actual fikstürler ek engeller. Bir fikstür veya dışlama hacmi ile shank kesişim bir çarpışmadır. Çenenin üst ve temas kaybı ayrı uyarılar oluşturur; Kalan geometrik temas yeterli tutma kuvveti kanıtlamıyor. Colliding sonuçları daha sonra bir kurulum için stoklanamaz.

Kurulum Ayarları **İptal** Düzenlenen düzenlemelere uymayan kartlar. Mevcut bir sonucu yeniden açmak tekrar simülasyon yapmaz. Kılavuz operasyonları lineer ve XY dairesel hareket destek. Kontrolcü posta işlemetörler, dönüş, 4/5 eksenli hareket, adaptif / amped giriş, otomatik işholding-library yerleştirme ve keyfi-solid araç dönüştürmesi mevcut değildir. Generic NC ihracat kontrolör hazır makine kodu değildir.

See See See See See See [CAM iş akışı](../../USER_MANUAL.md#first-stage-cam-workflow) Ve ve [Şimdiki profil değirmen kapsamı](../../CAM_BODY_DESIGN.md#profile-milling-stage-2026-11-26).
