#include <WiFi.h>
#include <WebServer.h>
#include <ESP32Servo.h>

// ============================================================
// 1. WI-FI AYARLARI (GitHub'a yuklerken sifreyi gizleyiniz)
// ============================================================
const char* WIFI_SSID = "wifi";
const char* WIFI_PASS = "wifi_sifre";

// Yedek yerel ag (AP):
const char* AP_SSID = "Akilli_Hemzemin_Gecit";
const char* AP_PASS = "12345678";

WebServer server(80);

// ============================================================
// 2. DONANIM PINLERI VE MODUL AYARLARI
// ============================================================
const bool ORTAK_ANOT = false;

// IR Sensor: Engel gorunce LOW veriyorsa true, HIGH veriyorsa false yap
const bool IR_AKTIF_LOW = true;
const int irPin = 27;

const int servoPin = 18;
const int bariyerAcikAci = 180;
const int bariyerKapaliAci = 50;
const unsigned long kapaliKalmaMs = 10000;

// 1. Yol Trafik Lambasi (Bariyer yani: 32, 25, 26)
const int yol1_R = 25;
const int yol1_Y = 26;
const int yol1_G = 32;

// 2. Yol Trafik Lambalari (2 paralel lamba: 33, 12, 13)
const int yol2_R = 33;
const int yol2_Y = 13;
const int yol2_G = 12;

// Piezo Sensorler
const int pinYol1_P1 = 36;
const int pinYol1_P2 = 15;
const int esikYol1_P1 = 100;
const int esikYol1_P2 = 100;

const int pinYol2_P1 = 35;
const int pinYol2_P2 = 34;
const int esikYol2_P1 = 75;
const int esikYol2_P2 = 100;

// ============================================================
// 3. MAKET KAPASITESI, ZAMANLAMA VE KONTROL DEGISKENLERI
// ============================================================
const int kapasiteYol1 = 6;
const int kapasiteYol2 = 4;

// Yogunluk esikleri: 1. yol > 4 arac, 2. yol > 2 arac
const int yogunlukEsikYol1 = 4;
const int yogunlukEsikYol2 = 2;

const unsigned long beklemeMs = 350;
const unsigned long tepePencereMs = 30;
const unsigned long sariSureMs = 1000;
const unsigned long servoTitresimKorumaMs = 800;
unsigned long normalFazSureMs = 15000;
const unsigned long minYesilSureMs = 4000;
int farkSiniri = 2;

int sayacYol1_P1 = 0, sayacYol1_P2 = 0;
int sayacYol2_P1 = 0, sayacYol2_P2 = 0;
unsigned long sonZamanYol1_P1 = 0, sonZamanYol1_P2 = 0;
unsigned long sonZamanYol2_P1 = 0, sonZamanYol2_P2 = 0;
unsigned long servoSonHareketZamani = 0;

Servo bariyerServo;
bool bariyerKapali = false;
bool trenAlgilandi = false;
int irHamDeger = HIGH;
unsigned long kapanmaZamani = 0;
unsigned long toplamTrenGecisi = 0;

// 0 = Otomatik (Sensor), 1 = Manuel Kapali, 2 = Manuel Acik
int bariyerModu = 0;

bool yol1NormalYesil = true;
unsigned long fazBaslangicZamani = 0;
unsigned long sonYesilGecisZamani = 0;

char aktifYol1 = 'G', hedefYol1 = 'G';
bool sariGecisYol1 = false;
unsigned long sariBaslangicYol1 = 0;

char aktifYol2 = 'R', hedefYol2 = 'R';
bool sariGecisYol2 = false;
unsigned long sariBaslangicYol2 = 0;

const int MAX_LOG = 8;
String olayGunlugu[MAX_LOG];

void bariyerDurumUygula(bool kapat, unsigned long simdi) {
  bariyerKapali = kapat;
  servoSonHareketZamani = simdi;
  bariyerServo.write(kapat ? bariyerKapaliAci : bariyerAcikAci);
  if (!kapat) {
    fazBaslangicZamani = simdi;
  }
}

