// ============================================================================
// Ceas LCD 20x4 I2C cu Open-Meteo Craiova pentru ESP32-S3 SuperMini (Nicu Florica / niq_ro)
// Adaptat dupa schita originala de la https://www.youtube.com/watch?v=8txWH-ZVqIE&t=1049s 
// Cifre compacte (2x3) adaptate dupa Adrian Jones (Jan. 2015) pentru afisare HH:MM:SS - https://woodsgood.ca/projects/2015/01/16/large-numbers-on-small-displays/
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
v.1.f - animatie flip clock in 4 trepte + tranzitie la pornire din 00:00 in ora curenta
v.2.0 - inlocuit fontul mare (3x3) cu font compact (2x3) pentru afisare HH:MM:SS cu efect flip clock
v.2.0a - mutat datele meteo si data pe randul 0, iar ceasul HH:MM:SS pe randurile 1, 2 si 3
*/
    
#include <Wire.h>
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <LiquidCrystal_I2C.h>
#include <time.h>

// Configurare pini I2C ceruti pentru ESP32-S3 SuperMini
#define I2C_SDA 8
#define I2C_SCL 9

// ============================================================================
// REGLAJE VITEZA ANIMATIE FLIP CLOCK (in milisecunde)
// ============================================================================
#define FLIP_DELAY        65   // Durata fiecarui cadru (3 x 65ms = 195ms total, sigur pentru secunde!)
#define STARTUP_HOLD_MS   550  // Cat timp sta afisat 00:00:00 la pornire
#define STARTUP_STEP_MS   50   // Pauza intre cifre la derularea de pornire

// Initializare LCD 20x4 la adresa standard 0x27
LiquidCrystal_I2C lcd(0x27, 20, 4);

WiFiMulti wifiMulti;

char *Mon[] = {"Ian", "Feb", "Mar", "Apr", "Mai", "Iun", "Iul", "Aug", "Sep", "Oct", "Noi", "Dec"};
char *Day[] = {"Duminica", "Luni", "Marti", "Miercuri", "Joi", "Vineri", "Sambata"};

char ntp_server1[] = "pool.ntp.org";
char ntp_server2[] = "time.nist.gov";

// Variabile meteo Open-Meteo Craiova
int temperature = 0;
int umiditate = 0;
bool dateMeteoValide = false;
String stareVreme = "---"; 
int presiune_mmhg = 0;
int w_pres_mmhg = 0;
float w_temp = 0.0;
int w_hum = 0;
float w_uv_index = 0.0;
unsigned long ultimaVerificareMeteo = 0;

int second, minute, hour, dayOfWeek, dayOfMonth, month, year, dots;
unsigned long lastSecond = 0;
unsigned long currentMillis = 0;
unsigned long scrollMillis = 0;
unsigned long lastUpdateTime = 0;
unsigned long lastUpdateData = 0;
unsigned int stringLength;
char timeBuffer[100]; 

const int MESSAGE_LENGTH = sizeof(timeBuffer);
const int DISPLAY_WIDTH = 20;
int g_nPosition = 0;

// Variabile pentru memorarea ultimelor cifre afisate (HH:MM:SS)
int prevHourTens = 0;
int prevHourUnit = 0;
int prevMinTens  = 0;
int prevMinUnit  = 0;
int prevSecTens  = 0;
int prevSecUnit  = 0;

#define B 0x20 // Caracter spatiu gol

// ============================================================================
// MATRICEA CIFRELOR COMPACTE (2 coloane x 3 randuri, coduri custom 0..6, B=spatiu)
// ============================================================================
const uint8_t digRow1[10][2] = {
  {2, 2}, // 0
  {0, 1}, // 1
  {2, 2}, // 2
  {2, 2}, // 3
  {1, 0}, // 4
  {2, 2}, // 5
  {1, B}, // 6
  {2, 2}, // 7
  {2, 2}, // 8
  {2, 2}  // 9
};

const uint8_t digRow2[10][2] = {
  {5, 6}, // 0
  {B, 5}, // 1
  {2, 3}, // 2
  {0, 3}, // 3
  {4, 3}, // 4
  {4, 2}, // 5
  {4, 2}, // 6
  {B, 6}, // 7
  {4, 3}, // 8
  {4, 3}  // 9
};

