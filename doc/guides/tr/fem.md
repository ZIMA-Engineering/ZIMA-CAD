# FEM

## Başlamadan önce başlamadan önce

Bir bölümde hesaplanmış sağlam bir vücut hazırlayın ve uygun malzeme özelliklerini tayin edin. Desteklenen fiziksel modeli eşleşen bir analiz seçin.

## Adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım adım at adımları

1. Aç **Simülasyonlar** → FEM → **Katı FEM oluşturun** Ağaçta. Kaynak Vücut ve analizini seçin, sonra doğrulayın **OK**.
2. Onun koşullarını tanımlayın: mekanik bir durum için mekanik kısıtlamalar, kuvvetler veya baskı; ısı iletimi için termal koşullar destekledi.
3. Explicitly, hacim ağını oluşturur. Çözüm çözmeden önce ağ teşhisleri.
4. FEM panelindeki uygun analiz düğmesine tıklayın: **Linear statiks**, **Steady-state termal analiz**, **Termal-mekanik analiz**.
5. Yer değiştirme, stres veya sıcaklık sonuçları geçerli olarak seçin. Inspect extrema ve ölçüm noktaları yerleştirdi; ağ rafinerisi sonrası sonuçları karşılaştır.

## Ne kontrol etmek için

Mekanik analiz küçük konumlama izotropic line-elastic statiks. Termal analiz sürekli devletli. Seçmeli termal genişleme tek yönlü küçük-strain darbesidir; birleşik mod da kuvvet ve baskı içerir.

Deformasyon magnification, görüntüyü değiştirir, hesaplanan yer değiştirme değil. Animation statik bir vakayı gösteriyor, dinamikler değil. İletişim, plastiklik, geçici ısıtma ve sıcaklık bağımlı özellikleri bu kapsamın dışındadır.

Edit, girişler değiştiğinde özellikleri ve yeniden hesaplayın. Yerli tasarruf, desteklenen FEM tanımlarını ve ölçüm referanslarını korur. Başarılı bir ağ veya çözücü tek başına çalışır mühendislik doğruluğu göstermez.

See See See See See See [FEM yetenekleri ve sınırları](../../FEM_STATUS.md).

[FEM](assembly-fem.md)

<a id="warren"></a>

## İki çizerden bir truss köprüsü

Aç [Warren-12m .prtz](../../../examples/fem/Warren-12m.prtz). Under under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under **FEM** Ağaçta, çift tıkla **Trus 1** ve seçin **Hesaplama**.

**Yeni üye FEM** Bağımsız bir çalışma ekler. Bakış veya ağaçta, onu seçmek ve onu düzenlemek için bir öğeye tıklayın. Ortak türü bir düğüm ve destek, kuvvet veya sembolü üzerine anlayın. Doğru üyeler pinlenmiş eklemlerle başlar. Sadece bu üyeyi düzenlemek için bir bölüm açın.


Bir üyeye aksiyel kuvvet ve ortalama aksiyel stresini okumak için tıklayın σ = N/A. A artı işareti gerginlik anlamına gelir, eksi bir işaret sıkıştırma anlamına gelir ve 0 negable oksidatif güç anlamına gelir. Yer değiştirme ve tepki okumak için bir node tıklayın.

13 düğüm ve 23 üye her biri 10 kN'in beş aşağı yükünü taşır. Her dikey reaksiyon 25 kN olduğunu kontrol etmek için 1 ve 13 düğümleri tıklayın. aksiyel stres bükmeyi dışlar.

Use Use Use Use Use **Göster deformasyon** Ve ve **Orijinal şekli** İki şekli karşılaştırmak için. In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **Deformasyon oyuncusu**Ancak, gerçek yer değiştirmeler için ölçek 1'e ayarlayın. Playback bir statik sonucu ortaya çıkarır. Güçler hesaplanan yükte kalır.

