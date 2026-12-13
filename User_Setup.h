// TFT_eSPI kutuphanesinin User_Setup.h dosyasi icin ornek ayar.
// ESP32-S3 Zero + CS'siz ST7789 240x240 ekran.
// Kutuphane klasorundeki User_Setup.h icerigini bununla degistirin..

#define ST7789_DRIVER
#define TFT_WIDTH  240
#define TFT_HEIGHT 240

#define TFT_MISO -1     // ekranin MISO bacagi yok
#define TFT_MOSI 2      // ekran SDA
#define TFT_SCLK 1      // ekran SCL
#define TFT_RST  3      // ekran RES
#define TFT_DC   4      // ekran DC
#define TFT_CS   6      // BAGLI DEGIL: ekran CS'siz, kutuphane bos bir pin ister (-1 yazmayin)

#define USE_HSPI_PORT   // S3'te tft.init() cokerse bu satir gerekli

// Sketch'in kullandigi fontlar
#define LOAD_GLCD       // font 1
#define LOAD_FONT2      // font 2
#define LOAD_FONT4      // font 4

#define SPI_FREQUENCY 20000000   // 20 MHz ile baslayin, sorun yoksa artirin

// Not: CS'siz ST7789 ekranlar genelde SPI_MODE3 ister. Ekran siyah kalirsa
// kutuphanenin TFT_SPI_MODE ayarini kontrol edin.
// Arka isik (BLK) bu dosyada ve sketch'te yonetilmez; en basiti BLK'yi dogrudan 3V3'e baglamaktir.
