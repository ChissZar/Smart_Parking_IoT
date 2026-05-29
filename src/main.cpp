#include <WiFi.h>
#include <HTTPClient.h>
#include <ESP32Servo.h>
#include <LiquidCrystal_I2C.h>

// ============================================================
// CẤU HÌNH WIFI & FIREBASE
// ============================================================
const char* AP_SSID      = "Wokwi-GUEST";
const char* AP_PASSWORD  = "";
const char* FIREBASE_URL =
  "https://smart-parking-17f85-default-rtdb.asia-southeast1.firebasedatabase.app/ParkingData.json";

// ============================================================
// CHÂN GPIO 
// ============================================================
constexpr int IN_TRIG   = 5;
constexpr int IN_ECHO   = 18;
constexpr int IN_SERVO  = 13;
constexpr int IN_BTN    = 35; 

constexpr int OUT_TRIG  = 19;
constexpr int OUT_ECHO  = 23;
constexpr int OUT_SERVO = 14;
constexpr int OUT_BTN   = 36; 

constexpr int FIRE_PIN   = 34;
constexpr int BUZZER_PIN = 12;

constexpr int NUM_SLOTS = 4;
const int SLOT_GREEN[NUM_SLOTS] = {26, 15,  0, 16};
const int SLOT_RED  [NUM_SLOTS] = {27,  2,  4, 17};

// 4 chân nối với 4 công tắc trên Wokwi (VN=39, 32, 33, 25)
constexpr int SLOT_PINS[NUM_SLOTS] = {39, 32, 33, 25}; 
bool slotState[NUM_SLOTS] = {false, false, false, false};

// ============================================================
// HẰNG SỐ
// ============================================================
constexpr int           DIST_DETECT_CM     = 10;
constexpr int           FIRE_ON_THRESHOLD  = 2500;
constexpr int           FIRE_OFF_THRESHOLD = 2000;
constexpr unsigned long SERVO_OPEN_MS      = 4000; 
constexpr unsigned long FIRE_HTTP_MS       = 1500;
constexpr unsigned long FIRE_BLINK_MS      = 150;
constexpr unsigned long SENSOR_TO_US       = 30000; 
constexpr unsigned long DEBOUNCE_MS        = 50;   
constexpr unsigned long TICKET_PRICE       = 5000;

constexpr int I2C_SDA = 21;
constexpr int I2C_SCL = 22;

// ============================================================
// BIẾN TRẠNG THÁI
// ============================================================
int           parkedCars     = 0;
int           slotsAvailable = NUM_SLOTS;
unsigned long totalRevenue   = 0;
int           totalCarsServed = 0;

bool          fireAlarmActive = false;
bool          dataDirty       = true;

// CỜ HIỆU ĐA LUỒNG (Báo cho Core 0 biết cần đẩy mạng)
volatile bool needFirebaseUpdate = false; 

bool lastInBtnState  = HIGH;
bool lastOutBtnState = HIGH;

// ============================================================
// LCD & BỘ ĐỆM
// ============================================================
LiquidCrystal_I2C lcd(0x27, 16, 2);
struct LcdCache { String row0, row1; };
LcdCache lcdCache;
String screenBuf[2]; 

void printLCD(uint8_t row, const String& rawText) {
  String text = rawText;
  if (text.length() > 16) text = text.substring(0, 16);
  while (text.length() < 16) text += ' ';

  String& slot = (row == 0) ? lcdCache.row0 : lcdCache.row1;
  if (text == slot) return; 
  slot = text;
  lcd.setCursor(0, row);
  lcd.print(text);
}

Servo inServo, outServo;
enum GateState { GATE_IDLE, GATE_WAIT_CARD, GATE_OPENING, GATE_DENIED };
GateState     inGateState  = GATE_IDLE;
GateState     outGateState = GATE_IDLE;
unsigned long inGateUntil  = 0;
unsigned long outGateUntil = 0;
unsigned long lastInBtnMs  = 0;
unsigned long lastOutBtnMs = 0;
bool          inCarDone    = false;
bool          outCarDone   = false;

