// AI Defter: ESP32-S3 Zero + ST7789 + encoder ile cevrimdisi cep defteri
// Gerekli kutuphane: TFT_eSPI (ESP32 Arduino Core 3.x)
// Wi-Fi bilgisi ayar.h dosyasindan okunur (ayar.h.ornek dosyasini kopyalayin)

#if __has_include("ayar.h")
#include "ayar.h"
#else
#error "ayar.h bulunamadi: ayar.h.ornek dosyasini ayar.h adiyla kopyalayip sifrenizi yazin"
#endif
static_assert(sizeof(WIFI_SIFRE) >= 9, "WIFI_SIFRE en az 8 karakter olmali");

#include <WiFi.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <TFT_eSPI.h>

#define PIN_CLK 11
#define PIN_DT  12
#define PIN_SW  13
#define MAXNOT  50           // RAM'de tutulan son not sayisi
#define MAXDOSYA 200000      // defter dosyasi en fazla ~200 KB

WebServer web(80);
Preferences prefs;
TFT_eSPI tft = TFT_eSPI();

String notlar[MAXNOT];       // son notlar, 0 = en eski ("zaman|not")
int nn = 0;
String liste[MAXNOT];        // ekranda gosterilen liste, 0 = en yeni (normal ya da arama sonucu)
int ln = 0;
String aramaq = "";          // doluysa liste bir arama sonucudur
bool detay = false, klavye = false, wifiAcik = false, yenile = true;
String yazi = "";            // klavyede yazilan metin
int secili = 0, kc = 0;      // listede / klavyede secili oge
volatile int32_t pos = 0;    // encoder ham adim sayaci
int32_t base = 0;            // secimi sifirlamak icin referans adim
String satirlar[60];         // acik notun ekrana sigan satirlara bolunmus hali
int sn = 0;                  // satir sayisi
int dkay = 0;                // detay gorunumunde ilk gorunen satir

// Klavye tuslari: 40 karakter + 6 ozel tus
const char harf[] = "abcdefghijklmnopqrstuvwxyz.,?-0123456789";
const char *ozel[6] = {"SIL", "BOS", "ARA", "EKLE", "WIFI", "IPTAL"};
const int KT = 46;

int mod(int a, int n) { return ((a % n) + n) % n; }   // negatif sayida da basa sarar

// Encoder durum tablosu: donus yonunu bulur, sicramayi eler
static const int8_t tablo[16] = {0,-1,1,0, 1,0,0,-1, -1,0,0,1, 0,1,-1,0};
void IRAM_ATTR encIsr() {
  static uint8_t eski = 0;
  eski = ((eski << 2) | (digitalRead(PIN_CLK) << 1) | digitalRead(PIN_DT)) & 0x0F;
  pos += tablo[eski];
}

// Ekran Turkce harfleri cizemez: ASCII'ye cevir (dosyada orijinal kalir)
String asciiYap(String s) {
  const char *a[] = {"ç","ğ","ı","ö","ş","ü","Ç","Ğ","İ","Ö","Ş","Ü"};
  const char *b[] = {"c","g","i","o","s","u","C","G","I","O","S","U"};
  for (int i = 0; i < 12; i++) s.replace(a[i], b[i]);
  return s;
}
// Arama icin: Turkce harfleri ve buyuk/kucuk farkini yok sayar ("sarj" = "şarj")
String norm(String s) { s = asciiYap(s); s.toLowerCase(); return s; }

// Notu ekrana sigan satirlara boler: 34 karakterde bosluktan keser, bosluk yoksa kelimeyi ortadan boler
void metniBol(String s) {
  sn = 0;
  s.replace("|", "\n");                            // zaman ile not ayri satirda baslasin
  int bas = 0;
  while (bas <= (int)s.length() && sn < 60) {
    int son = s.indexOf('\n', bas);
    if (son < 0) son = s.length();
    String p = s.substring(bas, son);
    while (p.length() > 34 && sn < 60) {
      int k = p.lastIndexOf(' ', 34);
      if (k <= 0) k = 34;
      satirlar[sn++] = p.substring(0, k);
      p = p.substring(k);
      p.trim();                                    // bastaki boslugu at
    }
    if (sn < 60) satirlar[sn++] = p;
    bas = son + 1;
  }
}

String htmlKacir(String s) {
  s.replace("&", "&amp;"); s.replace("<", "&lt;"); s.replace(">", "&gt;");
  return s;
}

void notEkleRam(const String &satir) {
  if (nn < MAXNOT) notlar[nn++] = satir;
  else { for (int i = 1; i < MAXNOT; i++) notlar[i - 1] = notlar[i]; notlar[MAXNOT - 1] = satir; }
}

