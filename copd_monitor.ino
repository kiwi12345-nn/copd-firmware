// =====================================================
// COPD MONITOR - ESP32-S3
// FLEX + NTC10K + DFRobot Gravity MAX30102 + OLED
// WiFi + MQTT + ThingSpeak
// =====================================================
//
// BAN CAP NHAT V45:
// V33: Giu Flex an toan, them tu khoi dong lai MAX30102 khi khong co HR/SpO2,
//      va bu lai NTC theo thuc te kep nach de khong bi thap 24-27 do C.
//
// - Flex doc moi 20ms
// - NTC doc moi 300ms
// - MAX30102 doc moi 0.5 giay
// - Serial cap nhat moi 1 giay
// - OLED cap nhat moi 0.5 giay
// - MQTT gui moi 1 giay, JSON rut gon de tranh MQTT FAIL
// - RR test dem 60 giay, RR=--- qua 1 phut thi reset dem lai tu dau
// - ThingSpeak gui moi 15 giay
//
// FLEX:
// - Baseline tu bam cham khi bung dung yen
// - Khong dem RR gia khi bung dung yen
// - Chi dem khi co chu ky: tang -> dinh -> giam
// - RR nhanh hien sau >= 2 nhip hop le, nhung canh bao nhanh can on dinh hon
// - RR thap van duoc ghi nhan neu la nhip tho hop le; khong SOS ngay neu chi xuat hien 1 lan
//
// CANH BAO:
// - Canh bao hien tai: xet RR + SpO2 + HR + Nhiet do
// - Neu MAX chua hop le: van xet RR va Nhiet do, khong khoa canh bao
// - Canh bao som: on dinh 3 phut dau sau khi deo cam bien
// - Sau 3 phut, thu du lieu ngam 2 phut va du bao nguy co truoc 5 phut
// - RR de bi mat tam thoi nen KHONG reset 300s chi vi RR=---
// - Neu mat RR ngan han, dung gia tri RR hop le gan nhat trong gioi han cho phep
// =====================================================


#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <HTTPClient.h>
#include <U8g2lib.h>
#include "DFRobot_BloodOxygen_S.h"
#include <math.h>


// =====================================================
// WIFI / THINGSPEAK SECRETS - copy secrets.example.h to secrets.h and fill it in
// =====================================================
#include "secrets.h"   // WIFI_SSID, WIFI_PASSWORD, THINGSPEAK_API_KEY (see secrets.example.h)




// ==================== MQTT ====================
const char* MQTT_SERVER = "broker.emqx.io";
const int MQTT_PORT = 1883;
const char* MQTT_TOPIC = "copd/patient1/data";
const char* MQTT_CLIENT_ID = "ESP32_COPD_01";

// V27: không gắn cứng patient_id trong ESP32.
// Backend sẽ tự lưu dữ liệu vào tài khoản đang đăng nhập nhờ app gọi /api/devices/claim-current.
const char* PATIENT_ID = "";




// ==================== THINGSPEAK ====================
// Write API key now lives in secrets.h
const char* THINGSPEAK_URL = "http://api.thingspeak.com/update";

// Tat ThingSpeak mac dinh de tranh HTTP GET lam khung Serial 5-6 giay.
// Du lieu app/backend van di qua MQTT. Neu can ThingSpeak, doi 0 thanh 1.
#define ENABLE_THINGSPEAK 0




// =====================================================
// CHAN KET NOI
// =====================================================
#define FLEX_PIN        1
#define NTC_PIN         5


#define OLED_SDA        6
#define OLED_SCL        7


#define MAX_SDA         10
#define MAX_SCL         9
#define MAX_I2C_ADDR    0x57


#define BUZZER_PIN      4
#define USE_BUZZER      0