// ============================================================
// HÀM PHỤ TRỢ
// ============================================================
long readDistanceCM(int trig, int echo) {
  digitalWrite(trig, LOW);  delayMicroseconds(2);
  digitalWrite(trig, HIGH); delayMicroseconds(10);
  digitalWrite(trig, LOW);
  unsigned long dur = pulseIn(echo, HIGH, SENSOR_TO_US);
  return (dur == 0) ? 999L : (long)(dur * 0.034 / 2);
}

bool isButtonPressed(int pin, bool& lastState, unsigned long& lastMs) {
  bool currentState = digitalRead(pin);
  bool pressed = false;
  if (currentState == LOW && lastState == HIGH) {
    if (millis() - lastMs > DEBOUNCE_MS) {
      pressed = true;
      lastMs = millis();
    }
  }
  lastState = currentState;
  return pressed;
}

void updateSlotLEDs() {
  if (parkedCars < 0)         parkedCars = 0;
  if (parkedCars > NUM_SLOTS) parkedCars = NUM_SLOTS;

  int newAvail = NUM_SLOTS - parkedCars;
  if (newAvail != slotsAvailable) {
    slotsAvailable = newAvail;
    dataDirty = true;
  }

  bool anyChange = false;
  for (int i = 0; i < NUM_SLOTS; i++) {
    bool occupied = (digitalRead(SLOT_PINS[i]) == LOW); 
    if (slotState[i] != occupied) {
      slotState[i] = occupied;
      anyChange = true;
    }
    digitalWrite(SLOT_GREEN[i], occupied ? LOW  : HIGH);
    digitalWrite(SLOT_RED  [i], occupied ? HIGH : LOW );
  }
  if (anyChange) dataDirty = true;
}

bool handleFireAlarm() {
  int smokeLevel = analogRead(FIRE_PIN);
  bool smoke = fireAlarmActive ? (smokeLevel > FIRE_OFF_THRESHOLD) : (smokeLevel > FIRE_ON_THRESHOLD);

  if (smoke) {
    if (!fireAlarmActive) {
      fireAlarmActive = true;
      dataDirty = true;
      inServo.write(90);  inGateState  = GATE_IDLE;
      outServo.write(90); outGateState = GATE_IDLE;
    }
    bool blink = ((millis() / FIRE_BLINK_MS) % 2 == 0);
    digitalWrite(BUZZER_PIN, blink ? HIGH : LOW);
    if (blink) lcd.backlight(); else lcd.noBacklight();

    for (int i = 0; i < NUM_SLOTS; i++) {
      digitalWrite(SLOT_GREEN[i], LOW);
      digitalWrite(SLOT_RED  [i], blink ? HIGH : LOW);
    }
    return true;
  }

  if (fireAlarmActive) {
    fireAlarmActive = false;
    digitalWrite(BUZZER_PIN, LOW);
    lcd.backlight();
    inServo.write(0); outServo.write(0);
    lcdCache.row0 = ""; lcdCache.row1 = ""; 
    updateSlotLEDs();
    dataDirty = true;
  }
  return false;
}

void handleInGate() {
  long dist     = readDistanceCM(IN_TRIG, IN_ECHO);
  bool carHere  = (dist > 0 && dist < DIST_DETECT_CM);
  bool btnPress = isButtonPressed(IN_BTN, lastInBtnState, lastInBtnMs);
  if (!carHere) inCarDone = false;

  switch (inGateState) {
    case GATE_IDLE:
      if (carHere && !inCarDone) {
        inGateState = (slotsAvailable > 0) ? GATE_WAIT_CARD : GATE_DENIED;
        if (inGateState == GATE_DENIED) inGateUntil = millis() + 3000;
      }
      break;
    case GATE_WAIT_CARD:
      screenBuf[0] = "  CAR DETECTED  "; screenBuf[1] = "PRESS FOR TICKET";
      if (!carHere) { inGateState = GATE_IDLE; break; }
      if (btnPress) {
        parkedCars++; updateSlotLEDs(); inServo.write(90);
        inGateUntil = millis() + SERVO_OPEN_MS; inGateState = GATE_OPENING; inCarDone = true;
        screenBuf[0] = "  PLEASE ENTER  "; screenBuf[1] = " BARRIER OPENED ";
      }
      break;
    case GATE_OPENING:
      screenBuf[0] = "  PLEASE ENTER  "; screenBuf[1] = " BARRIER OPENED ";
      if (millis() >= inGateUntil) { inServo.write(0); inGateState = GATE_IDLE; }
      break;
    case GATE_DENIED:
      screenBuf[0] = "  PARKING FULL  "; screenBuf[1] = " PLEASE U-TURN  ";
      if (millis() >= inGateUntil) inGateState = GATE_IDLE;
      break;
  }
}