void notlariYukle() {
  nn = 0;
  if (!LittleFS.exists("/defter.txt")) return;
  File d = LittleFS.open("/defter.txt", "r");
  while (d.available()) {
    String s = d.readStringUntil('\n'); s.trim();
    if (s.length()) notEkleRam(s);
  }
  d.close();
}

void ekle(String zaman, String not_) {
  not_.replace("|", " "); not_.replace("\n", " "); not_.replace("\r", " ");
  not_.trim();
  zaman.replace("|", " ");
  if (not_.length() == 0) return;
  if (LittleFS.exists("/defter.txt")) {                     // dosya dolduysa yeni kayit almayiz
    File k = LittleFS.open("/defter.txt", "r");
    size_t boy = k.size(); k.close();
    if (boy > MAXDOSYA) return;
  }
  String satir = zaman + "|" + not_;
  File d = LittleFS.open("/defter.txt", "a");               // "a": sona ekler, eskiler silinmez
  d.println(satir);
  d.close();
  notEkleRam(satir);
  prefs.putUInt("say", prefs.getUInt("say", 0) + 1);        // toplam kayit sayaci
}

// Normal gorunum: son notlar, en yeni ustte
void gorunumNormal() {
  ln = 0; aramaq = "";
  for (int i = nn - 1; i >= 0; i--) liste[ln++] = notlar[i];
}

// Arama gorunumu: dosyanin TAMAMINI tarar, eslesenlerden son 50'yi en yeni ustte gosterir
void gorunumAra(String q) {
  String qn = norm(q);
  String tmp[MAXNOT]; int tn = 0;
  if (LittleFS.exists("/defter.txt")) {
    File d = LittleFS.open("/defter.txt", "r");
    while (d.available()) {
      String s = d.readStringUntil('\n'); s.trim();
      if (s.length() == 0 || norm(s).indexOf(qn) < 0) continue;
      if (tn < MAXNOT) tmp[tn++] = s;
      else { for (int i = 1; i < MAXNOT; i++) tmp[i - 1] = tmp[i]; tmp[MAXNOT - 1] = s; }
    }
    d.close();
  }
  ln = 0; aramaq = q;
  for (int i = tn - 1; i >= 0; i--) liste[ln++] = tmp[i];
}

// ---- Wi-Fi: internet yok, cihaz kendi aginI acar; sadece gerektiginde ----
void wifiAc() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(WIFI_ADI, WIFI_SIFRE);
  web.begin();
  wifiAcik = true;
}
void wifiKapat() {
  web.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_OFF);
  wifiAcik = false;
}

// ---- Telefon sayfalari ----
String ust() {
  return String(R"rawliteral(<!doctype html><html><head><meta charset=utf-8>
<meta name=viewport content='width=device-width,initial-scale=1'>
<style>body{font-family:sans-serif;margin:14px}input,button{font-size:18px;padding:10px;width:100%;box-sizing:border-box;margin:4px 0}li{margin:8px 0}</style>
</head><body><h2>AI Defter</h2>)rawliteral");
}

void anaSayfa() {
  String h = ust();
  // Gonderirken telefonun tarih-saatini gizli alana yazar (cihazda saat olmadigi icin)
  h += R"rawliteral(<form method=post action=/ekle onsubmit='document.getElementById("z").value=new Date().toLocaleString("tr-TR",{day:"2-digit",month:"2-digit",hour:"2-digit",minute:"2-digit"})'>
<input type=hidden name=z id=z><input name=n placeholder='Bilgi / not' autofocus><button>Kaydet</button></form>
<form action=/ara><input name=q placeholder='Ara (orn: esp32)'><button>Ara</button></form><h3>Son kayitlar</h3><ul>)rawliteral";
  for (int i = nn - 1; i >= 0 && i >= nn - 20; i--) {
    String s = notlar[i]; s.replace("|", " - ");
    h += "<li>" + htmlKacir(s) + "</li>";
  }
  h += R"rawliteral(</ul><form method=post action=/sil onsubmit='return confirm("Tum kayitlar silinsin mi?")'><button style='background:#c33;color:#fff'>Tum kayitlari sil</button></form></body></html>)rawliteral";
  web.send(200, "text/html; charset=utf-8", h);
}