void logEkle(String mesaj) {
  unsigned long sn = millis() / 1000;
  unsigned long dk = sn / 60;
  sn = sn % 60;
  char zamanStr[16];
  sprintf(zamanStr, "[%02lu:%02lu] ", dk, sn);
  String kayit = String(zamanStr) + mesaj;

  for (int i = MAX_LOG - 1; i > 0; i--) {
    olayGunlugu[i] = olayGunlugu[i - 1];
  }
  olayGunlugu[0] = kayit;
  Serial.println(kayit);
}

void ledYaz(int pin, bool acik) {
  if (ORTAK_ANOT) {
    digitalWrite(pin, acik ? LOW : HIGH);
  } else {
    digitalWrite(pin, acik ? HIGH : LOW);
  }
}

void birYoluYak(int pinR, int pinY, int pinG, char renk) {
  ledYaz(pinR, renk == 'R');
  ledYaz(pinY, renk == 'Y');
  ledYaz(pinG, renk == 'G');
}

void yol1SayacSifirla() {
  sayacYol1_P1 = 0;
  sayacYol1_P2 = 0;
}

void yol2SayacSifirla() {
  sayacYol2_P1 = 0;
  sayacYol2_P2 = 0;
}

int yogunlukYuzdeHesapla(int aracSayisi, int maxKapasite) {
  if (maxKapasite <= 0) return 0;
  int yuzde = (aracSayisi * 100) / maxKapasite;
  if (yuzde < 0) yuzde = 0;
  if (yuzde > 100) yuzde = 100;
  return yuzde;
}

String yogunlukSeviyesiHesapla(int aracSayisi, int maxKapasite) {
  if (aracSayisi <= 0) return "DUSUK";
  float oran = (float)aracSayisi / (float)maxKapasite;
  if (oran < 0.5f) return "DUSUK";
  if (oran < 1.0f) return "ORTA";
  return "YUKSEK";
}

void trafikKarariVer(unsigned long simdi, bool piezoTetikli) {
  if (bariyerKapali) {
    hedefYol1 = 'R';
    hedefYol2 = 'G';
    return;
  }

  int toplamYol1 = sayacYol1_P1 + sayacYol1_P2;
  int toplamYol2 = sayacYol2_P1 + sayacYol2_P2;

  if (simdi - sonYesilGecisZamani >= minYesilSureMs) {
    if (toplamYol1 > yogunlukEsikYol1 && aktifYol1 != 'G') {
      yol1NormalYesil = true;
      fazBaslangicZamani = simdi;
      sonYesilGecisZamani = simdi;
      hedefYol1 = 'G';
      hedefYol2 = 'R';
      yol2SayacSifirla();
      if (piezoTetikli) {
        logEkle("Yol 1 yogun (> 4 arac): Yol 1 YESIL oldu.");
      }
      return;
    }

    if (toplamYol2 > yogunlukEsikYol2 && aktifYol2 != 'G') {
      yol1NormalYesil = false;
      fazBaslangicZamani = simdi;
      sonYesilGecisZamani = simdi;
      hedefYol1 = 'R';
      hedefYol2 = 'G';
      yol1SayacSifirla();
      if (piezoTetikli) {
        logEkle("Yol 2 yogun (> 2 arac): Yol 2 YESIL oldu.");
      }
      return;
    }
  }

  if (yol1NormalYesil) {
    hedefYol1 = 'G';
    hedefYol2 = 'R';
  } else {
    hedefYol1 = 'R';
    hedefYol2 = 'G';
  }
}

void tekYolGuncelle(
  bool yol1Mi, int pinR, int pinY, int pinG,
  char &aktifRenk, char hedefRenk,
  bool &sariAktif, unsigned long &sariBaslangic,
  unsigned long simdi
) {
  if (sariAktif) {
    if (simdi - sariBaslangic >= sariSureMs) {
      sariAktif = false;
      aktifRenk = hedefRenk;
      birYoluYak(pinR, pinY, pinG, aktifRenk);
      if (aktifRenk == 'G') {
        sonYesilGecisZamani = simdi;
      }
    }
    return;
  }

  if (aktifRenk != hedefRenk) {
    if (aktifRenk == 'G') {
      if (yol1Mi) yol1SayacSifirla();
      else yol2SayacSifirla();
    }

    if ((aktifRenk == 'R' && hedefRenk == 'G') || (aktifRenk == 'G' && hedefRenk == 'R')) {
      sariAktif = true;
      sariBaslangic = simdi;
      aktifRenk = 'Y';
      birYoluYak(pinR, pinY, pinG, 'Y');
    } else {
      aktifRenk = hedefRenk;
      birYoluYak(pinR, pinY, pinG, aktifRenk);
    }
  }
}

