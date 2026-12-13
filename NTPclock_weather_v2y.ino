// ============================================================================
// Ceas LCD 20x4 I2C cu Open-Meteo Craiova pentru ESP32-S3 SuperMini (Nicu Florica / niq_ro)
// Adaptat dupa schita originala de la https://www.youtube.com/watch?v=8txWH-ZVqIE&t=1049s 
// Caractere mari (A..H) si numere preluate din Thermostat CLOCK v.5 (Racov / niq_ro)
// from https://nicuflorica.blogspot.com/2025/10/termostat-reglabil-cu-ceas-rtc-si.html
// and https://github.com/tehniq3/thermostat_RTC_clock/
// ============================================================================
/*
       +-----------------------+              +-----------------------+
       |   ESP32-S3 SUPERMINI  |              |    AFIȘAJ LCD 20X4    |
       |     (Vedere de sus)   |              |   (Modulul I2C spate) |
       +-----------------------+              +-----------------------+
       |                       |              |                       |
       |  [ 5V ]---------------+------------->| [ VCC ]               |
       |  [ GND]---------------+------------->| [ GND ]               |
       |                       |              |                       |
       |  [ IO8 ] (SDA)--------+------------->| [ SDA ]               |
       |  [ IO9 ] (SCL)--------+------------->| [ SCL ]               |
       |                       |              |                       |
       +-----------------------+              +-----------------------+
v.1.a - adaugat actualizare ora vara/iarna automat (DST)
v.1.d - ascundere automata indice UV din textul derulant cand UV < 0.1
v.1.f - animatie flip clock + tranzitie la pornire din 00:00 in ora curenta
v.2.0 - afisare HH:MM:SS cu caractere mari pe 2 randuri (rand 0 si rand 1)
v.2.1 - preluate caracterele A..H si functia printbig din Thermostat CLOCK v.5 (sloturi CGRAM 0..7)
v.2.2 - adaugata printBigCharacters (litere mari pe 2 randuri)
v.2.3 - text mare derulant meteo pe ultimele 2 randuri (randul 2 si randul 3)
v.2.4 - simbol de grad (~) redat ca jumatatea de sus a cifrei 8
v.2.5 - simbol %: sus de 8 + bara (sus: spatiu, CHAR_F; jos: CHAR_A, spatiu) + jos de 8
v.2.7 - caracterul ':' curatat si aliniat pe 2 randuri cu CHAR_E si spatiu
v.2.8 - adaugate ziua saptamanii si data in textul mare derulant de jos
v.2.15 - partea de sus a lui 'M' mare facuta cu CHAR_A, CHAR_D, CHAR_F, CHAR_C (ca 'm')
v.2.19 - caracterul ':' in printBigCharacters facut pe 1 coloana cu CHAR_G sus si B jos
v.2.20 - adaugat HH:MM:SS cu ':' in textul mare derulant de jos
v.2.21 - caracterul ':' in printBigCharacters pe 1 coloana cu CHAR_G sus pe randul y si CHAR_G sus pe randul y + 1
v.2.22 - scos 'RH' dinaintea umiditatii in textul mare derulant
v.2.23 - printColons() pentru ceasul mare de sus pe 1 coloana cu CHAR_G pe randul 0 si CHAR_G pe randul 1
v.2.24 - adaugat semnul '+' ca T intors (bara jos, axa orientata in sus) + derulare fara lcd.clear()
v.2.25 - Mon[] si Day[] cu majuscule, data cu '-' (%02d-%s-%04d) si presiunea completa "%d mmHg"
v.2.26 - scos ':' dupa CRAIOVA si afisat '+' doar pentru temperaturi > 0 (la 0 grade apare curat 0~C)
v.2.27 - '+' ca T inversat (y <-> y+1), cifra '1' pe 3 coloane ca sus si temperatura cu o zecimala (%.1f~C)
v.2.28 - punct '.' simplu pe 1 coloana jos
v.2.31 - spatiere dupa litere la zi, luna, CRAIOVA si starea vremii, fara spatiu dupa '+'
v.2.32 - alternare automata intre limba Romana si limba Engleza la fiecare ciclu complet de derulare
*/

#include <Wire.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <LiquidCrystal_I2C.h>
#include <time.h>

// Configurare pini I2C ceruti pentru ESP32-S3 SuperMini
#define I2C_SDA 8
#define I2C_SCL 9

// ============================================================================
// REGLAJE VITEZA ANIMATIE FLIP CLOCK & SCROLL MARE METEO (in milisecunde)
// ============================================================================
#define FLIP_DELAY        70   // Durata fiecarui cadru de flip pe 2 randuri
#define STARTUP_HOLD_MS   550  // Cat timp sta afisat 00:00:00 la pornire
#define STARTUP_STEP_MS   50   // Pauza intre cifre la derularea de pornire
#define BIG_SCROLL_MS     260  // Viteza de derulare a textului mare meteo pe randurile 2-3