void webAra() {
  String q = norm(web.arg("q"));
  String h = ust() + "<p><a href=/>Geri</a></p><h3>Sonuclar: " + htmlKacir(q) + "</h3><ul>";
  int bulunan = 0;
  if (q.length() > 0 && LittleFS.exists("/defter.txt")) {
    File d = LittleFS.open("/defter.txt", "r");
    while (d.available() && bulunan < 30) {
      String s = d.readStringUntil('\n'); s.trim();
      if (norm(s).indexOf(q) >= 0) { s.replace("|", " - "); h += "<li>" + htmlKacir(s) + "</li>"; bulunan++; }
    }
    d.close();
  }
  if (bulunan == 0) h += "<li>Bulunamadi</li>";
  h += "</ul></body></html>";
  web.send(200, "text/html; charset=utf-8", h);
}

void yonlendir() { web.sendHeader("Location", "/"); web.send(303); }
void ekleIstek() {
  ekle(web.arg("z"), web.arg("n"));
  if (aramaq.length() == 0) gorunumNormal();
  yenile = true;
  yonlendir();
}
void silIstek() {
  LittleFS.remove("/defter.txt");
  nn = 0; secili = 0; detay = false;
  prefs.putUInt("say", 0);
  gorunumNormal();
  base = pos >> 2; yenile = true;
  yonlendir();
}

// ---- Ekran ----
void ekranListe() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_CYAN);
  String b = aramaq.length() ? "ARA " + asciiYap(aramaq) : "DEFTER " + String(nn);
  if (b.length() > 13) b = b.substring(0, 13);
  tft.drawString(b, 6, 4, 4);
  tft.setTextColor(wifiAcik ? TFT_YELLOW : TFT_DARKGREY);
  tft.drawString(wifiAcik ? "WiFi acik: 192.168.4.1" : "WiFi kapali  |  uzun bas: klavye", 6, 32, 1);
  if (ln == 0) {
    tft.setTextColor(TFT_WHITE);
    tft.drawString(aramaq.length() ? "Bulunamadi" : "Kayit yok, klavyeden ekle", 6, 100, 2);
    return;
  }
  if (detay) {                                    // secili notun tamami, kaydirmali
    tft.setTextColor(TFT_WHITE);
    for (int i = 0; i < 11; i++) {                // ekrana 11 satir sigar
      int j = dkay + i;
      if (j >= sn) break;
      tft.drawString(satirlar[j], 6, 52 + i * 16, 2);
    }
    if (sn > 11) {                                // sagda kaydirma cubugu
      int bh = max(10, 176 * 11 / sn);
      int by = 52 + (176 - bh) * dkay / (sn - 11);
      tft.drawRect(235, 52, 4, 176, TFT_DARKGREY);
      tft.fillRect(235, by, 4, bh, TFT_CYAN);
    }
    return;
  }
  int sayfa = secili / 8;                         // bir ekranda 8 satir
  for (int r = 0; r < 8; r++) {
    int i = sayfa * 8 + r;
    if (i >= ln) break;
    int y = 50 + r * 23;
    if (i == secili) tft.fillRect(0, y - 2, 240, 22, TFT_DARKGREEN);
    String s = asciiYap(liste[i]); s.replace("|", " ");
    if (s.length() > 36) s = s.substring(0, 35) + "~";
    tft.setTextColor(i == secili ? TFT_WHITE : TFT_LIGHTGREY);
    tft.drawString(s, 4, y, 2);
  }
}

// tam=true: ekrani bastan cizer; false: sadece degisen bolgeleri yeniler (titremesin)
void ekranKlavye(bool tam) {
  if (tam) tft.fillScreen(TFT_BLACK);
  tft.fillRect(1, 1, 238, 30, TFT_BLACK);
  tft.drawRect(0, 0, 240, 32, TFT_DARKGREY);
  String g = yazi;
  if (g.length() > 26) g = g.substring(g.length() - 26);
  tft.setTextColor(TFT_WHITE);
  tft.drawString(g + "_", 4, 8, 2);
  for (int i = 0; i < 40; i++) {                  // 10 sutun x 4 satir harf tuslari
    int x = (i % 10) * 24, y = 40 + (i / 10) * 28;
    tft.fillRect(x, y, 23, 26, i == kc ? TFT_DARKGREEN : TFT_BLACK);
    tft.drawRect(x, y, 23, 26, TFT_DARKGREY);
    char buf[2] = {harf[i], 0};
    tft.setTextColor(TFT_WHITE);
    tft.drawString(buf, x + 8, y + 5, 2);
  }
  for (int j = 0; j < 6; j++) {                   // alt satir: ozel tuslar
    int x = j * 40, y = 152;
    tft.fillRect(x, y, 39, 26, kc == 40 + j ? TFT_DARKGREEN : TFT_BLACK);
    tft.drawRect(x, y, 39, 26, TFT_ORANGE);
    tft.setTextColor(TFT_ORANGE);
    tft.drawString(ozel[j], x + 4, y + 9, 1);
  }
  tft.fillRect(0, 186, 240, 54, TFT_BLACK);
  tft.setTextColor(wifiAcik ? TFT_YELLOW : TFT_DARKGREY);
  tft.drawString(wifiAcik ? "WiFi: ACIK" : "WiFi: kapali", 6, 190, 2);
  tft.setTextColor(TFT_DARKGREY);
  tft.drawString("bas: sec   uzun bas: iptal", 6, 214, 2);
}