// =====================================================
// TOC DO CAP NHAT NHANH
// =====================================================
const unsigned long FLEX_SAMPLE_INTERVAL_MS      = 20;       // Flex doc rat nhanh
const unsigned long NTC_READ_INTERVAL_MS         = 250;      // NTC doc nhanh
const unsigned long MAX_READ_INTERVAL_MS         = 500;      // MAX doc nhanh, kiem tra tay moi 0.5 giay
const unsigned long SERIAL_UPDATE_INTERVAL_MS    = 1000;     // Serial cap nhat moi 1 giay de tranh nghen
const unsigned long OLED_UPDATE_INTERVAL_MS      = 500;      // OLED giu 0.5 giay de hien thi nhanh
const unsigned long MQTT_UPDATE_INTERVAL_MS      = 1000;     // MQTT gui moi 1 giay de on dinh mang
const unsigned long THINGSPEAK_UPDATE_INTERVAL_MS = 15000;   // ThingSpeak nen 15 giay


const unsigned long RR_WINDOW_MS = 30000;                    // RR chinh thuc moi 30 giay
const unsigned long WIFI_RETRY_INTERVAL_MS = 10000;

// Chong khung 5-6 giay do MQTT connect/publish bi timeout lap lai
const unsigned long MQTT_RETRY_INTERVAL_MS = 10000;
unsigned long lastMQTTRetry = 0;
bool mqttConfigured = false;


// =====================================================
// OLED
// =====================================================
U8G2_SSD1306_128X64_NONAME_F_SW_I2C u8g2(
  U8G2_R0,
  OLED_SCL,
  OLED_SDA,
  U8X8_PIN_NONE
);


// =====================================================
// MAX30102
// =====================================================
DFRobot_BloodOxygen_S_I2C MAX30102(&Wire, MAX_I2C_ADDR);


bool max30102_found = false;
bool max30102_ok = false;


int currentHR = 0;
int currentSpO2 = 0;


unsigned long lastMaxRead = 0;

// lastValidMaxTime: dung cho CANH BAO SOM, cho phep giu gia tri hop le ngan han.
unsigned long lastValidMaxTime = 0;

// lastValidMaxCurrentTime: chi dung cho HIEN THI HIEN TAI.
// Neu bo tay ra khoi MAX30102 qua vai giay thi SpO2/HR phai ve --- ngay,
// khong duoc hien so cu.
unsigned long lastValidMaxCurrentTime = 0;

unsigned long lastMaxKeepAlive = 0;

// Doc RAW IR/RED tu MAX30102 de nhan biet co dat tay that hay khong.
long currentMAXRedRaw = 0;
long currentMAXIRRaw = 0;
bool maxFingerPresent = false;


const unsigned long MAX_KEEP_ALIVE_INTERVAL_MS = 60000;

// Neu sensor MAX30102 da khoi dong OK nhung trong thoi gian dai khong tra ve HR/SpO2 hop le,
// tu goi lai sensorStartCollect() de tranh bi treo trang thai CHO DAT TAY.
const unsigned long MAX_NO_VALID_RESTART_MS = 45000;

// MAX_VALUE_HOLD_MS: chi dung cho canh bao som, khong dung de hien thi hien tai.
const unsigned long MAX_VALUE_HOLD_MS = 25000;

// MAX_CURRENT_HOLD_MS: chi dung cho hien thi hien tai.
// Khong co tin hieu tay moi qua thoi gian nay thi hien SpO2/HR = ---.
const unsigned long MAX_CURRENT_HOLD_MS = 1200;  // khong co mau MAX moi >1.2s thi an HR/SpO2 ngay

// Neu IR thap hon nguong nay xem nhu chua dat tay.
// Neu dat tay that ma van bao CHO DAT TAY, giam 10000 -> 7000 -> 5000.
// Neu chua dat tay ma van DA CO TAY, tang 10000 -> 15000 -> 20000.
const long MAX_FINGER_IR_THRESHOLD = 10000;
const long MAX_NO_FINGER_STUCK_VALUE = 65536;
const long MAX_NO_FINGER_STUCK_MARGIN = 120;