void piezoKontrol(int pin, int esik, int &sayac, unsigned long &sonZaman, bool yol1Mi, unsigned long simdi) {
  if (simdi - servoSonHareketZamani < servoTitresimKorumaMs) return;
  char yolAktifRenk = yol1Mi ? aktifYol1 : aktifYol2;
  if (yolAktifRenk != 'R') return;
  if (simdi - sonZaman < beklemeMs) return;

  int ilkOkuma = analogRead(pin);
  if (ilkOkuma >= esik) {
    unsigned long pencereBaslangic = millis();
    while (millis() - pencereBaslangic < tepePencereMs) {
      analogRead(pin);
      delayMicroseconds(200);
    }
    sayac++;
    sonZaman = millis();
    trafikKarariVer(simdi, true);
  }
}

// ============================================================
// 4. WEB DASHBOARD HTML & API ENDPOINTLERI
// ============================================================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="tr">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <title>Akilli Hemzemin Gecit & Trafik IoT Dashboard</title>
  <style>
    :root { --bg:#0f172a; --card:#1e293b; --text:#f8fafc; --muted:#94a3b8; --red:#ef4444; --yellow:#f59e0b; --green:#22c55e; }
    * { box-sizing:border-box; font-family: 'Segoe UI', system-ui, sans-serif; }
    body { margin:0; background:var(--bg); color:var(--text); padding:16px; }
    .container { max-width:980px; margin:0 auto; }
    header { display:flex; justify-content:space-between; align-items:center; flex-wrap:wrap; gap:10px; margin-bottom:18px; border-bottom:1px solid #334155; padding-bottom:12px; }
    h1 { font-size:1.35rem; margin:0; }
    .badge { padding:6px 12px; border-radius:999px; font-size:0.85rem; font-weight:600; background:#064e3b; color:#6ee7b7; }
    .grid { display:grid; grid-template-columns:repeat(auto-fit, minmax(280px, 1fr)); gap:16px; margin-bottom:16px; }
    .card { background:var(--card); border:1px solid #334155; border-radius:14px; padding:16px; box-shadow:0 4px 12px rgba(0,0,0,0.25); }
    .card h2 { font-size:0.95rem; color:var(--muted); margin:0 0 12px 0; text-transform:uppercase; letter-spacing:0.5px; }
    .traffic-box { display:flex; align-items:center; justify-content:space-between; gap:12px; }
    .lights { display:flex; flex-direction:column; gap:8px; background:#020617; padding:10px; border-radius:10px; }
    .bulb { width:22px; height:22px; border-radius:50%; background:#334155; transition:0.2s; }
    .bulb.R.on { background:var(--red); box-shadow:0 0 14px var(--red); }
    .bulb.Y.on { background:var(--yellow); box-shadow:0 0 14px var(--yellow); }
    .bulb.G.on { background:var(--green); box-shadow:0 0 14px var(--green); }
    .stat-big { font-size:2.1rem; font-weight:700; }
    .sub { color:var(--muted); font-size:0.85rem; }
    .bar-wrap { margin-top:10px; }
    .bar-head { display:flex; justify-content:space-between; font-size:0.82rem; margin-bottom:4px; }
    .bar-track { width:100%; height:10px; background:#0f172a; border-radius:999px; overflow:hidden; border:1px solid #334155; }
    .bar-fill { height:100%; width:0%; background:var(--green); transition:width 0.25s, background 0.25s; }
    .status-pill { display:inline-block; padding:5px 11px; border-radius:8px; font-weight:700; margin-top:6px; font-size:0.85rem; }
    .danger { background:rgba(239,68,68,0.2); color:#fca5a5; border:1px solid var(--red); }
    .safe { background:rgba(34,197,94,0.2); color:#86efac; border:1px solid var(--green); }
    .btn-group { display:flex; flex-wrap:wrap; gap:8px; margin-top:12px; }
    button { border:none; border-radius:8px; padding:10px 14px; font-weight:600; cursor:pointer; color:#fff; transition:0.15s; }
    button:active { transform:scale(0.97); }
    .btn-close { background:#dc2626; }
    .btn-open { background:#16a34a; }
    .btn-auto { background:#0284c7; }
    .btn-reset { background:#475569; }
    .log-list { list-style:none; padding:0; margin:0; max-height:190px; overflow-y:auto; font-family:monospace; font-size:0.85rem; }
    .log-list li { padding:6px 8px; border-bottom:1px solid #334155; color:#cbd5e1; }
    .slider-row { display:flex; align-items:center; justify-content:space-between; gap:10px; margin-top:12px; }
    .slider-row input[type="range"] { flex:1; }
  </style>
</head>
<body>
<div class="container">
  <header>
    <div>
      <h1>Akilli Hemzemin Gecit & Trafik IoT Paneli</h1>
      <div class="sub">ESP32 Canli Izleme ve Uzaktan Kontrol Arayuzu</div>
    </div>
    <div class="badge" id="connBadge">● Sistem Cevrimici</div>
  </header>

  <div class="grid">
    <!-- TREN & BARIYER DURUMU -->
    <div class="card">
      <h2>Hemzemin Gecit & Bariyer Kontrolu</h2>
      <div>IR Sensor: <span id="trenDurum" class="status-pill safe">HAT ACIK</span> <span class="sub">(Pin 27: <b id="irPinVal">HIGH</b>)</span></div>
      <div style="margin-top:6px;">Bariyer: <span id="bariyerDurum" class="status-pill safe">ACIK (270°)</span></div>
      <div class="sub" style="margin-top:8px;">Mod: <b id="modText">OTOMATIK</b> | Toplam Tren Gecisi: <b id="trenSayi">0</b></div>
      <div class="btn-group">
        <button class="btn-close" onclick="komutGonder('/cmd?bariyer=kapat')">Bariyeri Kapat</button>
        <button class="btn-open" onclick="komutGonder('/cmd?bariyer=ac')">Bariyeri Ac</button>
        <button class="btn-auto" onclick="komutGonder('/cmd?bariyer=oto')">Otomatik Mod</button>
      </div>
    </div>

    <!-- YOL 1 -->
    <div class="card">
      <h2>1. Yol (32,25,26)</h2>
      <div class="traffic-box">
        <div>
          <div class="stat-big" id="yol1Toplam">0</div>
          <div class="sub">P36: <b id="p36">0</b> | P15: <b id="p15">0</b> | Faz: <b id="yol1Faz">YESIL</b></div>
        </div>
        <div class="lights">
          <div class="bulb R" id="y1R"></div>
          <div class="bulb Y" id="y1Y"></div>
          <div class="bulb G" id="y1G"></div>
        </div>
      </div>
      <div class="bar-wrap">
        <div class="bar-head">
          <span>Yogunluk: <b id="y1Seviye">DUSUK</b></span>
          <span><b id="y1Yuzde">0</b>%</span>
        </div>
        <div class="bar-track"><div class="bar-fill" id="y1Bar"></div></div>
      </div>
    </div>

    <!-- YOL 2 -->
    <div class="card">
      <h2>2. Yol (33,12,13)</h2>
      <div class="traffic-box">
        <div>
          <div class="stat-big" id="yol2Toplam">0</div>
          <div class="sub">P35: <b id="p35">0</b> | P34: <b id="p34">0</b> | Faz: <b id="yol2Faz">KIRMIZI</b></div>
        </div>
        <div class="lights">
          <div class="bulb R" id="y2R"></div>
          <div class="bulb Y" id="y2Y"></div>
          <div class="bulb G" id="y2G"></div>
        </div>
      </div>
      <div class="bar-wrap">
        <div class="bar-head">
          <span>Yogunluk: <b id="y2Seviye">DUSUK</b></span>
          <span><b id="y2Yuzde">0</b>%</span>
        </div>
        <div class="bar-track"><div class="bar-fill" id="y2Bar"></div></div>
      </div>
    </div>
  </div>

  <div class="grid">
    <!-- YOGUNLUK & AYARLAR -->
    <div class="card">
      <h2>Trafik Yogunluk Analizi & Ayarlar</h2>
      <div>Yollar Arasi Fark: <b id="farkDeger" style="font-size:1.2rem;">0</b> arac</div>
      <div class="sub" id="yogunlukYorum">Yogunluk dengeli, normal faz dongusu isliyor.</div>

      <div class="slider-row">
        <span class="sub">Normal Faz Suresi (sn):</span>
        <input type="range" min="5" max="60" step="1" value="15" id="fazSlider" oninput="onizle('fazVal', this.value + ' sn')" onchange="fazAyarla(this.value)">
        <b id="fazVal">15 sn</b>
      </div>

      <div class="slider-row">
        <span class="sub">Oncelik Fark Esigi:</span>
        <input type="range" min="1" max="6" step="1" value="2" id="esikSlider" oninput="onizle('esikVal', this.value)" onchange="esikAyarla(this.value)">
        <b id="esikVal">2</b>
      </div>

      <div class="btn-group">
        <button class="btn-reset" onclick="komutGonder('/cmd?reset=1')">Piezo Sayaclarini Sifirla</button>
      </div>
    </div>

    <!-- CANLI OLAY GUNLUGU -->
    <div class="card">
      <h2>Tren Gecis & Sistem Olay Gunlugu</h2>
      <ul class="log-list" id="logList">
        <li>Veriler yukleniyor...</li>
      </ul>
    </div>
  </div>
</div>

<script>
  let fazSurukleniyor = false;
  let esikSurukleniyor = false;

  function onizle(id, metin) {
    document.getElementById(id).textContent = metin;
  }

  function isikGuncelle(prefix, renk) {
    ['R','Y','G'].forEach(r => {
      document.getElementById(prefix + r).classList.toggle('on', renk === r);
    });
  }

  function renkAdi(r) {
    if (r === 'R') return 'KIRMIZI';
    if (r === 'Y') return 'SARI';
    return 'YESIL';
  }

  function barGuncelle(barId, yuzdeId, seviyeId, yuzde, seviye) {
    const bar = document.getElementById(barId);
    bar.style.width = yuzde + '%';
    if (seviye === 'YUKSEK') bar.style.background = '#ef4444';
    else if (seviye === 'ORTA') bar.style.background = '#f59e0b';
    else bar.style.background = '#22c55e';

    document.getElementById(yuzdeId).textContent = yuzde;
    document.getElementById(seviyeId).textContent = seviye;
  }

  async function verileriCek() {
    try {
      const res = await fetch('/api/status');
      const d = await res.json();

      document.getElementById('connBadge').textContent = '● Sistem Cevrimici';
      document.getElementById('connBadge').style.background = '#064e3b';

      const trenEl = document.getElementById('trenDurum');
      trenEl.textContent = d.tren ? 'TREN ALGILANDI!' : 'HAT ACIK';
      trenEl.className = 'status-pill ' + (d.tren ? 'danger' : 'safe');
      document.getElementById('irPinVal').textContent = d.irRaw;

      const barEl = document.getElementById('bariyerDurum');
      barEl.textContent = d.bariyerKapali ? 'KAPALI (50°)' : 'ACIK (270°)';
      barEl.className = 'status-pill ' + (d.bariyerKapali ? 'danger' : 'safe');

      document.getElementById('modText').textContent = d.mod;
      document.getElementById('trenSayi').textContent = d.trenSayi;

      document.getElementById('p36').textContent = d.p36;
      document.getElementById('p15').textContent = d.p15;
      document.getElementById('yol1Toplam').textContent = d.y1Toplam;
      document.getElementById('yol1Faz').textContent = renkAdi(d.y1Renk);
      isikGuncelle('y1', d.y1Renk);
      barGuncelle('y1Bar', 'y1Yuzde', 'y1Seviye', d.y1Yuzde, d.y1Seviye);

      document.getElementById('p35').textContent = d.p35;
      document.getElementById('p34').textContent = d.p34;
      document.getElementById('yol2Toplam').textContent = d.y2Toplam;
      document.getElementById('yol2Faz').textContent = renkAdi(d.y2Renk);
      isikGuncelle('y2', d.y2Renk);
      barGuncelle('y2Bar', 'y2Yuzde', 'y2Seviye', d.y2Yuzde, d.y2Seviye);

      document.getElementById('farkDeger').textContent = d.fark;

      if (!esikSurukleniyor) {
        document.getElementById('esikVal').textContent = d.esik;
        document.getElementById('esikSlider').value = d.esik;
      }
      if (!fazSurukleniyor) {
        document.getElementById('fazVal').textContent = d.fazSn + ' sn';
        document.getElementById('fazSlider').value = d.fazSn;
      }

      const yorum = document.getElementById('yogunlukYorum');
      if (d.bariyerKapali) {
        yorum.textContent = 'Hemzemin gecit kapali: 1. Yol Kirmizi, 2. Yol Yesil.';
      } else if (d.y1Toplam > 4) {
        yorum.textContent = '1. Yol yogun (> 4 arac): 1. Yol onceligi aktif!';
      } else if (d.y2Toplam > 2) {
        yorum.textContent = '2. Yol yogun (> 2 arac): 2. Yol onceligi aktif!';
      } else {
        yorum.textContent = 'Yogunluk dengeli, normal ' + d.fazSn + ' sn faz dongusu isliyor.';
      }

      const ul = document.getElementById('logList');
      ul.innerHTML = '';
      d.logs.forEach(item => {
        if (item) {
          const li = document.createElement('li');
          li.textContent = item;
          ul.appendChild(li);
        }
      });
    } catch (e) {
      document.getElementById('connBadge').textContent = '● Baglanti Bekleniyor...';
      document.getElementById('connBadge').style.background = '#7f1d1d';
    }
  }

  async function komutGonder(url) {
    await fetch(url);
    verileriCek();
  }

  async function esikAyarla(val) {
    esikSurukleniyor = false;
    document.getElementById('esikVal').textContent = val;
    await fetch('/cmd?esik=' + val);
    verileriCek();
  }

  async function fazAyarla(val) {
    fazSurukleniyor = false;
    document.getElementById('fazVal').textContent = val + ' sn';
    await fetch('/cmd?faz=' + val);
    verileriCek();
  }

  document.getElementById('fazSlider').addEventListener('pointerdown', () => fazSurukleniyor = true);
  document.getElementById('esikSlider').addEventListener('pointerdown', () => esikSurukleniyor = true);

  setInterval(verileriCek, 250);
  verileriCek();
</script>
</body>
</html>
)rawliteral";void handleRoot() {
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleStatus() {
  int y1Toplam = sayacYol1_P1 + sayacYol1_P2;
  int y2Toplam = sayacYol2_P1 + sayacYol2_P2;
  int fark = abs(y1Toplam - y2Toplam);

  int y1Yuzde = yogunlukYuzdeHesapla(y1Toplam, kapasiteYol1);
  int y2Yuzde = yogunlukYuzdeHesapla(y2Toplam, kapasiteYol2);
  String y1Seviye = yogunlukSeviyesiHesapla(y1Toplam, kapasiteYol1);
  String y2Seviye = yogunlukSeviyesiHesapla(y2Toplam, kapasiteYol2);

  unsigned long fazSn = normalFazSureMs / 1000;

  String modStr = "OTOMATIK";
  if (bariyerModu == 1) modStr = "MANUEL KAPALI";
  else if (bariyerModu == 2) modStr = "MANUEL ACIK";

  String json = "{";
  json += "\"tren\":" + String(trenAlgilandi ? "true" : "false") + ",";
  json += "\"irRaw\":\"" + String(irHamDeger == LOW ? "LOW" : "HIGH") + "\",";
  json += "\"bariyerKapali\":" + String(bariyerKapali ? "true" : "false") + ",";
  json += "\"mod\":\"" + modStr + "\",";
  json += "\"trenSayi\":" + String(toplamTrenGecisi) + ",";
  json += "\"p36\":" + String(sayacYol1_P1) + ",";
  json += "\"p15\":" + String(sayacYol1_P2) + ",";
  json += "\"y1Toplam\":" + String(y1Toplam) + ",";
  json += "\"y1Yuzde\":" + String(y1Yuzde) + ",";
  json += "\"y1Seviye\":\"" + y1Seviye + "\",";
  json += "\"y1Renk\":\"" + String(aktifYol1) + "\",";
  json += "\"p35\":" + String(sayacYol2_P1) + ",";
  json += "\"p34\":" + String(sayacYol2_P2) + ",";
  json += "\"y2Toplam\":" + String(y2Toplam) + ",";
  json += "\"y2Yuzde\":" + String(y2Yuzde) + ",";
  json += "\"y2Seviye\":\"" + y2Seviye + "\",";
  json += "\"y2Renk\":\"" + String(aktifYol2) + "\",";
  json += "\"fark\":" + String(fark) + ",";
  json += "\"esik\":" + String(farkSiniri) + ",";
  json += "\"fazSn\":" + String(fazSn) + ",";
  json += "\"logs\":[";
  for (int i = 0; i < MAX_LOG; i++) {
    String temiz = olayGunlugu[i];
    temiz.replace("\"", "'");
    json += "\"" + temiz + "\"";
    if (i < MAX_LOG - 1) json += ",";
  }
  json += "]}";

  server.send(200, "application/json", json);
}

void handleCmd() {
  unsigned long simdi = millis();

  if (server.hasArg("bariyer")) {
    String b = server.arg("bariyer");
    if (b == "kapat") {
      bariyerModu = 1;
      bariyerDurumUygula(true, simdi);
      trafikKarariVer(simdi, false);
      logEkle("Dashboard: Bariyer MANUEL KAPATILDI.");
    } else if (b == "ac") {
      bariyerModu = 2;
      bariyerDurumUygula(false, simdi);
      trafikKarariVer(simdi, false);
      logEkle("Dashboard: Bariyer MANUEL ACILDI.");
    } else if (b == "oto") {
      bariyerModu = 0;
      logEkle("Dashboard: Bariyer OTOMATIK moda alindi.");
    }
  }

  if (server.hasArg("reset")) {
    yol1SayacSifirla();
    yol2SayacSifirla();
    trafikKarariVer(simdi, false);
    logEkle("Dashboard: Tum piezo sayaclari sifirlandi.");
  }

  if (server.hasArg("esik")) {
    int yeniEsik = server.arg("esik").toInt();
    if (yeniEsik >= 1 && yeniEsik <= 6) {
      farkSiniri = yeniEsik;
      trafikKarariVer(simdi, false);
      logEkle("Dashboard: Yogunluk fark esigi " + String(farkSiniri) + " yapildi.");
    }
  }

  if (server.hasArg("faz")) {
    int yeniFazSn = server.arg("faz").toInt();
    if (yeniFazSn >= 5 && yeniFazSn <= 60) {
      normalFazSureMs = (unsigned long)yeniFazSn * 1000UL;
      fazBaslangicZamani = simdi;
      logEkle("Dashboard: Normal faz suresi " + String(yeniFazSn) + " sn yapildi.");
    }
  }

  server.send(200, "text/plain", "OK");
}

// ============================================================
// 5. SETUP VE LOOP
// ============================================================
void setup() {
  Serial.begin(115200);
  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);
  delay(400);

  pinMode(irPin, INPUT);
  pinMode(yol1_R, OUTPUT); pinMode(yol1_Y, OUTPUT); pinMode(yol1_G, OUTPUT);
  pinMode(yol2_R, OUTPUT); pinMode(yol2_Y, OUTPUT); pinMode(yol2_G, OUTPUT);
  pinMode(pinYol1_P1, INPUT); pinMode(pinYol1_P2, INPUT);
  pinMode(pinYol2_P1, INPUT); pinMode(pinYol2_P2, INPUT);

  bariyerServo.setPeriodHertz(50);
  bariyerServo.attach(servoPin, 500, 2400);
  bariyerServo.write(bariyerAcikAci);

  unsigned long baslangic = millis();
  fazBaslangicZamani = baslangic;
  sonYesilGecisZamani = baslangic;
  trafikKarariVer(baslangic, false);

  aktifYol1 = hedefYol1;
  aktifYol2 = hedefYol2;
  birYoluYak(yol1_R, yol1_Y, yol1_G, aktifYol1);
  birYoluYak(yol2_R, yol2_Y, yol2_G, aktifYol2);

  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID, AP_PASS);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  Serial.print("Wi-Fi baglaniliyor");
  unsigned long wifiBaslangic = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiBaslangic < 8000) {
    delay(400);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Ev/Hotspot IP Adresi: http://");
    Serial.println(WiFi.localIP());
  }
  Serial.print("Yedek Yerel Ag (AP) IP: http://");
  Serial.println(WiFi.softAPIP());

  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/cmd", handleCmd);
  server.begin();

  logEkle("Sistem ve IoT Web Dashboard baslatildi.");
}

void loop() {
  unsigned long simdi = millis();
  server.handleClient();

  if (Serial.available() > 0) {
    char c = Serial.read();
    if (c == 's' || c == 'S') {
      yol1SayacSifirla();
      yol2SayacSifirla();
      trafikKarariVer(simdi, false);
      logEkle("Seri Monitor: Sayaclar sifirlandi.");
    }
  }

  // 1) IR Sensor (Tren Algilama) + Servo Bariyer
  irHamDeger = digitalRead(irPin);
  bool engelVar = IR_AKTIF_LOW ? (irHamDeger == LOW) : (irHamDeger == HIGH);

  if (engelVar && !trenAlgilandi) {
    trenAlgilandi = true;
    toplamTrenGecisi++;
    logEkle("TREN ALGILANDI (#" + String(toplamTrenGecisi) + "): Bariyer kapatildi!");
  } else if (!engelVar && trenAlgilandi) {
    trenAlgilandi = false;
    logEkle("Tren gecti: Bariyer 10 sn sonra acilacak.");
  }

  if (bariyerModu == 0) {
    if (engelVar) {
      kapanmaZamani = simdi;
      if (!bariyerKapali) {
        bariyerDurumUygula(true, simdi);
        trafikKarariVer(simdi, false);
      }
    } else if (bariyerKapali && (simdi - kapanmaZamani >= kapaliKalmaMs)) {
      bariyerDurumUygula(false, simdi);
      trafikKarariVer(simdi, false);
      logEkle("Bariyer otomatik ACILDI: Kavsak dongusune donuldu.");
    }
  }

  // 2) Normal Donusumlu Faz
  if (!bariyerKapali && (simdi - fazBaslangicZamani >= normalFazSureMs)) {
    fazBaslangicZamani = simdi;
    yol1NormalYesil = !yol1NormalYesil;
    trafikKarariVer(simdi, false);
  }

  // 3) Kirmizi Yolda Piezo Sayimi
  piezoKontrol(pinYol1_P1, esikYol1_P1, sayacYol1_P1, sonZamanYol1_P1, true,  simdi);
  piezoKontrol(pinYol1_P2, esikYol1_P2, sayacYol1_P2, sonZamanYol1_P2, true,  simdi);
  piezoKontrol(pinYol2_P1, esikYol2_P1, sayacYol2_P1, sonZamanYol2_P1, false, simdi);
  piezoKontrol(pinYol2_P2, esikYol2_P2, sayacYol2_P2, sonZamanYol2_P2, false, simdi);

  // 4) Isik Gecisleri (1sn Sari)
  tekYolGuncelle(true,  yol1_R, yol1_Y, yol1_G, aktifYol1, hedefYol1, sariGecisYol1, sariBaslangicYol1, simdi);
  tekYolGuncelle(false, yol2_R, yol2_Y, yol2_G, aktifYol2, hedefYol2, sariGecisYol2, sariBaslangicYol2, simdi);

  delay(1);
}