// Initializare LCD 20x4 la adresa standard 0x27
LiquidCrystal_I2C lcd(0x27, 20, 4);

WiFiMulti wifiMulti;

const char *MonRo[] = {"IAN", "FEB", "MAR", "APR", "MAI", "IUN", "IUL", "AUG", "SEP", "OCT", "NOI", "DEC"};
const char *MonEn[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

const char *DayRo[] = {"DUMINICA", "LUNI", "MARTI", "MIERCURI", "JOI", "VINERI", "SAMBATA"};
const char *DayEn[] = {"SUNDAY", "MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY"};

char ntp_server1[] = "pool.ntp.org";
char ntp_server2[] = "time.nist.gov";

// Variabile meteo Open-Meteo Craiova
int temperature = 0;
int umiditate = 0;
bool dateMeteoValide = false;
int lastWmoCode = -1;
int presiune_mmhg = 0;
int w_pres_mmhg = 0;
float w_temp = 0.0;
int w_hum = 0;
float w_uv_index = 0.0;

// Comutator limba pentru textul derulant: false = Romana, true = Engleza
bool showEnglish = false;

int second, minute, hour, dayOfWeek, dayOfMonth, month, year, dots;
unsigned long lastSecond = 0;
unsigned long currentMillis = 0;
unsigned long bigScrollMillis = 0;
unsigned long lastUpdateTime = 0;
unsigned long lastUpdateData = 0;

char bigWeatherBuffer[300];
const int BIG_BUFFER_LEN = sizeof(bigWeatherBuffer);
const int DISPLAY_WIDTH = 20;
int bigScrollX = 0;
int bigTextPixelWidth = 0;

// Variabile pentru memorarea ultimelor cifre afisate (HH:MM:SS)
int prevHourTens = 0;
int prevHourUnit = 0;
int prevMinTens  = 0;
int prevMinUnit  = 0;
int prevSecTens  = 0;
int prevSecUnit  = 0;

// Coduri caractere personalizate A..H mapate pe sloturile CGRAM 0..7
#define CHAR_A 0
#define CHAR_B 1
#define CHAR_C 2
#define CHAR_D 3
#define CHAR_E 4
#define CHAR_F 5
#define CHAR_G 6
#define CHAR_H 7
#define B      0x20 // Caracter spatiu gol

// ============================================================================
// CARACTERE PERSONALIZATE A..H (din Thermostat CLOCK v.5 / Racov / niq_ro)
// ============================================================================
byte charA[8] = {
  B00011,
  B00111,
  B01111,
  B01111,
  B01111,
  B01111,
  B01111,
  B01111
};

byte charB[8] = {
  B11111,
  B11111,
  B00000,
  B00000,
  B00000,
  B00000,
  B00000,
  B11111
};

byte charC[8] = {
  B11000,
  B11100,
  B11110,
  B11110,
  B11110,
  B11110,
  B11110,
  B11110
};

byte charD[8] = {
  B01111,
  B01111,
  B01111,
  B01111,
  B01111,
  B01111,
  B00111,
  B00011
};

byte charE[8] = {
  B11111,
  B00000,
  B00000,
  B00000,
  B00000,
  B00000,
  B11111,
  B11111
};

byte charF[8] = {
  B11110,
  B11110,
  B11110,
  B11110,
  B11110,
  B11110,
  B11100,
  B11000
};

byte charG[8] = {
  B11111,
  B11111,
  B11111,
  B00000,
  B00000,
  B00000,
  B00000,
  B00000
};

byte charH[8] = {
  B00000,
  B00000,
  B00000,
  B00000,
  B00000,
  B11111,
  B11111,
  B11111
};

void createChars();
void printbig(int i, int x);
void appendSpacedWord(char *dst, size_t dstSize, int *pos, const char *word);
byte bigCharWidthFor(char c);
int measureBigTextWidth(const char character[]);
void writeBigCell(int col, byte row, uint8_t val);
void printBigCharacters(const char character[], int x, byte y);
void flipBigDigit(int oldDigit, int newDigit, int x);
void startupFlipTransition();
void printColons(uint8_t col);
void printNoColons(uint8_t col);
const char *getWeatherConditionText(int wmo, bool english);
void getWeatherCraiova();
void updateTime();
void buildBigWeatherText();
void scrollBigWeatherBottom(int speed);

void setup() {
  Serial.begin(115200);

  // Pornirea I2C cu pinii ceruti (8 si 9) inainte de initializarea LCD
  Wire.begin(I2C_SDA, I2C_SCL);

  lcd.begin();
  lcd.backlight();
  createChars();
  lcd.clear();
  lcd.print("Conectare WiFi...");

  // Adaugare cele doua retele stabilite anterior
  wifiMulti.addAP("bbk", "internet");
  wifiMulti.addAP("bbk2", "internet2");

  while (wifiMulti.run() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }

  lcd.clear();
  lcd.print("WiFi Conectat!");
  delay(1000);

  // Fus orar Romania cu schimbare automata vara/iarna
  configTime(0, 0, ntp_server1, ntp_server2);
  setenv("TZ", "EET-2EEST,M3.5.0/3,M10.5.0/4", 1);
  tzset();

  lcd.clear();
  lcd.print("Sincronizare NTP...");

  struct tm timeinfo;
  while (!getLocalTime(&timeinfo)) {
    Serial.print(".");
    delay(500);
  }
  Serial.printf(
    "DST=%d  Ora=%02d:%02d:%02d\n",
    timeinfo.tm_isdst,
    timeinfo.tm_hour,
    timeinfo.tm_min,
    timeinfo.tm_sec
  );

  lcd.clear();
  updateTime();
  getWeatherCraiova();
  showEnglish = false; // Incepe in limba Romana
  buildBigWeatherText();
  bigScrollX = DISPLAY_WIDTH;

  // Executa animatia de pornire din 00:00:00 in ora curenta
  startupFlipTransition();
}

void loop() {
  currentMillis = millis();

  // Verificare Wi-Fi si actualizari periodice
  if (WiFi.status() != WL_CONNECTED) {
    wifiMulti.run();
  }

  if ((currentMillis - lastUpdateTime) > 1000)
    updateTime();
  if ((currentMillis - lastUpdateData) > 900000) {
    getWeatherCraiova(); // Update meteo la 15 minute
    buildBigWeatherText();
  }
  if (year < 2000) updateTime();

  // Clipire cele doua perechi de puncte pe randurile 0 si 1 (coloana 6 si coloana 13)
  dots = (currentMillis % 1000) < 500;
  if (dots) {
    printColons(6);
    printColons(13);
  } else {
    printNoColons(6);
    printNoColons(13);
  }

  if ((millis() - lastSecond) >= 1000) {
    lastSecond = millis();
    updateTime();

    int curHourTens = hour / 10;
    int curHourUnit = hour % 10;
    int curMinTens  = minute / 10;
    int curMinUnit  = minute % 10;
    int curSecTens  = second / 10;
    int curSecUnit  = second % 10;

    // 1. Zeci de ore (coloana 0)
    if (curHourTens != prevHourTens) {
      flipBigDigit(prevHourTens, curHourTens, 0);
      prevHourTens = curHourTens;
    } else {
      printbig(curHourTens, 0);
    }

    // 2. Unitati de ore (coloana 3)
    if (curHourUnit != prevHourUnit) {
      flipBigDigit(prevHourUnit, curHourUnit, 3);
      prevHourUnit = curHourUnit;
    } else {
      printbig(curHourUnit, 3);
    }

    // 3. Zeci de minute (coloana 7)
    if (curMinTens != prevMinTens) {
      flipBigDigit(prevMinTens, curMinTens, 7);
      prevMinTens = curMinTens;
    } else {
      printbig(curMinTens, 7);
    }

    // 4. Unitati de minute (coloana 10)
    if (curMinUnit != prevMinUnit) {
      flipBigDigit(prevMinUnit, curMinUnit, 10);
      prevMinUnit = curMinUnit;
    } else {
      printbig(curMinUnit, 10);
    }

    // 5. Zeci de secunde (coloana 14)
    if (curSecTens != prevSecTens) {
      flipBigDigit(prevSecTens, curSecTens, 14);
      prevSecTens = curSecTens;
    } else {
      printbig(curSecTens, 14);
    }

    // 6. Unitati de secunde (coloana 17)
    if (curSecUnit != prevSecUnit) {
      flipBigDigit(prevSecUnit, curSecUnit, 17);
      prevSecUnit = curSecUnit;
    } else {
      printbig(curSecUnit, 17);
    }
  }

  // Derulare text mare meteo pe ultimele 2 randuri (randul 2 si randul 3), fara lcd.clear()
  scrollBigWeatherBottom(BIG_SCROLL_MS);
}

void createChars() {
  lcd.createChar(CHAR_A, charA);
  lcd.createChar(CHAR_B, charB);
  lcd.createChar(CHAR_C, charC);
  lcd.createChar(CHAR_D, charD);
  lcd.createChar(CHAR_E, charE);
  lcd.createChar(CHAR_F, charF);
  lcd.createChar(CHAR_G, charG);
  lcd.createChar(CHAR_H, charH);
}

void printColons(uint8_t col) {
  if (col >= DISPLAY_WIDTH) return;
  lcd.setCursor(col, 0);
  lcd.write(CHAR_G);
  lcd.setCursor(col, 1);
  lcd.write(CHAR_G);
}

void printNoColons(uint8_t col) {
  if (col >= DISPLAY_WIDTH) return;
  lcd.setCursor(col, 0);
  lcd.print(" ");
  lcd.setCursor(col, 1);
  lcd.print(" ");
}

// ============================================================================
// FUNCTIE CIFRE MARI 0..9 + GRAD (10) + C (11) PE 2 RANDURI (rand 0 si rand 1)
// ============================================================================
void printbig(int i, int x) {
  if (i == 0) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(CHAR_G);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.write(CHAR_D);
    lcd.write(CHAR_H);
    lcd.write(CHAR_F);
  }
  else if (i == 1) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(0xFF);
    lcd.print(" ");
    lcd.setCursor(x, 1);
    lcd.print(" ");
    lcd.write(0xFF);
    lcd.print(" ");
  }
  else if (i == 2) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_G);
    lcd.write(CHAR_B);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.write(CHAR_D);
    lcd.write(CHAR_E);
    lcd.write(CHAR_H);
  }
  else if (i == 3) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_G);
    lcd.write(CHAR_B);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.write(CHAR_H);
    lcd.write(CHAR_E);
    lcd.write(CHAR_F);
  }
  else if (i == 4) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_D);
    lcd.write(CHAR_H);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.print("  ");
    lcd.write(CHAR_F);
  }
  else if (i == 5) {
    lcd.setCursor(x, 0);
    lcd.write(0xFF);
    lcd.write(CHAR_B);
    lcd.write(CHAR_G);
    lcd.setCursor(x, 1);
    lcd.write(CHAR_E);
    lcd.write(CHAR_E);
    lcd.write(CHAR_F);
  }
  else if (i == 6) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(CHAR_B);
    lcd.print(" ");
    lcd.setCursor(x, 1);
    lcd.write(CHAR_D);
    lcd.write(CHAR_E);
    lcd.write(CHAR_F);
  }
  else if (i == 7) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_G);
    lcd.write(CHAR_G);
    lcd.write(CHAR_F);
    lcd.setCursor(x, 1);
    lcd.print(" ");
    lcd.write(CHAR_A);
    lcd.print(" ");
  }
  else if (i == 8) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(CHAR_B);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.write(CHAR_D);
    lcd.write(CHAR_E);
    lcd.write(CHAR_F);
  }
  else if (i == 9) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(CHAR_B);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.print(" ");
    lcd.write(CHAR_H);
    lcd.write(CHAR_F);
  }
  else if (i == 10) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(CHAR_B);
    lcd.write(CHAR_C);
    lcd.setCursor(x, 1);
    lcd.print(" ");
    lcd.print(" ");
    lcd.print(" ");
  }
  else if (i == 11) {
    lcd.setCursor(x, 0);
    lcd.write(CHAR_A);
    lcd.write(CHAR_G);
    lcd.write(CHAR_G);
    lcd.setCursor(x, 1);
    lcd.write(CHAR_D);
    lcd.write(CHAR_H);
    lcd.write(CHAR_H);
  }
}