// V47: mot so module DFRobot tra RAW quanh 65536 du co dat tay,
// nen khong duoc khoa viec doc HR/SpO2 chi vi RAW bi ket.
bool maxConnectedButNoValue = false;

unsigned long maxNoValidStartTime = 0;
unsigned long lastMaxRestartAttempt = 0;



// =====================================================
// FLEX SENSOR - RR
// Ban nay dua Flex ve nguong cu de giam dem gia khi de yen,
// nhung van gui MQTT moi 1 giay va hien RR nhanh sau 2 nhip hop le.
// Muc canh bao RR cao khong dung RR nhanh neu chua du 3 nhip on dinh.
// =====================================================
#define FILTER_SIZE 12
#define CALIBRATION_TIME 5000


// =====================================================
// FLEX - CAU HINH CHO BENH NHAN THO NONG / THO NHANH
// Vi tri deo: nam ngang giua bung tren ron
//
// Nguyen tac:
//   - Khong de nguong qua cao vi se mat nhip tho nong.
//   - Khong de nguong qua thap vi cam bien de yen se dem gia.
//   - Sau hieu chuan, nguong se tu tinh theo do nhieu thuc te.
// =====================================================
#define BREATH_START_DELTA_BASE   40
#define MIN_PEAK_DELTA_BASE       35
#define MIN_DROP_FROM_PEAK_BASE   14

//BREATH_START_DELTA_BASE tăng 5 đơn vị
//MIN_PEAK_DELTA_BASE tăng 5 đơn vị
//MIN_DROP_FROM_PEAK_BASE tăng 2–3 đơn vị

// Tho nhanh can debounce ngan hon de khong bo lo nhip.
// Khong nen de thap hon 650ms de tranh dem doi mot nhip.
#define DEBOUNCE_TIME             650

// Cac nguong nay se duoc tinh lai sau hieu chuan Flex
int breathStartThreshold = BREATH_START_DELTA_BASE;
int minPeakThreshold     = MIN_PEAK_DELTA_BASE;
int minDropThreshold     = MIN_DROP_FROM_PEAK_BASE;
int releaseThreshold     = 25;

// Bo loc chong dem gia:
// - Sau hieu chuan cho baseline on dinh ngan.
// - Bat dau nhip chi khi truoc do tin hieu ve gan muc nghi.
// - Ket thuc nhip chi khi song da giam ve gan muc nghi.
// Bộ lọc chống nhiễu và nhận nhịp thở nông
const unsigned long FLEX_SETTLE_AFTER_CAL_MS = 2500;   // giảm nhẹ thời gian ổn định sau hiệu chuẩn
const unsigned long QUIET_BEFORE_BREATH_MS   = 1800;
const unsigned long FLEX_STUCK_REBASE_MS     = 3500;
const int FLEX_SAMPLE_SPIKE_LIMIT            = 180;
const int FLEX_RAW_SPIKE_LIMIT               = 260;  // V47: loc nhieu ADC dot ngot khi Flex de tren ban

const unsigned long BREATH_MIN_DURATION_MS = 350;
const unsigned long BREATH_MAX_DURATION_MS = 10000;


const unsigned long RR_INSTANT_TIMEOUT_MS = 18000;   // khong co nhip moi >12s thi RR nhanh ve ---
const unsigned long RR_OFFICIAL_TIMEOUT_MS = 20000;  // khong giu RR chinh thuc qua lau de tranh hien so cu khi khong tho


#define MIN_BREATHS_FOR_RR     2        // V47: can 2 nhip lien tiep moi cong nhan RR, giam nhip gia khi de tren ban
#define MIN_BREATHS_FOR_ALERT  3        // nhung canh bao RR cao dung RR nhanh can >=3 nhip de giam bao gia

