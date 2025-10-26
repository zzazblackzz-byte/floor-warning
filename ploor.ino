#include <WiFi.h>
#include <Firebase_ESP_Client.h>
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// ==== WIFI ====
#define WIFI_SSID "Chann"
#define WIFI_PASSWORD "tamsochin"

// ==== FIREBASE ====
#define API_KEY "AIzaSyDUgxuK6XL6DZY8jNeYKsmvsd8XYuQ_GsY"
#define DATABASE_URL "https://floor-df6a0-default-rtdb.asia-southeast1.firebasedatabase.app/"

// ==== CẢM BIẾN ====
const int trigPin = 23;
const int echoPin = 19;
const int ledPin = 2;
const int PinSensor = 18; // Flow sensor

// ==== BIẾN TOÀN CỤC ====
volatile int NumPulses = 0;
float factor_conversion = 7.11;  // Hz → L/min
float volume = 0;
float flow_L_m = 0;
unsigned long lastFlowTime = 0;
unsigned long lastFirebaseTime = 0;

FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;
bool signupOK = false;

// ==== HÀM NGẮT ====
void IRAM_ATTR CountPulse() {
  NumPulses++;
}

// ==== HÀM ĐO KHOẢNG CÁCH AN TOÀN (KHÔNG DÙNG pulseIn) ====
long readDistanceCM() {
  // Kích hoạt xung Trigger
  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);
  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);
  digitalWrite(trigPin, LOW);

  // Chờ Echo lên HIGH (timeout 25ms)
  unsigned long start = micros();
  while (digitalRead(echoPin) == LOW) {
    if (micros() - start > 25000) return -1; // timeout
  }

  // Bắt đầu đo
  start = micros();
  while (digitalRead(echoPin) == HIGH) {
    if (micros() - start > 25000) return -1; // timeout
  }

  unsigned long duration = micros() - start;
  long distance = duration / 58; // chuyển microsecond -> cm
  return distance;
}

// ==== KẾT NỐI WIFI ====
void connectWiFi() {
  Serial.print("🔌 Đang kết nối Wi-Fi");
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(500);
  }
  Serial.println("\n✅ Wi-Fi đã kết nối!");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

// ==== SETUP ====
void setup() {
  Serial.begin(115200);
  pinMode(ledPin, OUTPUT);
  pinMode(trigPin, OUTPUT);
  pinMode(echoPin, INPUT);
  pinMode(PinSensor, INPUT_PULLUP);

  attachInterrupt(digitalPinToInterrupt(PinSensor), CountPulse, RISING);
  connectWiFi();

  // Firebase setup
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;
  config.token_status_callback = tokenStatusCallback;

  if (Firebase.signUp(&config, &auth, "", "")) {
    Serial.println("✅ Đăng ký Anonymous thành công!");
    signupOK = true;
  } else {
    Serial.printf("❌ Lỗi đăng ký: %s\n", config.signer.signupError.message.c_str());
  }

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  Serial.println("✅ Hệ thống sẵn sàng gửi dữ liệu lên Firebase!");
}

// ==== LOOP ====
void loop() {
  unsigned long now = millis();

  // 1️⃣ Đo khoảng cách (HY-SRF05)
  long cm = readDistanceCM();
  if (cm > 0) {
    digitalWrite(ledPin, (cm < 10) ? HIGH : LOW);
  }

  // 2️⃣ Đo lưu lượng mỗi 1 giây (S201)
  if (now - lastFlowTime >= 1000) {
    noInterrupts();
    int pulses = NumPulses;
    NumPulses = 0;
    interrupts();

    flow_L_m = pulses / factor_conversion;
    if (flow_L_m > 0) {
      volume += (flow_L_m / 60.0);
    } else {
      volume = 0;
    }

    lastFlowTime = now;

    Serial.print("📏 Distance: ");
    Serial.print(cm);
    Serial.println(" cm");

    Serial.print("💧 Flow: ");
    Serial.print(flow_L_m, 3);
    Serial.print(" L/min\tVolume: ");
    Serial.print(volume, 3);
    Serial.println(" L");
  }

  // 3️⃣ Gửi dữ liệu Firebase mỗi 1 giây
  if (Firebase.ready() && signupOK && (now - lastFirebaseTime >= 1000)) {
    bool ok = true;
    ok &= Firebase.RTDB.setInt(&fbdo, "/sensor/ultrasonic/distance", cm);
    ok &= Firebase.RTDB.setFloat(&fbdo, "/sensor/flow/flow_L_min", flow_L_m);
    ok &= Firebase.RTDB.setFloat(&fbdo, "/sensor/flow/volume_L", volume);

    if (ok) {
      Serial.println("✅ Gửi dữ liệu Firebase thành công!");
    } else {
      Serial.print("❌ Firebase lỗi: ");
      Serial.println(fbdo.errorReason());
    }
    lastFirebaseTime = now;
  }
}