void handleOutGate() {
  long dist     = readDistanceCM(OUT_TRIG, OUT_ECHO);
  bool carHere  = (dist > 0 && dist < DIST_DETECT_CM);
  bool btnPress = isButtonPressed(OUT_BTN, lastOutBtnState, lastOutBtnMs);
  if (!carHere) outCarDone = false;

  switch (outGateState) {
    case GATE_IDLE:
      if (carHere && !outCarDone) {
        outGateState = (parkedCars > 0) ? GATE_WAIT_CARD : GATE_DENIED;
        if (outGateState == GATE_DENIED) outGateUntil = millis() + 3000;
      }
      break;
    case GATE_WAIT_CARD:
      screenBuf[0] = "EXIT: CAR FOUND "; screenBuf[1] = "  PRESS TO PAY  ";
      if (!carHere) { outGateState = GATE_IDLE; break; }
      if (btnPress) {
        parkedCars--; totalCarsServed++; totalRevenue += TICKET_PRICE; updateSlotLEDs();
        outServo.write(90); outGateUntil = millis() + SERVO_OPEN_MS; outGateState = GATE_OPENING; outCarDone = true;
        screenBuf[0] = "FEE: 5,000 VND  "; screenBuf[1] = "HAVE A SAFE TRIP";
      }
      break;
    case GATE_OPENING:
      screenBuf[0] = "FEE: 5,000 VND  "; screenBuf[1] = "HAVE A SAFE TRIP";
      if (millis() >= outGateUntil) { outServo.write(0); outGateState = GATE_IDLE; }
      break;
    case GATE_DENIED:
      screenBuf[0] = " PARKING EMPTY  "; screenBuf[1] = " NO CAR TO EXIT ";
      if (millis() >= outGateUntil) outGateState = GATE_IDLE;
      break;
  }
}

void sendDataToFirebase(bool force = false, unsigned long httpTimeoutMs = 800) {
  if (WiFi.status() != WL_CONNECTED) return;
  bool inOpen = (inGateState == GATE_OPENING || fireAlarmActive);
  bool outOpen = (outGateState == GATE_OPENING || fireAlarmActive);
  String json = "{";
  json += "\"slotsAvailable\":"   + String(slotsAvailable) + ",";
  json += "\"physicalEmpty\":"    + String(slotsAvailable) + ",";
  json += "\"carsInTransit\":0,";
  json += "\"fireAlarm\":"        + String(fireAlarmActive ? "true" : "false") + ",";
  json += "\"inGateOpen\":"       + String(inOpen ? "true" : "false") + ","; // Báo cổng vào
  json += "\"outGateOpen\":"      + String(outOpen ? "true" : "false") + ","; // Báo cổng ra
  json += "\"totalCarsServed\":"  + String(totalCarsServed) + ",";
  json += "\"totalRevenue\":"     + String(totalRevenue) + ",";
  json += "\"slots\":[";
  for (int i = 0; i < NUM_SLOTS; i++) {
    json += slotState[i] ? "1" : "0"; 
    if (i < NUM_SLOTS - 1) json += ",";
  }
  json += "]}";

  HTTPClient http;
  http.begin(FIREBASE_URL);
  http.setTimeout(httpTimeoutMs);
  http.addHeader("Connection",    "close");
  http.addHeader("Content-Type",  "application/json");
  http.PUT(json);
  http.end();
}