// ============================================================================
// FUNCTIE LITERE SI CARACTERE MARI PE 2 RANDURI (y si y + 1) din setul A..H
// ============================================================================
void appendSpacedWord(char *dst, size_t dstSize, int *pos, const char *word) {
  for (size_t i = 0; word[i] != '\0' && (size_t)(*pos) + 2 < dstSize; i++) {
    char c = word[i];
    dst[(*pos)++] = c;
    if (((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) && c != 'm') {
      dst[(*pos)++] = '\x01'; // 1 coloana libera dupa litera
    }
  }
  dst[*pos] = '\0';
}

byte bigCharWidthFor(char c) {
  if (c == '\x01') return 1; // coloana libera dupa litera
  if (c == '!' || c == '.' || c == ':' || c == '\"' || c == '\'' || c == '|') return 1;
  if (c == ' ' || c == '-' || c == '/') return 2;
  if (c == '%') return 8; // sus de 8 (3) + bara (2) + jos de 8 (3)
  if (c == 'M' || c == 'm' || c == 'N' || c == 'Q' || c == 'V' || c == 'W') return 4;
  return 3; // include '1', '~' si '+'
}

int measureBigTextWidth(const char character[]) {
  int total = 0;
  for (size_t i = 0; i < strlen(character); i++) {
    total += bigCharWidthFor(character[i]);
  }
  return total;
}

void writeBigCell(int col, byte row, uint8_t val) {
  if (col < 0 || col >= DISPLAY_WIDTH) return;
  lcd.setCursor(col, row);
  if (val == B) {
    lcd.print(" ");
  } else {
    lcd.write(val);
  }
}

void printBigCharacters(const char character[], int x, byte y) {
  for (size_t i = 0; i < strlen(character); i++) {
    char c = character[i];
    byte charWidth = bigCharWidthFor(c);

    if (c == '\x01') {
      writeBigCell(x + 0, y,     B);
      writeBigCell(x + 0, y + 1, B);
    }
    else if (c == '+') {
      // "+" ca T inversat: ce era pe primul rand (y) e pe al doilea (y + 1) si invers
      writeBigCell(x + 0, y,     B);      writeBigCell(x + 1, y,     0xFF);   writeBigCell(x + 2, y,     B);
      writeBigCell(x + 0, y + 1, CHAR_G); writeBigCell(x + 1, y + 1, 0xFF);   writeBigCell(x + 2, y + 1, CHAR_G);
    }
    else if (c == '%') {
      // 1. Partea de sus a lui 8 (CHAR_A, CHAR_B, CHAR_C)
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, B);
      // 2. Bara: sus -> spatiu si ultima parte de 7 (CHAR_F); jos -> ce era la 7 (CHAR_A) si spatiu
      writeBigCell(x + 3, y,     B);      writeBigCell(x + 4, y,     CHAR_F);
      writeBigCell(x + 3, y + 1, CHAR_A); writeBigCell(x + 4, y + 1, B);
      // 3. Partea de jos a lui 8 (CHAR_D, CHAR_E, CHAR_F)
      writeBigCell(x + 5, y,     B);      writeBigCell(x + 6, y,     B);      writeBigCell(x + 7, y,     B);
      writeBigCell(x + 5, y + 1, CHAR_D); writeBigCell(x + 6, y + 1, CHAR_E); writeBigCell(x + 7, y + 1, CHAR_F);
    }
    else if (c == '~') {
      // Jumătatea de sus a cifrei 8 (simbol grad)
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, B);
    }
    else if (c == '0' || c == 'O' || c == 'o') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_G); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == '1') {
      // Cifra '1' identica cu cea de la ceasul de sus (printbig)
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     0xFF); writeBigCell(x + 2, y,     B);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, 0xFF); writeBigCell(x + 2, y + 1, B);
    }
    else if (c == '2') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_H);
    }
    else if (c == '3') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, CHAR_H); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == '4') {
      writeBigCell(x + 0, y,     CHAR_D); writeBigCell(x + 1, y,     CHAR_H); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, 0xFF);
    }
    else if (c == '5') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_G);
      writeBigCell(x + 0, y + 1, CHAR_E); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == '6') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     B);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == '7') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     CHAR_G); writeBigCell(x + 2, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, CHAR_A); writeBigCell(x + 2, y + 1, B);
    }
    else if (c == '8') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == '9') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == 'A' || c == 'a') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, 0xFF);
    }
    else if (c == 'B' || c == 'b') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_C);
    }
    else if (c == 'C' || c == 'c') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_G); writeBigCell(x + 2, y,     CHAR_G);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_H);
    }
    else if (c == 'D' || c == 'd') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_G); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == 'E' || c == 'e') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_B);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_E);
    }
    else if (c == 'F' || c == 'f') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_B);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, B);
    }
    else if (c == 'G' || c == 'g') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_G); writeBigCell(x + 2, y,     CHAR_G);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_C);
    }
    else if (c == 'H' || c == 'h') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_H); writeBigCell(x + 2, y,     0xFF);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, 0xFF);
    }
    else if (c == 'I' || c == 'i') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     0xFF);   writeBigCell(x + 2, y,     CHAR_G);
      writeBigCell(x + 0, y + 1, CHAR_H); writeBigCell(x + 1, y + 1, 0xFF);   writeBigCell(x + 2, y + 1, CHAR_H);
    }
    else if (c == 'J' || c == 'j') {
      writeBigCell(x + 0, y,     B);      writeBigCell(x + 1, y,     B);      writeBigCell(x + 2, y,     0xFF);
      writeBigCell(x + 0, y + 1, CHAR_H); writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == 'K' || c == 'k') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_H); writeBigCell(x + 2, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, CHAR_C);
    }
    else if (c == 'L' || c == 'l') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     B);      writeBigCell(x + 2, y,     B);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_H);
    }
    else if (c == 'M') {
      // M mare: partea de sus ca la 'm' (CHAR_A, CHAR_D, CHAR_F, CHAR_C) + picioare jos (y + 1)
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_D); writeBigCell(x + 2, y,     CHAR_F); writeBigCell(x + 3, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, B);      writeBigCell(x + 3, y + 1, 0xFF);
    }
    else if (c == 'm') {
      // Simbolul CHAR_A, CHAR_D, CHAR_F, CHAR_C pe randul de jos (y + 1) pentru 'm' (mmHg)
      writeBigCell(x + 0, y,     B);      writeBigCell(x + 1, y,     B);      writeBigCell(x + 2, y,     B);      writeBigCell(x + 3, y,     B);
      writeBigCell(x + 0, y + 1, CHAR_A); writeBigCell(x + 1, y + 1, CHAR_D); writeBigCell(x + 2, y + 1, CHAR_F); writeBigCell(x + 3, y + 1, CHAR_C);
    }
    else if (c == 'N' || c == 'n') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_C); writeBigCell(x + 2, y,     B);      writeBigCell(x + 3, y,     0xFF);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, CHAR_D); writeBigCell(x + 3, y + 1, CHAR_F);
    }
    else if (c == 'P' || c == 'p') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, B);
    }
    else if (c == 'Q' || c == 'q') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_G); writeBigCell(x + 2, y,     CHAR_C); writeBigCell(x + 3, y,     B);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, 0xFF);   writeBigCell(x + 3, y + 1, CHAR_H);
    }
    else if (c == 'R' || c == 'r') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, 0xFF);   writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, CHAR_C);
    }
    else if (c == 'S' || c == 's') {
      writeBigCell(x + 0, y,     CHAR_A); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_B);
      writeBigCell(x + 0, y + 1, CHAR_E); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == 'T' || c == 't') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     0xFF);   writeBigCell(x + 2, y,     CHAR_G);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, 0xFF);   writeBigCell(x + 2, y + 1, B);
    }
    else if (c == 'U' || c == 'u') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     B);      writeBigCell(x + 2, y,     0xFF);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_H); writeBigCell(x + 2, y + 1, CHAR_F);
    }
    else if (c == 'V' || c == 'v') {
      writeBigCell(x + 0, y,     CHAR_D); writeBigCell(x + 1, y,     B);      writeBigCell(x + 2, y,     B);      writeBigCell(x + 3, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, CHAR_C); writeBigCell(x + 2, y + 1, CHAR_A); writeBigCell(x + 3, y + 1, B);
    }
    else if (c == 'W' || c == 'w') {
      writeBigCell(x + 0, y,     0xFF);   writeBigCell(x + 1, y,     B);      writeBigCell(x + 2, y,     B);      writeBigCell(x + 3, y,     0xFF);
      writeBigCell(x + 0, y + 1, CHAR_D); writeBigCell(x + 1, y + 1, CHAR_A); writeBigCell(x + 2, y + 1, CHAR_C); writeBigCell(x + 3, y + 1, CHAR_F);
    }
    else if (c == 'X' || c == 'x') {
      writeBigCell(x + 0, y,     CHAR_D); writeBigCell(x + 1, y,     CHAR_H); writeBigCell(x + 2, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, CHAR_A); writeBigCell(x + 1, y + 1, B);      writeBigCell(x + 2, y + 1, CHAR_C);
    }
    else if (c == 'Y' || c == 'y') {
      writeBigCell(x + 0, y,     CHAR_D); writeBigCell(x + 1, y,     CHAR_H); writeBigCell(x + 2, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, 0xFF);   writeBigCell(x + 2, y + 1, B);
    }
    else if (c == 'Z' || c == 'z') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_F);
      writeBigCell(x + 0, y + 1, CHAR_A); writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, CHAR_H);
    }
    else if (c == '?') {
      writeBigCell(x + 0, y,     CHAR_G); writeBigCell(x + 1, y,     CHAR_B); writeBigCell(x + 2, y,     CHAR_C);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, CHAR_E); writeBigCell(x + 2, y + 1, B);
    }
    else if (c == '!') {
      writeBigCell(x + 0, y,     0xFF);
      writeBigCell(x + 0, y + 1, CHAR_E);
    }
    else if (c == ':') {
      // O coloana: CHAR_G pe primul rand (y) si CHAR_G pe al doilea rand (y + 1)
      writeBigCell(x + 0, y,     CHAR_G);
      writeBigCell(x + 0, y + 1, CHAR_G);
    }
    else if (c == ' ') {
      writeBigCell(x + 0, y,     B); writeBigCell(x + 1, y,     B);
      writeBigCell(x + 0, y + 1, B); writeBigCell(x + 1, y + 1, B);
    }
    else if (c == '.') {
      // Punct simplu pe 1 coloana jos (y + 1)
      writeBigCell(x + 0, y, B);
      if (x >= 0 && x < DISPLAY_WIDTH) {
        lcd.setCursor(x, y + 1);
        lcd.print(".");
      }
    }
    else if (c == '-') {
      writeBigCell(x + 0, y,     CHAR_H); writeBigCell(x + 1, y,     CHAR_H);
      writeBigCell(x + 0, y + 1, B);      writeBigCell(x + 1, y + 1, B);
    }
    else if (c == '\"') {
      if (x >= 0 && x < DISPLAY_WIDTH) {
        lcd.setCursor(x, y);     lcd.print("\"");
        writeBigCell(x,     y + 1, B);
      }
    }
    else if (c == '\'') {
      if (x >= 0 && x < DISPLAY_WIDTH) {
        lcd.setCursor(x, y);     lcd.print("\'");
        writeBigCell(x,     y + 1, B);
      }
    }
    else if (c == '|') {
      if (x >= 0 && x < DISPLAY_WIDTH) {
        lcd.setCursor(x, y);     lcd.print("|");
        lcd.setCursor(x, y + 1); lcd.print("|");
      }
    }
    else if (c == '/') {
      writeBigCell(x + 0, y,     B);
      if (x + 1 >= 0 && x + 1 < DISPLAY_WIDTH) {
        lcd.setCursor(x + 1, y);     lcd.print("/");
        lcd.setCursor(x,     y + 1); lcd.print("/");
      }
      writeBigCell(x + 1, y + 1, B);
    }
    else {
      if (x >= 0 && x < DISPLAY_WIDTH) {
        writeBigCell(x, y,     B);
        lcd.setCursor(x, y + 1); lcd.print(c);
      }
    }

    x += charWidth;
  }
}

