# IoT Tabanlı Akıllı Hemzemin Geçit ve Trafik Yönetim Sistemi

Bu proje, **ESP32** mikrodenetleyici kullanarak kavşaklardaki yol yoğunluğuna göre trafik ışıklarını dinamik olarak yöneten, **IR sensör** ile tren/engel algılayıp **servo motor** ile bariyeri kontrol eden ve gömülü web sunucusu üzerinden canlı izleme ile uzaktan kontrol sağlayan bir Nesnelerin İnterneti (IoT) uygulamasıdır.

## Proje Amacı
Yoğun kavşaklarda araç sayısı arttığında sabit süreli trafik lambaları yetersiz kalabilmektedir. Bu sistemde yol üzerindeki piezo sensörlerle araç yoğunluğu takip edilerek yoğun yola öncelik verilmekte; aynı zamanda hemzemin geçit güvenliği için tren/engel algılandığında bariyer kapatılarak trafik ışıkları senkronize edilmektedir. Wi-Fi / Access Point desteği sayesinde sistem durumu web arayüzü üzerinden anlık izlenebilmekte ve uzaktan kontrol edilebilmektedir.

## Donanım Bileşenleri ve Pin Bağlantıları
- **Mikrodenetleyici:** ESP32 (`WiFi_AP_STA` modunda çalışır, Port 80 HTTP WebServer)
- **1. Yol Trafik Lambası (Bariyer Yanı):**
  - Kırmızı (`yol1_R`): `GPIO 25`
  - Sarı (`yol1_Y`): `GPIO 26`
  - Yeşil (`yol1_G`): `GPIO 32`
- **2. Yol Trafik Lambaları (2 Paralel Lamba):**
  - Kırmızı (`yol2_R`): `GPIO 33`
  - Sarı (`yol2_Y`): `GPIO 13`
  - Yeşil (`yol2_G`): `GPIO 12`
- **Piezo Sensörler (Araç Sayımı):**
  - 1. Yol Piezo 1 (`pinYol1_P1`): `GPIO 36` (Eşik: `100`)
  - 1. Yol Piezo 2 (`pinYol1_P2`): `GPIO 15` (Eşik: `100`)
  - 2. Yol Piezo 1 (`pinYol2_P1`): `GPIO 35` (Eşik: `75`)
  - 2. Yol Piezo 2 (`pinYol2_P2`): `GPIO 34` (Eşik: `100`)
- **IR Engel / Tren Sensörü (`irPin`):** `GPIO 27` (`IR_AKTIF_LOW = true`)
- **Servo Motor / Bariyer (`servoPin`):** `GPIO 18` (50 Hz, 500–2400 µs; Açık: `180°`, Kapalı: `50°`, Engel sonrası kapalı kalma süresi: `10000 ms` / 10 sn)

## Yazılım ve Kütüphane Bağımlılıkları
- **Geliştirme Ortamı:** Arduino IDE (ESP32 kart paketi kurulu olmalıdır)
- **Kullanılan Kütüphaneler:**
  - `WiFi.h`
  - `WebServer.h`
  - `ESP32Servo.h`

## Kurulum ve Yapılandırma
1. `iot_proje.ino` dosyasını Arduino IDE ile açın.
2. Güvenlik gereği kod içindeki ağ ve AP şifre alanlarını kendi bilgilerinizle güncelleyin (gerçek şifreleri açık depolarda paylaşmayın):
   - `WIFI_SSID` ve `WIFI_PASS`
   - `AP_SSID` ve `AP_PASS`
3. Arduino IDE üzerinden **ESP32** kartını ve ilgili **COM** portunu seçip kodu yükleyin.
4. Seri Monitörü `115200` baud hızında açarak yerel IP adresini veya varsayılan AP (`Akilli_Hemzemin_Gecit`) üzerinden `http://192.168.4.1` adresini kontrol edin.

## Çalışma Mantığı ve Web Dashboard Özellikleri
- **Trafik Karar ve Faz Mantığı:** Varsayılan normal faz süresi `15000 ms` (15 sn), minimum yeşil süre `4000 ms` (4 sn), sarı geçiş süresi `1000 ms` (1 sn) olarak tanımlanmıştır. 1. yolda toplam araç sayısı `> 4` ve 2. yolda `> 2` olduğunda ilgili yola yeşil önceliği verilir. Piezo okumaları yalnızca ilgili yol kırmızı (`'R'`) iken ve servo hareketinden `800 ms` titreşim koruma süresi geçtikten sonra yapılır.
- **Hemzemin Geçit Akışı:** IR sensör engel algıladığında bariyer `50°` konumuna kapanır, 1. yol kırmızı ve 2. yol yeşil olacak şekilde ayarlanır; engel kalktıktan `10` saniye sonra otomatik olarak `180°` açık konuma döner.
- **Web Arayüzü ve Endpoint'ler:**
  - `/`: Canlı web dashboard arayüzü (250 ms aralıkla durum güncelleme)
  - `/api/status`: Sensör, sayaç, yoğunluk, mod, tren geçiş sayısı, eşik, faz süresi ve olay günlüğü JSON çıktısı
  - `/cmd`: Bariyer modu (`kapat`, `ac`, `oto`), sayaç sıfırlama (`reset=1`), öncelik fark eşiği (`esik`) ve normal faz süresi (`faz`) komutları

## Test Yöntemi
1. **Normal Faz ve Sarı Geçiş Testi:** Sistemi çalıştırıp 1. ve 2. yol ışıklarının dönüşümlü değişimini ve 1 saniyelik sarı geçişleri gözlemleyin.
2. **Yoğunluk Önceliği Testi:** Kırmızı yoldaki piezo sensörleri tetikleyerek sayaç artışını ve `> 4` (1. yol) ile `> 2` (2. yol) eşikleri aşıldığında yeşil ışığa geçişi doğrulayın.
3. **Tren ve Bariyer Testi:** IR sensör (Pin 27) önüne engel koyarak bariyerin kapandığını, olay günlüğüne kayıt düştüğünü ve engel kalktıktan 10 saniye sonra otomatik açıldığını kontrol edin.
4. **Dashboard Kontrol Testi:** Web arayüzünden manuel bariyer butonlarını, faz/eşik kaydırıcılarını ve sayaç sıfırlama butonunu test edin.