// ============================================================
// HÀM CHẠY ĐỘC LẬP TRÊN CORE 0 (NÃO 2) ĐỂ GỬI FIREBASE
// ============================================================
void firebaseTask(void * pvParameters) {
  for (;;) {
    if (needFirebaseUpdate) {
      needFirebaseUpdate = false;      // Gỡ cờ xuống
      sendDataToFirebase(true, 2000);  
    }
    vTaskDelay(100 / portTICK_PERIOD_MS); // Nghỉ 0.1s nhường CPU
  }
}

// ============================================================
// SETUP
// ============================================================
void setup() {
  Serial.begin(115200);

  pinMode(IN_TRIG,  OUTPUT); pinMode(IN_ECHO,  INPUT);
  pinMode(OUT_TRIG, OUTPUT); pinMode(OUT_ECHO, INPUT);
  
  pinMode(IN_BTN,  INPUT); 
  pinMode(OUT_BTN, INPUT); 
  lastInBtnState = digitalRead(IN_BTN);
  lastOutBtnState = digitalRead(OUT_BTN);

  pinMode(FIRE_PIN,   INPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  for (int i = 0; i < NUM_SLOTS; i++) {
    pinMode(SLOT_GREEN[i], OUTPUT); pinMode(SLOT_RED[i], OUTPUT);
  }
  
  pinMode(39, INPUT); 
  pinMode(32, INPUT_PULLUP);
  pinMode(33, INPUT_PULLUP);
  pinMode(25, INPUT_PULLUP);

  inServo.attach(IN_SERVO);   inServo.write(0);
  outServo.attach(OUT_SERVO); outServo.write(0);

  Wire.begin(I2C_SDA, I2C_SCL);
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcdCache.row0 = ""; lcdCache.row1 = "";

  printLCD(0, " CONNECTING...  ");
  printLCD(1, "WiFi: " + String(AP_SSID));
  WiFi.begin(AP_SSID, AP_PASSWORD, 6);
  while (WiFi.status() != WL_CONNECTED) { delay(250); Serial.print("."); }
  
  updateSlotLEDs();
  printLCD(0, " SYSTEM READY!  ");
  printLCD(1, "IP: " + WiFi.localIP().toString());
  
  // ĐÁNH THỨC NÃO 2 VÀ GIAO NHIỆM VỤ FIREBASE
  xTaskCreatePinnedToCore(
    firebaseTask,   // Tên hàm chạy
    "FirebaseTask", // Tên luồng
    8192,           // RAM cấp cho luồng
    NULL,
    1,              // Độ ưu tiên
    NULL,
    0               // Pin vào Core 0 (Não 2)
  );
  
  needFirebaseUpdate = true; // Lần gửi dữ liệu đầu tiên
  delay(1500);
}

// ============================================================
// LOOP - CHẠY TRÊN CORE 1 (NÃO 1)
// ============================================================
void loop() {
  updateSlotLEDs();

  screenBuf[0] = " SMART PARKING  ";
  screenBuf[1] = "Available: " + String(slotsAvailable) + "/" + String(NUM_SLOTS);

  handleInGate();
  handleOutGate();

  if (handleFireAlarm()) {
    screenBuf[0] = "!!!FIRE ALARM!!!";
    screenBuf[1] = " EVACUATE NOW!  ";
    if (dataDirty) needFirebaseUpdate = true; 
  }

  static bool lastGateOpen = false;
  bool currentGateOpen = (inGateState == GATE_OPENING || outGateState == GATE_OPENING);
  if (currentGateOpen != lastGateOpen) {
    lastGateOpen = currentGateOpen;
    dataDirty = true; 
  }

  printLCD(0, screenBuf[0]);
  printLCD(1, screenBuf[1]);

  // Nếu có thay đổi (gạt công tắc, mở cổng), Bật Cờ hiệu cho Core 
  if (dataDirty) {
    needFirebaseUpdate = true;
    dataDirty = false; 
  }

  delay(10); 
}