const uint8_t digRow3[10][2] = {
  {4, 3}, // 0
  {0, 4}, // 1
  {4, 2}, // 2
  {2, 3}, // 3
  {B, 6}, // 4
  {2, 3}, // 5
  {4, 3}, // 6
  {B, 6}, // 7
  {4, 3}, // 8
  {B, 6}  // 9
};

void DefineCompactChar();
void printSingleDigit(uint8_t digit, uint8_t col);
void flipSingleDigit(uint8_t oldDigit, uint8_t newDigit, uint8_t col);
void startupFlipTransition();
void printColons(uint8_t col);
void printNoColons(uint8_t col);
void getWeatherCraiova();
void updateTime();
void concatenate();
void scrollDisplay(int line, int speed);

void setup() {
  Serial.begin(115200);

  // Pornirea I2C cu pinii ceruti (8 si 9) inainte de initializarea LCD
  Wire.begin(I2C_SDA, I2C_SCL);

  lcd.begin();
  lcd.backlight();
  DefineCompactChar(); 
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
  if ((currentMillis - lastUpdateData) > 900000) getWeatherCraiova(); // Update meteo la 15 minute
  if (year < 2000) updateTime();

  // Clipire cele doua perechi de puncte (coloana 7 si coloana 13)
  dots = (currentMillis % 1000) < 500;
  if (dots) {
    printColons(7);
    printColons(13);
  } else {
    printNoColons(7);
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

    // 1. Zeci de ore (coloana 2)
    if (curHourTens != prevHourTens) {
      flipSingleDigit(prevHourTens, curHourTens, 2);
      prevHourTens = curHourTens;
    } else {
      printSingleDigit(curHourTens, 2);
    }

    // 2. Unitati de ore (coloana 5)
    if (curHourUnit != prevHourUnit) {
      flipSingleDigit(prevHourUnit, curHourUnit, 5);
      prevHourUnit = curHourUnit;
    } else {
      printSingleDigit(curHourUnit, 5);
    }

    // 3. Zeci de minute (coloana 8)
    if (curMinTens != prevMinTens) {
      flipSingleDigit(prevMinTens, curMinTens, 8);
      prevMinTens = curMinTens;
    } else {
      printSingleDigit(curMinTens, 8);
    }

    // 4. Unitati de minute (coloana 11)
    if (curMinUnit != prevMinUnit) {
      flipSingleDigit(prevMinUnit, curMinUnit, 11);
      prevMinUnit = curMinUnit;
    } else {
      printSingleDigit(curMinUnit, 11);
    }

    // 5. Zeci de secunde (coloana 14)
    if (curSecTens != prevSecTens) {
      flipSingleDigit(prevSecTens, curSecTens, 14);
      prevSecTens = curSecTens;
    } else {
      printSingleDigit(curSecTens, 14);
    }

    // 6. Unitati de secunde (coloana 17)
    if (curSecUnit != prevSecUnit) {
      flipSingleDigit(prevSecUnit, curSecUnit, 17);
      prevSecUnit = curSecUnit;
    } else {
      printSingleDigit(curSecUnit, 17);
    }
  }

  concatenate();
  scrollDisplay(0, 350); // Derulare text meteo si data pe PRIMUL RAND (linia 0)
}

// ============================================================================
// FUNCTII ANIMATIE FLIP CLOCK & TRANZITIE PORNIRE (2x3 COMPACT, RANDURILE 1..3)
// ============================================================================