// ============================================================================
// FUNCTII ANIMATIE FLIP CLOCK & TRANZITIE PORNIRE
// ============================================================================

void flipBigDigit(int oldDigit, int newDigit, int x) {
  lcd.setCursor(x, 0);
  lcd.print("   ");
  delay(FLIP_DELAY / 2);

  printbig(newDigit, x);
  lcd.setCursor(x, 1);
  lcd.print("   ");
  delay(FLIP_DELAY);

  printbig(newDigit, x);
  delay(FLIP_DELAY / 2);
}

void startupFlipTransition() {
  printbig(0, 0);
  printbig(0, 3);
  printColons(6);
  printbig(0, 7);
  printbig(0, 10);
  printColons(13);
  printbig(0, 14);
  printbig(0, 17);

  delay(STARTUP_HOLD_MS);

  updateTime();
  int targetHourTens = hour / 10;
  int targetHourUnit = hour % 10;
  int targetMinTens  = minute / 10;
  int targetMinUnit  = minute % 10;
  int targetSecTens  = second / 10;
  int targetSecUnit  = second % 10;

  if (targetHourTens != 0) {
    flipBigDigit(0, targetHourTens, 0);
    delay(STARTUP_STEP_MS);
  }
  prevHourTens = targetHourTens;

  if (targetHourUnit != 0) {
    flipBigDigit(0, targetHourUnit, 3);
    delay(STARTUP_STEP_MS);
  }
  prevHourUnit = targetHourUnit;

  if (targetMinTens != 0) {
    flipBigDigit(0, targetMinTens, 7);
    delay(STARTUP_STEP_MS);
  }
  prevMinTens = targetMinTens;

  if (targetMinUnit != 0) {
    flipBigDigit(0, targetMinUnit, 10);
    delay(STARTUP_STEP_MS);
  }
  prevMinUnit = targetMinUnit;

  if (targetSecTens != 0) {
    flipBigDigit(0, targetSecTens, 14);
    delay(STARTUP_STEP_MS);
  }
  prevSecTens = targetSecTens;

  if (targetSecUnit != 0) {
    flipBigDigit(0, targetSecUnit, 17);
  }
  prevSecUnit = targetSecUnit;

  lastSecond = millis();
}