// =====================================================
// GIOI HAN RR DUOC CHAP NHAN DE HIEN THI / GUI DI
// NGUYEN TAC QUAN TRONG:
// - Thuat toan Flex van DEM TAT CA cac nhip tho hop le bat cu luc nao
//   neu tin hieu co du chu ky: tang -> dinh -> giam.
// - KHONG bo qua RR thap 2-4 neu do la ket qua dem duoc tu nhip tho hop le.
// - De tranh nhieu khi cam bien dung yen, RR < 6 KHONG SOS ngay lap tuc,
//   ma can lap lai qua nhieu cua so moi nang muc canh bao.
// - RR = 0 nghia la chua co nhip tho hop le / chua du du lieu.
// =====================================================
#define RR_MIN_VALID           1
#define RR_MAX_VALID           60


int flexReadings[FILTER_SIZE];
int flexIndex = 0;
long flexTotal = 0;


int rawFlex = 0;
int filteredFlex = 0;


float baselineFlexF = 0;
int baselineFlex = 0;
int deltaFlex = 0;


int calibrationNoise = 0;


bool breathCandidate = false;
unsigned long breathCandidateStart = 0;
int candidateStartDelta = 0;
int breathPeakDelta = 0;
int breathPeakFlex = 0;   // Gia tri ADC/Flex_filtered tai dinh that cua nhip tho
int breathRisingSamples = 0;
int breathFallingSamples = 0;
int lastDeltaFlexForDetection = 0;
int lastFilteredFlexForDetection = 0;
int lastRawFlexForDetection = 0;

// V47: xac nhan phien tho. Nhip dau chi la ung vien, nhip thu 2 hop le moi cong nhan.
bool rrSessionConfirmed = false;
bool pendingFirstBreath = false;
unsigned long pendingFirstBreathTime = 0;
const unsigned long PENDING_FIRST_BREATH_TIMEOUT_MS = 15000;

unsigned long lastQuietFlexTime = 0;
unsigned long flexSettleUntil = 0;
unsigned long highDeltaStartTime = 0;


int breathCount = 0;
int validBreathStreak = 0;


unsigned long lastBreathTime = 0;
unsigned long rrWindowStart = 0;
unsigned long lastFlexSample = 0;
unsigned long lastRRUpdateTime = 0;


int currentRR = 0;
int instantRR = 0;
bool instantRRValid = false;


unsigned long intervalSum = 0;
int intervalCount = 0;


bool rrWindowUpdated = false;


int rrLowWarnRepeat = 0;
int rrLowHighRepeat = 0;
int rrVeryLowRepeat = 0;   // RR 1-5: chi canh bao manh khi lap lai, tranh nhieu/tho hut khong deu


// =====================================================
// RR KIEM THU DO CHINH XAC - DEM TRONG 60 GIAY
// Dung de so sanh voi nhip tho tham chieu: 12, 15, 20, 25 lan/phut.
// Moi lan test, chi can doi RR_REFERENCE_TARGET ben duoi.
// Neu khong can test do chinh xac, de RR_REFERENCE_TARGET = 0.
// =====================================================
const unsigned long RR_TEST_WINDOW_MS = 60000UL;
const unsigned long RR_NO_BREATH_RESET_MS = 60000UL;  // RR=--- qua 1 phut thi reset cua so test 60s
const int RR_REFERENCE_TARGET = 15;   // DOI THANH 12, 15, 20 HOAC 25 KHI TEST

int rr60s = 0;
int rrTestBreathCount = 0;
unsigned long rrTestWindowStart = 0;
bool rrTestWindowReady = false;
bool rrNoBreathResetPrinted = false;

float rrError = 0.0;
float rrAccuracy = 0.0;

// Khoa dem RR khi Flex chua co dau hieu deo on dinh tren bung.
// Luu y: Flex analog khong the nhan biet deo 100%, day la bo loc giam dem gia khi cam bien de ngoai.
bool flexWorn = false;
unsigned long flexWornStartTime = 0;
const int FLEX_WORN_RAW_MIN = 150;
const int FLEX_WORN_RAW_MAX = 3950;
const int FLEX_WORN_DELTA_MAX = 260;
const unsigned long FLEX_WORN_CONFIRM_MS = 2000;