// Tranzitie la pornire: afiseaza 00:00:00 si face flip secvential catre ora curenta
void startupFlipTransition() {
  // Afisare initiala 00:00:00
  printSingleDigit(0, 2);
  printSingleDigit(0, 5);
  printColons(7);
  printSingleDigit(0, 8);
  printSingleDigit(0, 11);
  printColons(13);
  printSingleDigit(0, 14);
  printSingleDigit(0, 17);

  delay(STARTUP_HOLD_MS);

  // Reimprospatam ora exacta inainte de tranzitie
  updateTime();
  int targetHourTens = hour / 10;
  int targetHourUnit = hour % 10;
  int targetMinTens  = minute / 10;
  int targetMinUnit  = minute % 10;
  int targetSecTens  = second / 10;
  int targetSecUnit  = second % 10;

  // Flip pe rand de la stanga la dreapta
  if (targetHourTens != 0) {
    flipSingleDigit(0, targetHourTens, 2);
    delay(STARTUP_STEP_MS);
  }
  prevHourTens = targetHourTens;

  if (targetHourUnit != 0) {
    flipSingleDigit(0, targetHourUnit, 5);
    delay(STARTUP_STEP_MS);
  }
  prevHourUnit = targetHourUnit;

  if (targetMinTens != 0) {
    flipSingleDigit(0, targetMinTens, 8);
    delay(STARTUP_STEP_MS);
  }
  prevMinTens = targetMinTens;

  if (targetMinUnit != 0) {
    flipSingleDigit(0, targetMinUnit, 11);
    delay(STARTUP_STEP_MS);
  }
  prevMinUnit = targetMinUnit;

  if (targetSecTens != 0) {
    flipSingleDigit(0, targetSecTens, 14);
    delay(STARTUP_STEP_MS);
  }
  prevSecTens = targetSecTens;

  if (targetSecUnit != 0) {
    flipSingleDigit(0, targetSecUnit, 17);
  }
  prevSecUnit = targetSecUnit;

  lastSecond = millis();
}

// Deseneaza o singura cifra compacta (2 coloane x 3 randuri) la coloana dorita (randurile 1, 2, 3)
void printSingleDigit(uint8_t digit, uint8_t col) {
  lcd.setCursor(col, 1);
  lcd.write(digRow1[digit][0]); lcd.write(digRow1[digit][1]);

  lcd.setCursor(col, 2);
  lcd.write(digRow2[digit][0]); lcd.write(digRow2[digit][1]);

  lcd.setCursor(col, 3);
  lcd.write(digRow3[digit][0]); lcd.write(digRow3[digit][1]);
}

// Executa animatia de cadere in 4 trepte intre oldDigit si newDigit (pe randurile 1, 2, 3)
void flipSingleDigit(uint8_t oldDigit, uint8_t newDigit, uint8_t col) {
  // PASUL 1: Randul 1 vechi coboara pe Randul 2; Randul 1 ramane gol (clapa s-a desprins)
  lcd.setCursor(col, 1);
  lcd.write(B); lcd.write(B);

  lcd.setCursor(col, 2);
  lcd.write(digRow1[oldDigit][0]); lcd.write(digRow1[oldDigit][1]);

  delay(FLIP_DELAY);

  // PASUL 2: Pe Randul 1 apare Randul 1 al cifrei NOI (in spate)
  lcd.setCursor(col, 1);
  lcd.write(digRow1[newDigit][0]); lcd.write(digRow1[newDigit][1]);

  delay(FLIP_DELAY);

  // PASUL 3: Clapa coboara jos -> Randul 2 primeste Randul 2 NOU, Randul 3 primeste Randul 2 VECHI
  lcd.setCursor(col, 2);
  lcd.write(digRow2[newDigit][0]); lcd.write(digRow2[newDigit][1]);

  lcd.setCursor(col, 3);
  lcd.write(digRow2[oldDigit][0]); lcd.write(digRow2[oldDigit][1]);

  delay(FLIP_DELAY);

  // PASUL 4: Apare cifra NOUA completa pe toate cele 3 randuri (1, 2, 3)
  printSingleDigit(newDigit, col);
}

// ============================================================================
// METEO OPEN-METEO CRAIOVA & TIMP NTP
// ============================================================================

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

      int wmo = current["weather_code"].as<int>(); 
      if (wmo == 0)                    stareVreme = "Senin";
      else if (wmo >= 1 && wmo <= 3)   stareVreme = "Innorat";
      else if (wmo >= 45 && wmo <= 48) stareVreme = "Ceata";
      else if (wmo >= 51 && wmo <= 55) stareVreme = "Burnita";
      else if (wmo >= 61 && wmo <= 65) stareVreme = "Ploaie";
      else if (wmo >= 71 && wmo <= 75) stareVreme = "Zapada";
      else if (wmo >= 80 && wmo <= 82) stareVreme = "Averse";
      else if (wmo >= 95)              stareVreme = "Furtuna";
      else                             stareVreme = "Altfel";

      dateMeteoValide = true; 
      lastUpdateData = millis();

      Serial.println("[VREME] Meteo & UV OK -> ");
      Serial.printf("Temp: %.1f°C, Hum: %d%%, UV: %.1f, Pres: %d mmHg, Stare: %s\n", 
                    w_temp, w_hum, w_uv_index, presiune_mmhg, stareVreme.c_str());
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

    static int oldDay = -1;
    if (oldDay != dayOfMonth) {
      oldDay = dayOfMonth;
      concatenate();
    }
  }
}