// ============================================================================
// METEO OPEN-METEO CRAIOVA & TIMP NTP
// ============================================================================

const char *getWeatherConditionText(int wmo, bool english) {
  if (wmo == 0)                    return english ? "CLEAR"   : "SENIN";
  if (wmo >= 1 && wmo <= 3)        return english ? "CLOUDY"  : "INNORAT";
  if (wmo >= 45 && wmo <= 48)      return english ? "FOG"     : "CEATA";
  if (wmo >= 51 && wmo <= 55)      return english ? "DRIZZLE" : "BURNITA";
  if (wmo >= 61 && wmo <= 65)      return english ? "RAIN"    : "PLOAIE";
  if (wmo >= 71 && wmo <= 75)      return english ? "SNOW"    : "ZAPADA";
  if (wmo >= 80 && wmo <= 82)      return english ? "SHOWERS" : "AVERSE";
  if (wmo >= 95)                   return english ? "STORM"   : "FURTUNA";
  if (wmo >= 0)                    return english ? "OTHER"   : "ALTFEL";
  return "---";
}

void getWeatherCraiova() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[VREME] WiFi deconectat!");
    return;
  }

  WiFiClient client;
  HTTPClient http;

  String urlWeather = "http://api.open-meteo.com/v1/forecast?latitude=44.31&longitude=23.80&current=temperature_2m,relative_humidity_2m,pressure_msl,weather_code,uv_index&forecast_days=1&timezone=auto";

  Serial.println("[VREME] Se preiau datele meteo și UV...");
  http.begin(client, urlWeather);
  int httpCode = http.GET();

  if (httpCode == HTTP_CODE_OK) {
    String payload = http.getString();
    DynamicJsonDocument doc(4096);
    DeserializationError error = deserializeJson(doc, payload);

    if (!error) {
      JsonObject current = doc["current"];
      w_temp = current["temperature_2m"].as<float>();
      w_hum = current["relative_humidity_2m"].as<int>();
      w_uv_index = current["uv_index"].as<float>();

      float pres_hpa = current["pressure_msl"].as<float>();
      if (pres_hpa > 0) {
        w_pres_mmhg = pres_hpa * 0.750062 + 0.5;
      }

      temperature = (int)round(w_temp);
      umiditate = w_hum;
      if (umiditate > 99) umiditate = 99;
      presiune_mmhg = w_pres_mmhg;

      lastWmoCode = current["weather_code"].as<int>();
      dateMeteoValide = true;
      lastUpdateData = millis();

      Serial.println("[VREME] Meteo & UV OK -> ");
      Serial.printf("Temp: %.1f°C, Hum: %d%%, UV: %.1f, Pres: %d mmHg, RO: %s / EN: %s\n",
                    w_temp, w_hum, w_uv_index, presiune_mmhg,
                    getWeatherConditionText(lastWmoCode, false),
                    getWeatherConditionText(lastWmoCode, true));
    } else {
      dateMeteoValide = false;
    }
  } else {
    Serial.printf("[VREME] Eroare HTTP: %d\n", httpCode);
    dateMeteoValide = false;
  }
  http.end();
}