// =====================================================
// NTC10K
// =====================================================
const float BETA = 3950.0;
const float R25 = 10000.0;
const float SERIES_RESISTOR = 10000.0;
const float T0 = 298.15;


// Neu nhiet do cao gia, giam: 9.5 -> 8.0 -> 7.0
// Neu nhiet do thap gia, tang: 9.5 -> 10.5 -> 11.5
float tempOffset = 9.5;
// GHI CHU QUAN TRONG:
// Log thuc te cua ban khi kep nach lien tuc chi hien 24-27 do C,
// trong khi nhiet do nach thuong can gan 35.5-37.5 do C sau khi on dinh.
// Vi vay ban nay bu +9.5 do C de dua NTC ve vung dung cho mo hinh thu nghiem.
// Cach can chinh hop le khi bao ve:
//   1) Kep NTC vao nach 2-3 phut.
//   2) Do song song bang nhiet ke that.
//   3) Neu he thong thap hon nhiet ke X do C -> tang tempOffset them X.
//   4) Neu he thong cao hon nhiet ke X do C -> giam tempOffset di X.
// Vi du: nhiet ke that 36.7, he thong 35.9 => tang tempOffset them 0.8.


const int NTC_FILTER_SIZE = 10;
int ntcReadings[NTC_FILTER_SIZE];
int ntcIndex = 0;
long ntcTotal = 0;


float currentTemp = 0.0;


// =====================================================
// CANH BAO HIEN TAI
// =====================================================
int alertLevel = 0;
String alertMessage = "DANG KHOI DONG";


// =====================================================
// CANH BAO SOM TRUOC 5 PHUT - KHONG DUNG AI
// Logic ngan gon:
// - 3 phut dau: on dinh sau khi deo cam bien.
// - RR co the bi RR=--- tam thoi nen KHONG reset 300s vi mat RR ngan.
// - Sau 3 phut dau: thu du lieu ngam 2 phut, sau do du bao nguy co truoc 5 phut.
// - Neu RR/SpO2/HR/T mat ngan han, dung gia tri hop le gan nhat trong gioi han cho phep.
// =====================================================
const unsigned long EARLY_SAMPLE_INTERVAL_MS = 1000;
const unsigned long EARLY_STABILIZATION_MS = 180000UL;      // 3 phut dau on dinh cam bien
const unsigned long EARLY_ANALYSIS_MS = 120000UL;           // 2 phut thu du lieu ngam
const unsigned long EARLY_FORECAST_MS = 300000UL;           // du bao nguy co truoc 5 phut
const unsigned long EARLY_PREDICT_INTERVAL_MS = 120000UL;     // sau khi san sang, moi 2 phut dua ra 1 ket qua du bao moi
const int EARLY_BUFFER_SIZE = 900;                          // luu toi da 15 phut mau 1 giay
const int EARLY_MIN_VALID_SAMPLES_120S = 80;                 // toi thieu 80 mau hop le trong 2 phut de du bao

// Gioi han mat du lieu cho SpO2/HR/Nhiet do trong cua so 2 phut.
// Rieng RR KHONG dung quy tac "mat >15 lan" de khoa du bao,
// vi RR la tin hieu theo chu ky tho, khong phai chi so co gia tri moi giay nhu SpO2/HR.
// Thay vao do, RR duoc kiem tra bang thoi gian tu lan RR hop le gan nhat.
const int EARLY_MAX_MISSING_PER_VITAL_120S = 36;