void klavyeAc() { klavye = true; yazi = ""; base = pos >> 2; kc = 0; yenile = true; }
void klavyeKapat() { klavye = false; base = pos >> 2; secili = 0; detay = false; yenile = true; }

void kisaBasma() {
  if (klavye) {
    if (kc < 40) {
      if (yazi.length() < 60) yazi += harf[kc];
    } else {
      switch (kc - 40) {
        case 0: if (yazi.length()) yazi.remove(yazi.length() - 1); break;           // SIL
        case 1: if (yazi.length() < 60) yazi += ' '; break;                          // BOS
        case 2: yazi.trim(); if (yazi.length()) { gorunumAra(yazi); klavyeKapat(); } break;   // ARA
        case 3: yazi.trim(); if (yazi.length()) { ekle("--", yazi); gorunumNormal(); klavyeKapat(); } break;  // EKLE (cihazda saat yok, zaman "--")
        case 4: if (wifiAcik) wifiKapat(); else wifiAc(); break;                     // WIFI
        case 5: gorunumNormal(); klavyeKapat(); break;                               // IPTAL
      }
    }
    yenile = true;
  } else if (ln > 0) {
    detay = !detay;                               // secili notu tam goster / listeye don
    if (detay) { dkay = 0; metniBol(asciiYap(liste[secili])); }
    else base = (pos >> 2) - secili;              // listeye donunce ayni not secili kalsin
    yenile = true;
  }
}

void uzunBasma() {
  if (klavye) { gorunumNormal(); klavyeKapat(); }   // klavyede uzun basis = iptal
  else klavyeAc();
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_CLK, INPUT_PULLUP);
  pinMode(PIN_DT, INPUT_PULLUP);
  pinMode(PIN_SW, INPUT_PULLUP);                  // basilinca LOW
  attachInterrupt(PIN_CLK, encIsr, CHANGE);
  attachInterrupt(PIN_DT, encIsr, CHANGE);

  tft.init();
  tft.setRotation(0);
  tft.setTextDatum(TL_DATUM);

  LittleFS.begin(true);
  prefs.begin("defter", false);
  notlariYukle();
  gorunumNormal();

  WiFi.mode(WIFI_OFF);                            // cevrimdisi basla; klavyedeki WIFI tusuyla acilir
  web.on("/", anaSayfa);
  web.on("/ekle", HTTP_POST, ekleIstek);
  web.on("/ara", webAra);
  web.on("/sil", HTTP_POST, silIstek);
}

void loop() {
  if (wifiAcik) web.handleClient();               // telefondan gelen istekleri isler

  int adim = pos >> 2;                            // bir tik = 4 ham adim; yon ters gelirse adim = -(pos >> 2)
  static int sonAdim = 0;
  if (klavye) {
    int k = mod(adim - base, KT);
    if (k != kc) { kc = k; yenile = true; }
  } else if (detay) {                             // not acikken cevirmek metni kaydirir (basta ve sonda durur)
    int fark = adim - sonAdim;
    if (fark) { dkay = constrain(dkay + fark, 0, max(0, sn - 11)); yenile = true; }
  } else if (ln > 0) {
    int s = mod(adim - base, ln);
    if (s != secili) { secili = s; yenile = true; }
  }
  sonAdim = adim;

  // Kisa / uzun basis ayrimi: birakinca sureye bakar (40 ms alti = buton sicramasi, yok sayilir)
  static bool eskiSw = HIGH;
  static uint32_t t0 = 0;
  bool sw = digitalRead(PIN_SW);
  if (eskiSw == HIGH && sw == LOW) t0 = millis();
  if (eskiSw == LOW && sw == HIGH) {
    uint32_t d = millis() - t0;
    if (d >= 700) uzunBasma();
    else if (d > 40) kisaBasma();
  }
  eskiSw = sw;

  static bool oncekiK = false;
  if (yenile) {
    yenile = false;
    if (klavye) ekranKlavye(!oncekiK);
    else ekranListe();
    oncekiK = klavye;
  }
}