void updateTime() {
  struct tm timeinfo;

  if (getLocalTime(&timeinfo)) {
    year       = timeinfo.tm_year + 1900;
    month      = timeinfo.tm_mon;
    dayOfMonth = timeinfo.tm_mday;
    dayOfWeek  = timeinfo.tm_wday;

    hour       = timeinfo.tm_hour;
    minute     = timeinfo.tm_min;
    second     = timeinfo.tm_sec;

    lastUpdateTime = millis();
    buildBigWeatherText();
  }
}

void buildBigWeatherText() {
  const char *ziNume = (dayOfWeek >= 0 && dayOfWeek < 7)
                       ? (showEnglish ? DayEn[dayOfWeek] : DayRo[dayOfWeek])
                       : "";
  const char *lunaNume = (month >= 0 && month < 12)
                         ? (showEnglish ? MonEn[month] : MonRo[month])
                         : "---";
  const char *stareTxt = getWeatherConditionText(lastWmoCode, showEnglish);

  char tempBuf[20];
  if (w_temp > 0.0f) {
    snprintf(tempBuf, sizeof(tempBuf), "+%.1f~C", w_temp);
  } else {
    snprintf(tempBuf, sizeof(tempBuf), "%.1f~C", w_temp);
  }

  int pos = 0;
  pos += snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos, "   ");
  appendSpacedWord(bigWeatherBuffer, BIG_BUFFER_LEN, &pos, ziNume);

  pos += snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos, " %02d-", dayOfMonth);
  appendSpacedWord(bigWeatherBuffer, BIG_BUFFER_LEN, &pos, lunaNume);
  pos += snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos, "-%04d   ", year);
  appendSpacedWord(bigWeatherBuffer, BIG_BUFFER_LEN, &pos, "CRAIOVA");

  if (dateMeteoValide) {
    if (w_uv_index >= 0.1) {
      pos += snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos,
                      " %s   %d%%   %d mmHg   UV %.1f   ",
                      tempBuf, umiditate, presiune_mmhg, w_uv_index);
    } else {
      pos += snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos,
                      " %s   %d%%   %d mmHg   ",
                      tempBuf, umiditate, presiune_mmhg);
    }
    appendSpacedWord(bigWeatherBuffer, BIG_BUFFER_LEN, &pos, stareTxt);
    snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos, "   ");
  } else {
    snprintf(bigWeatherBuffer + pos, BIG_BUFFER_LEN - pos,
             showEnglish ? " NO WEATHER DATA   " : " FARA DATE METEO   ");
  }

  bigTextPixelWidth = measureBigTextWidth(bigWeatherBuffer);
}

void scrollBigWeatherBottom(int speed) {
  if (millis() - bigScrollMillis < (unsigned long)speed) return;
  bigScrollMillis = millis();

  if (bigTextPixelWidth <= 0) {
    buildBigWeatherText();
    if (bigTextPixelWidth <= 0) return;
  }

  bigScrollX--;
  if (bigScrollX <= -bigTextPixelWidth) {
    showEnglish = !showEnglish; // Comuta intre Romana si Engleza la fiecare trecere completa
    buildBigWeatherText();
    bigScrollX = DISPLAY_WIDTH;
  }

  // Fara lcd.clear(): desenam cadrul curent si stergem doar restul din dreapta pana la coloana 19
  printBigCharacters(bigWeatherBuffer, bigScrollX, 2);

  int rightEdge = bigScrollX + bigTextPixelWidth;
  if (rightEdge < 0) rightEdge = 0;
  if (rightEdge < DISPLAY_WIDTH) {
    lcd.setCursor(rightEdge, 2);
    for (int col = rightEdge; col < DISPLAY_WIDTH; col++) lcd.print(" ");
    lcd.setCursor(rightEdge, 3);
    for (int col = rightEdge; col < DISPLAY_WIDTH; col++) lcd.print(" ");
  }
}