// Cho phep mat tin hieu ngan han ma KHONG reset giai doan on dinh/du bao
const unsigned long EARLY_RR_HOLD_MS = 60000UL;             // RR mat ngan: giu RR hop le gan nhat toi da 60s cho CANH BAO SOM
const unsigned long EARLY_RR_MAX_GAP_FOR_PREDICT_MS = 75000UL; // neu khong co RR hop le >75s thi KHONG du bao som
const unsigned long EARLY_MAX_HOLD_MS = 30000UL;            // SpO2/HR mat ngan: giu toi da 30s cho canh bao som
const unsigned long EARLY_TEMP_HOLD_MS = 20000UL;           // Nhiet do mat ngan: giu toi da 20s
const unsigned long EARLY_DEVICE_OFF_RESET_MS = 60000UL;    // Mat toan bo cam bien >60s moi reset hanh trinh

struct VitalSample {
  unsigned long t;
  int rr;
  int spo2;
  int hr;
  float temp;
  bool valid;
  bool rrRawOk;
  bool spo2RawOk;
  bool hrRawOk;
  bool tempRawOk;
};

VitalSample vitalBuffer[EARLY_BUFFER_SIZE];
int vitalBufferIndex = 0;
int vitalBufferCount = 0;

unsigned long lastEarlySample = 0;
unsigned long earlyStableStart = 0;
unsigned long earlyInitialCompletedTime = 0;
unsigned long earlyLastPredictTime = 0;
int earlyPredictionCount = 0;
int earlyNextPredictLeftSec = 0;
int earlyStableLeftSec = 180;

// Sau khi hoan thanh 3 phut dau, bien nay GIU true.
// Neu sau do mat MAX/RR trong thoi gian ngan, he thong KHONG quay lai cho 3 phut nua.
bool earlyInitialStabilized = false;

bool earlyPredictReady = false;
int earlyWarningLevel = 0;
String earlyWarningMessage = "DANG CHO DU 4 CHI SO";
String earlyWarningConclusion = "CHUA KET LUAN - CHUA DU 4 CHI SO";

// Gia tri hop le gan nhat de tranh RR=--- ngan han lam reset lien tuc
int earlyLastRR = 0;
int earlyLastSpO2 = 0;
int earlyLastHR = 0;
float earlyLastTemp = 0.0;
unsigned long earlyLastRRTime = 0;
unsigned long earlyLastMaxTime = 0;
unsigned long earlyLastTempTime = 0;
unsigned long earlyLastAnySensorTime = 0;
int earlyValidSamplesLast90 = 0;
int earlyValidSamplesPrev90 = 0;
int earlyTotalSamplesLast90 = 0;
int earlyMissingRRLast90 = 0;
int earlyMissingSpO2Last90 = 0;
int earlyMissingHRLast90 = 0;
int earlyMissingTempLast90 = 0;

float rrTrendPerMin = 0.0;
float spo2TrendPerMin = 0.0;
float hrTrendPerMin = 0.0;
float tempTrendPerMin = 0.0;

float rrPred2Min = 0.0;
float rrPred5Min = 0.0;
float spo2Pred2Min = 0.0;
float spo2Pred5Min = 0.0;
float hrPred2Min = 0.0;
float hrPred5Min = 0.0;
float tempPred2Min = 0.0;
float tempPred5Min = 0.0;

// Khai bao truoc cho ham hien thi trang thai canh bao som
bool isEarlyMissingOverLimit();


// =====================================================
// WIFI + MQTT
// =====================================================
WiFiClient espClient;
PubSubClient mqttClient(espClient);


bool wifiConnected = false;
bool mqttConnected = false;


unsigned long lastWiFiRetry = 0;
unsigned long lastNTCRead = 0;
unsigned long lastSerialUpdate = 0;
unsigned long lastOLEDUpdate = 0;
unsigned long lastMQTTSend = 0;
unsigned long lastThingSpeakSend = 0;