void concatenate() {
  int i;
  memset(timeBuffer, ' ', (MESSAGE_LENGTH - 1));
  
  if (dateMeteoValide) {
    if (w_uv_index >= 0.1) {
      snprintf(timeBuffer, (MESSAGE_LENGTH - 1), " %s %02d-%s-%04d Temp: %+d\337C RH: %d%% Pres: %dmmHg UV: %.1f (%s) ", 
               Day[dayOfWeek], dayOfMonth, Mon[month], year, temperature, umiditate, presiune_mmhg, w_uv_index, stareVreme.c_str());
    } else {
      snprintf(timeBuffer, (MESSAGE_LENGTH - 1), " %s %02d-%s-%04d Temp: %+d\337C RH: %d%% Pres: %dmmHg (%s) ", 
               Day[dayOfWeek], dayOfMonth, Mon[month], year, temperature, umiditate, presiune_mmhg, stareVreme.c_str());
    }
  } else {
    snprintf(timeBuffer, (MESSAGE_LENGTH - 1), " %s %02d-%s-%04d (Eroare Meteo) ", 
             Day[dayOfWeek], dayOfMonth, Mon[month], year);
  }
  
  for (i = 0; i < 3; i++) {
    timeBuffer[(MESSAGE_LENGTH - 2) + i] = ' ';
  }

  String timestr = String(timeBuffer);
  stringLength = timestr.length();
}

void scrollDisplay(int line, int speed) {
  int i;
  if ((currentMillis - scrollMillis) > speed) {
    scrollMillis = millis();

    if (g_nPosition < stringLength - DISPLAY_WIDTH) {
      for (i = 0; i < DISPLAY_WIDTH; i++) {
        lcd.setCursor(i, line);
        lcd.print(timeBuffer[g_nPosition + i]);
        lcd.print(timeBuffer[stringLength] = ' ');
      }
    } else {
      int nChars = stringLength - g_nPosition;
      for (i = 0; i < nChars; i++) {
        lcd.setCursor(i, line);
        lcd.print(timeBuffer[g_nPosition + i]);
        lcd.print(timeBuffer[stringLength] = ' ');
      }
      for (i = 0; i < (DISPLAY_WIDTH - nChars); i++) {
        lcd.setCursor(nChars + i, line);
        lcd.print(timeBuffer[i]);
        lcd.print(timeBuffer[stringLength] = ' ');
      }
    }

    g_nPosition++;
    if (g_nPosition >= stringLength) {
      g_nPosition = 0;
    }
  }
}

void printColons(uint8_t col) {
  lcd.setCursor(col, 2); lcd.write(byte(7));
  lcd.setCursor(col, 3); lcd.write(byte(7));
}

void printNoColons(uint8_t col) {
  lcd.setCursor(col, 2); lcd.write(B);
  lcd.setCursor(col, 3); lcd.write(B);
}

void DefineCompactChar() {
  byte x10[8] = {0x00,0x00,0x00,0x00,0x00,0x07,0x07,0x07};   
  byte x11[8] = {0x00,0x00,0x00,0x00,0x00,0x1C,0x1C,0x1C};
  byte x12[8] = {0x00,0x00,0x00,0x00,0x00,0x1F,0x1F,0x1F};
  byte x13[8] = {0x07,0x07,0x07,0x07,0x07,0x1F,0x1F,0x1F};
  byte x14[8] = {0x1C,0x1C,0x1C,0x1C,0x1C,0x1F,0x1F,0x1F};
  byte x15[8] = {0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C,0x1C};
  byte x16[8] = {0x07,0x07,0x07,0x07,0x07,0x07,0x07,0x07};
  byte x17[8] = {0x00,0x00,0x0E,0x0E,0x0E,0x00,0x00,0x00};

  lcd.createChar(0, x10);
  lcd.createChar(1, x11);
  lcd.createChar(2, x12);
  lcd.createChar(3, x13);
  lcd.createChar(4, x14);
  lcd.createChar(5, x15);
  lcd.createChar(6, x16);
  lcd.createChar(7, x17);
}
