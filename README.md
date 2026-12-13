# AI Defter

ESP32-S3 Zero ve ST7789 ekranla yapılmış, **tamamen çevrimdışı** bir cep defteri. Notlar cihazın kendi flash belleğinde saklanır, internete ya da buluta hiçbir şey gönderilmez.

## Özellikler

- Encoder ile ekranda gezinme ve ekran klavyesi ile cihaz üzerinden not yazma
- Notlar içinde arama (Türkçe harf ve büyük/küçük harf farkı yok sayılır)
- Uzun notları satır satır kaydırarak okuma
- İsteğe bağlı telefon bağlantısı: cihaz kendi Wi-Fi ağını açar, telefondan not eklenir (internet gerekmez)
- Tüm kayıtları tek dokunuşla silme

## Donanım

| Parça | Adet |
|---|---|
| ESP32-S3 Zero | 1 |
| ST7789 240x240 SPI ekran (CS'siz, 7 bacaklı modül) | 1 |
| Rotary encoder (KY-040 / HW-040) | 1 |

## Bağlantılar

| Parça | Bacak | S3 pini |
|---|---|---|
| ST7789 | SCL | GPIO1 |
| | SDA | GPIO2 |
| | RES | GPIO3 |
| | DC | GPIO4 |
| | BLK | GPIO5 veya 3V3 (arka ışık) |
| | VCC / GND | 3V3 / GND |
| Encoder | CLK | GPIO11 |
| | DT | GPIO12 |
| | SW | GPIO13 |
| | `+` / GND | 3V3 / GND |

- Ekran CS'siz olduğu için `User_Setup.h` içinde bağlı olmayan **GPIO6** sahte CS olarak tanımlanır. Bu pine hiçbir şey bağlamayın.
- Encoder'ın `+` pinini **3V3'e** bağlayın, 5V'a değil.
- Sketch arka ışık pinini sürmez. En basiti BLK'yi doğrudan 3V3'e bağlamaktır.

## Kurulum

1. Arduino IDE'ye **ESP32 Arduino Core 3.x** ve **TFT_eSPI** kütüphanesini kurun.
2. `User_Setup.h.ornek` dosyasının içeriğini TFT_eSPI kütüphane klasöründeki `User_Setup.h` içine uygulayın.
3. `ayar.h.ornek` dosyasını `ayar.h` adıyla kopyalayıp Wi-Fi şifrenizi yazın (en az 8 karakter). `ayar.h` repoya yüklenmez.
4. Klasör adı ile `.ino` dosya adı aynı olmalı (`ai-defter/ai-defter.ino`).
5. Kartı seçin: **ESP32S3 Dev Module**, USB CDC On Boot: Enabled. Yükleyin.

## Kullanım

| Hareket | Listede | Klavyede |
|---|---|---|
| Encoder'ı çevir | Notlar arasında gez | Tuş seç |
| Kısa bas | Notu aç / kapat | Tuşa bas |
| Not açıkken çevir | Metni kaydır | |
| Uzun bas (0.7 sn) | Klavyeyi aç | İptal |

Klavyedeki özel tuşlar: `SIL`, `BOS`, `ARA`, `EKLE`, `WIFI`, `IPTAL`.

### Telefondan not eklemek

1. Klavyede `WIFI` tuşuna basın.
2. Telefonda **AI-Defter** ağına bağlanın ("internet yok" uyarısı normaldir).
3. Tarayıcıda `http://192.168.4.1` adresini açın.
4. Tekrar `WIFI` tuşuyla ağı kapatabilirsiniz. Cihaz varsayılan olarak Wi-Fi kapalı açılır.

## Sınırlar

- Ekran Türkçe karakterleri (ç, ğ, ı, ö, ş, ü) çizemez, ekranda ASCII karşılıkları görünür. Dosyada orijinal metin saklanır.
- Defter dosyası yaklaşık 200 KB ile sınırlıdır (`MAXDOSYA`). Dolunca yeni kayıt alınmaz.
- Cihazın saati yoktur. Telefondan eklenen notlar telefonun saatini taşır, klavyeden eklenenlerde tarih `--` yazar.
- Wi-Fi bağlantısı parola ile korunur ama ağa bağlanan herkes defteri görebilir. Varsayılan şifreyi mutlaka değiştirin.

## Lisans

MIT, ayrıntılar için `LICENSE` dosyasına bakın.
