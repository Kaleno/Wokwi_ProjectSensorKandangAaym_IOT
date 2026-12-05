#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>
#include <ESP32Servo.h>
#include <LiquidCrystal_I2C.h>

// Definisi Pin sesuai Gambar Desain
#define DHTPIN 15
#define DHTTYPE DHT22
#define MQ2_PIN 34
#define POT_PIN 35
#define SERVO_PIN 13
#define RELAY_PIN 12
#define BUZZER_PIN 14

// Inisialisasi Objek
DHT dht(DHTPIN, DHTTYPE);
Servo ventilasiServo;
LiquidCrystal_I2C lcd(0x27, 16, 2);
WiFiClient espClient;
PubSubClient client(espClient);

// Konfigurasi WiFi & MQTT (Sinkron dengan index.html)
const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.emqx.io";
const char* topic_pub = "kandang/esp32/kontrol";
const char* topic_sub = "kandang/esp32/kontrol/cmd";

// Variabel Kontrol & Batas (Sinkron dengan Web)
float maxTemp = 32.0;
int maxGas = 300;
bool manualMode = false;
int manualFan = 0;
int manualServo = 0;
int manualBuzzer = 0;

// Menerima perintah dari Web Dashboard (saat Mode Manual / Override aktif)
void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) {
    msg += (char)payload[i];
  }

  manualMode = (msg.indexOf("\"mode\":\"MANUAL\"") != -1);

  // Sinkron threshold dari web jika dikirim
  int mtIdx = msg.indexOf("\"maxTemp\":");
  if (mtIdx != -1) {
    maxTemp = msg.substring(mtIdx + 10).toFloat();
  }
  int mgIdx = msg.indexOf("\"maxGas\":");
  if (mgIdx != -1) {
    maxGas = msg.substring(mgIdx + 9).toInt();
  }

  if (msg.indexOf("\"fan\":1") != -1) manualFan = 1;
  else if (msg.indexOf("\"fan\":0") != -1) manualFan = 0;

  if (msg.indexOf("\"servo\":90") != -1) manualServo = 90;
  else if (msg.indexOf("\"servo\":0") != -1) manualServo = 0;

  if (msg.indexOf("\"buzzer\":1") != -1) manualBuzzer = 1;
  else if (msg.indexOf("\"buzzer\":0") != -1) manualBuzzer = 0;
}

void setup_wifi() {
  delay(10);
  lcd.setCursor(0, 0);
  lcd.print("Konek WiFi...");
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }
  lcd.clear();
  lcd.print("WiFi Terhubung!");
  delay(800);
}

void reconnect() {
  while (!client.connected()) {
    String clientId = "ESP32-Kandang-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      client.subscribe(topic_sub);
    } else {
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, LOW);
  noTone(BUZZER_PIN);

  dht.begin();
  ventilasiServo.attach(SERVO_PIN);
  ventilasiServo.write(0);

  lcd.init();
  lcd.backlight();

  setup_wifi();
  client.setServer(mqtt_server, 1883);
  client.setBufferSize(512);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    reconnect();
  }
  client.loop();

  // 1. Baca Sensor DHT22, MQ-2, dan POT-1
  float suhu = dht.readTemperature();
  float kelembaban = dht.readHumidity();
  int rawGas = analogRead(MQ2_PIN);
  int rawPot = analogRead(POT_PIN);

  // Petakan skala analog (0-4095) ke skala slider Web (50-600 PPM & 24-38°C)
  int gasPPM = map(rawGas, 0, 4095, 50, 600);
  float setpointSuhu = map(rawPot, 0, 4095, 24, 38);

  if (isnan(suhu) || isnan(kelembaban)) {
    Serial.println("Gagal membaca DHT22!");
    return;
  }

  // 2. Logika Kontrol Otomatis vs Manual dari Web
  bool tempDanger = (suhu > maxTemp || suhu > setpointSuhu);
  bool gasDanger = (gasPPM > maxGas);

  bool fanActive = manualMode ? (manualFan == 1) : (tempDanger || gasDanger);
  int servoAngle = manualMode ? manualServo : (tempDanger ? 90 : 0);
  bool buzzerActive = manualMode ? (manualBuzzer == 1) : (tempDanger || gasDanger);

  // Eksekusi Aktuator
  digitalWrite(RELAY_PIN, fanActive ? HIGH : LOW);
  ventilasiServo.write(servoAngle);
  if (buzzerActive) {
    tone(BUZZER_PIN, 1000);
  } else {
    noTone(BUZZER_PIN);
  }

  // 3. Tampilkan di LCD 1602
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("T:"); lcd.print(suhu, 0);
  lcd.print("C S:"); lcd.print(setpointSuhu, 0);
  lcd.print("C H:"); lcd.print(kelembaban, 0); lcd.print("%");

  lcd.setCursor(0, 1);
  lcd.print("GAS:"); lcd.print(gasPPM);
  lcd.print(buzzerActive ? " BAHAYA!" : (fanActive ? " FAN:ON" : " AMAN"));

  // 4. Kirim Data JSON ke Web Dashboard
  String payload = "{\"source\":\"ESP32\",\"temp\":" + String(suhu, 1) +
                   ",\"hum\":" + String(kelembaban, 0) +
                   ",\"gas\":" + String(gasPPM) +
                   ",\"setpoint\":" + String(setpointSuhu, 0) + "}";
  bool ok = client.publish(topic_pub, payload.c_str());
  Serial.print(ok ? "[MQTT OK] " : "[MQTT FAIL] ");
  Serial.println(payload);

  delay(2000);
}