3D'deki chord veya diagonal'ı tüm çizerini seçmek için. Bir vücutta tüm çizerleri bir vücut için geçiş. Onayla **OK**. Select seçin **Nodal desteği** veya **Force Force Force** Ve bir node tıklayın. Özelliklerini kendi özellikleri ile ayarlamak için bir üyeye tıklayın **Üye Bölüm**. Bir an uygulamak için, etkinleştirin **3D katı eklemlerle çerçeve** Çalışmayı oluştururken.

Under under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under Under **Nodal desteği**, seçin **Pinned destek** Node 1. Node 13'te seçim **Roller destek** ve ayarlayın **Kaymak yön** X. Bu ücretsiz X ve tüm rotasyonlar Y ve Z'yi kısıtlarken **Özel kısıtlamalar** Diğer kombinasyonlar için.


Enter kısıtlama, N, E in MPa ve alan A'da mm2 kısıtlamalar. Bir XY truss için tüm düğümlerde P. Uzaylı bir model için gerçek kısıtlamaları kullanın. Pin-jointed üyeleri sadece aksiyel kuvvet taşırlar. Onayla **OK** Belgeyi girişleri ve sembolü görünürlüğü tutmak için kurtarın. Tekrar tekrar tekrar hesaplayın.

### Bir kütüphane bölümü imzalamak

Select seçin **Assign Bölüm** Bir Bölüm veya Assembly. 3D görünümünde birkaç üyeye tıklayın. Bir üye kaldırmak için tekrar tıklayın. Use Use Use Use Use **Profil seçin…** Mühendislik masalarından bir bölüm açmak için. ZIMA-CAD ilk bedenin ilk çizeri okur. Hatlar, yaylar veya çevreler tarafından sınırlanmış tek bir kapalı alanı kullanın. Delikler desteklenmektedir.

Turquoise, üye orta noktalarında axes üzerindeki sentoidleri ile oturmaktadır. Enter açısı veya ±90° kullanır. Bir çerçeve için, mm4'deki bölüm masasından gelen torsion sabit J'ye girin. İnertia Alanı ve ana anları eski çizildikten sonra gelir. E ve G değişmeden kalır. **OK** Çalışma ile satırları ve açılarını kurtarın. Çift tıkla onu daha sonra döndürmek için bir taslak. **Show bölümler** Çizgileri kapat veya kapalı. Bölgeyi veya inertia anlarını analiz etmek, bu profili manuel olarak detaches.

### Curved üyeleri

Çizimte bir dairesel ark seçin. ZIMA-CAD, sert 3D çerçevesini sağlar ve arkı analiz için kısa düz elementlere ayırır. Bağlantılı ortaklar arasındaki her yer bir üye olarak seçilir. Bölüm Tangent'ı takip ediyor. Onu orta-arc'de döndürün. Çözülmüş bir ark seçtiğinizde N ve N/A orta noktaya işaret ediyor. Bu değerler eğri boyunca değişebilir ve bükme stresi dışlayabilir. Bu seri üyeleri bölüm derinliğine göre büyük bir viraj yarıçapla kullanın.

<a id="frame"></a>

## Bir anda kimsede uygulayın

Köprünün bir kopyasında, açık **Çalışma ayarları…** ve etkinleştirin **3D katı eklemlerle çerçeve**. Mevcut eskileri tutun. Çalışmasın yükleri, desteği ve bölümlerini açıklayın. Select seçin **Frekans destekli destek** Node 1. Seç **Şimdi**Ancak, Node 3'e tıklayın ve Mz'de 100 N·m için Mz'da 100.000'e gir.Şu anda tersine çevirmek için işareti geri alın.


In in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in in **Üye Bölüm**E, A, G, Iy, Iz, torsion sabit J ve bölüm açısı. Varsayılanler sağlam bir meydan ve  The = 0.3. Değişen tek başına diğer özellikleri değişmeden bırakır.

Select seçin **Hesaplama**. Radians ve reaksiyon anlarında rotasyonlar için bir node tıklayın RM in global axes. Son anları için bir üyeye tıklayın M1 ve M2 yerel eksenlerinde. Girişleri tutmak için Bölüm veya Meclis'i kurtarın.