// =====================================================
// SKETCH LAYOUT
// This file holds the settings, global state, setup() and loop().
// The other tabs hold the functions, grouped by job:
//   helpers.ino        readiness checks, status text, JSON escape, buzzer
//   respiration.ino    flex sensor, breath detection, respiration rate
//   temperature.ino    NTC 10K temperature
//   max30102.ino       heart rate and SpO2
//   alerts.ino         current alert level 0-3
//   early_warning.ino  5-minute trend forecast
//   connectivity.ino   WiFi, MQTT, ThingSpeak
//   display.ino        OLED and Serial output
// =====================================================



// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(2000);


  Serial.println();
  Serial.println("==========================================");
  Serial.println(" COPD MONITOR - ESP32-S3");
  Serial.println(" Ban cap nhat V47: MAX GPIO10/9 + doc HR/SpO2 khong khoa boi RAW + giam RR gia tren ban");
  Serial.println(" Canh bao hien tai: RR + SpO2 + HR + Nhiet do");
  Serial.println(" Canh bao som: khong reset vi RR=--- ngan, du bao truoc 5 phut");
  Serial.println("==========================================");
  Serial.print("RR_REFERENCE_TARGET = ");
  Serial.println(RR_REFERENCE_TARGET);


  pinMode(FLEX_PIN, INPUT);
  pinMode(NTC_PIN, INPUT);


#if USE_BUZZER
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
#endif


  analogReadResolution(12);
  analogSetAttenuation(ADC_11db);


  calibrateFlex();


  int initNTC = analogRead(NTC_PIN);


  for (int i = 0; i < NTC_FILTER_SIZE; i++) {
    ntcReadings[i] = initNTC;
  }


  ntcTotal = initNTC * NTC_FILTER_SIZE;


  currentTemp = readTemperature();


  initMAX30102();


  Serial.println("Khoi dong OLED...");
  u8g2.begin();
  u8g2.clearBuffer();
  u8g2.setFont(u8g2_font_ncenB08_tr);
  u8g2.setCursor(8, 32);
  u8g2.print("COPD START");
  u8g2.sendBuffer();


  connectWiFi(true);


  if (wifiConnected) {
    connectMQTT();
  }


  resetEarlyWarning("DANG CHO DU 4 CHI SO: RR + SpO2 + HR + Nhiet do");


  Serial.println();
  Serial.println("HE THONG SAN SANG - V47 MAX/FLEX FIX");
  Serial.println("Flex doc moi 20ms, RR dem tang dan 1/1 phut, 2/1 phut...");
  Serial.println("NTC doc moi 300ms");
  Serial.println("MAX30102 doc moi 0.5 giay, giu GPIO10/9, khong restart khi chi la chua co tay");
  Serial.println("Serial cap nhat moi 1 giay");
  Serial.println("OLED cap nhat moi 0.5 giay");
  Serial.println("MQTT gui moi 1 giay");
  Serial.println("ThingSpeak: TAM TAT de tranh khung, du lieu app gui qua MQTT");
  Serial.println("Canh bao som: khong reset vi RR=--- ngan, du bao truoc 5 phut");
  Serial.println("==========================================");
}


// =====================================================
// LOOP
// =====================================================
void loop() {
  // 1. Doc Flex lien tuc moi 20ms
  updateBreathingRate();


  // 2. Doc NTC moi 300ms
  updateTemperatureFast();


  // 3. Giu MAX30102 hoat dong
  keepMAX30102Alive();


  // 4. Doc HR/SpO2 moi 1 giay
  updateHRandSpO2();


  // 5. Danh gia canh bao hien tai
  evaluateAlert();


  // 5b. Danh gia canh bao som truoc 5 phut
  evaluateEarlyWarning();


  // 6. In Serial moi 1 giay
  outputSerialStatus();


  // 7. Cap nhat OLED moi 1 giay
  displayOLED();


  // 8. MQTT loop
  if (mqttClient.connected()) {
    mqttClient.loop();
  }


  // 9. Gui MQTT moi 1 giay
  sendMQTTData();


  // 10. Gui ThingSpeak moi 15 giay
  sendThingSpeakData();


  delay(5);
}

