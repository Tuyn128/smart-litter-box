#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ESP32Servo.h>
#include <HX711.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// ===== WIFI & HIVEMQ CLOUD =====
const char* ssid       = "Wokwi-GUEST";
const char* password   = "";
const char* mqtt_host  = "acaa4bc110e04467a093e48d921e2163.s1.eu.hivemq.cloud";
const int   mqtt_port  = 8883;
const char* mqtt_user  = "petlitter01";
const char* mqtt_pass  = "Tungzuke411!";

// ===== MQTT TOPICS =====
const char* TOPIC_TELEMETRY = "petlitter/device01/telemetry";
const char* TOPIC_EVENT     = "petlitter/device01/event";
const char* TOPIC_STATUS    = "petlitter/device01/status";
const char* TOPIC_CMD_CLEAN = "petlitter/device01/cmd/clean";
const char* TOPIC_CMD_STOP  = "petlitter/device01/cmd/stop";

// ===== PINS =====
#define PIR_PIN   27
#define HX_DT     32
#define HX_SCK    33
#define SERVO_PIN 18

// ===== OBJECTS =====
WiFiClientSecure espClient;
PubSubClient mqtt(espClient);
Servo drumServo;
HX711 scale;
LiquidCrystal_I2C lcd(0x27, 16, 2);

// ===== STATE MACHINE =====
enum State {
  IDLE,
  CAT_DETECTED,
  WAITING,
  WARNING,
  MOVING_TO_DUMP,
  RETURNING_HOME,
  HOME_COMPLETE,
  EMERGENCY_STOP
};

State currentState = IDLE;
int servoAngle = 0;
int motorRunning = 0;
bool catDetected = false;
int pirVal = 0;
float weightKg = 0.0;

unsigned long lastTelemetry = 0;
unsigned long lastStepTime  = 0;
unsigned long stateTimer    = 0;

String stateToString(State s) {
  switch (s) {
    case IDLE:           return "IDLE";
    case CAT_DETECTED:   return "CAT_DETECTED";
    case WAITING:        return "WAITING";
    case WARNING:        return "WARNING";
    case MOVING_TO_DUMP: return "MOVING_TO_DUMP";
    case RETURNING_HOME: return "RETURNING_HOME";
    case HOME_COMPLETE:  return "HOME_COMPLETE";
    case EMERGENCY_STOP: return "EMERGENCY_STOP";
    default:             return "UNKNOWN";
  }
}

void updateLCD(String line1, String line2) {
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(line1.substring(0, 16));
  lcd.setCursor(0, 1);
  lcd.print(line2.substring(0, 16));
}

void publishEvent(const char* evt) {
  Serial.print("[EVENT] ");
  Serial.println(evt);
  if (mqtt.connected()) mqtt.publish(TOPIC_EVENT, evt);
}

void setState(State newState) {
  if (currentState == newState) return;
  currentState = newState;
  String s = stateToString(newState);
  Serial.print("STATE -> ");
  Serial.println(s);
  if (mqtt.connected()) mqtt.publish(TOPIC_STATUS, s.c_str());

  if (newState == CAT_DETECTED) {
    updateLCD("! CAT DETECTED !", "Wt: " + String(weightKg, 2) + " kg");
  } else if (newState == EMERGENCY_STOP) {
    updateLCD("EMERGENCY STOP!", "Check litter box");
  } else {
    updateLCD("State: " + s, "Wt: " + String(weightKg, 2) + " kg");
  }
}

void publishTelemetry() {
  char payload[200];
  snprintf(payload, sizeof(payload),
           "{\"pir\":%d,\"weight\":%.2f,\"cat_detected\":%s,\"motor\":%d,\"servo_angle\":%d,\"state\":\"%s\"}",
           pirVal, weightKg, catDetected ? "true" : "false",
           motorRunning, servoAngle, stateToString(currentState).c_str());
  Serial.print("[TELEMETRY] ");
  Serial.println(payload);
  if (mqtt.connected()) mqtt.publish(TOPIC_TELEMETRY, payload);
}

void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();

  Serial.print("[MQTT RECEIVE] ");
  Serial.print(topic);
  Serial.print(" -> ");
  Serial.println(msg);

  if (String(topic) == TOPIC_CMD_STOP && msg == "STOP") {
    motorRunning = 0;
    stateTimer = 0;
    publishEvent("EMERGENCY_STOP");
    setState(EMERGENCY_STOP);
    publishTelemetry();
    return;
  }

  if (String(topic) == TOPIC_CMD_CLEAN && msg == "CLEAN") {
    if (!catDetected && (currentState == IDLE || currentState == WAITING || currentState == EMERGENCY_STOP)) {
      publishEvent("CLEAN_COMMAND_RECEIVED");
      stateTimer = millis();
      setState(WARNING);
      publishTelemetry();
    } else {
      publishEvent("CLEAN_BLOCKED_CAT_INSIDE");
    }
  }
}

void connectWiFi() {
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(300);
    Serial.print(".");
  }
  Serial.println("\nWiFi Connected");
}

void connectMQTT() {
  while (!mqtt.connected()) {
    String clientId = "ESP32-PetLitter-" + String(random(1000, 9999));
    if (mqtt.connect(clientId.c_str(), mqtt_user, mqtt_pass)) {
      Serial.println("MQTT Connected");
      mqtt.subscribe(TOPIC_CMD_CLEAN);
      mqtt.subscribe(TOPIC_CMD_STOP);
      publishEvent("DEVICE_CONNECTED");
      mqtt.publish(TOPIC_STATUS, stateToString(currentState).c_str());
    } else {
      delay(2000);
    }
  }
}

void readSensors() {
  pirVal = digitalRead(PIR_PIN);
  if (scale.is_ready()) {
    weightKg = scale.get_units(3);
    if (weightKg < 0.05) weightKg = 0.0;
  }
  catDetected = (pirVal == 1 || weightKg >= 1.0);
}

void setup() {
  Serial.begin(115200);
  pinMode(PIR_PIN, INPUT);

  lcd.init();
  lcd.backlight();
  updateLCD("Smart Litter Box", "Connecting...");

  scale.begin(HX_DT, HX_SCK);
  scale.set_scale(420.0); // Chuẩn Wokwi HX711: 420 = 1kg
  scale.tare();

  drumServo.attach(SERVO_PIN);
  drumServo.write(0);

  connectWiFi();
  espClient.setInsecure();
  mqtt.setServer(mqtt_host, mqtt_port);
  mqtt.setCallback(mqttCallback);
  connectMQTT();

  updateLCD("State: IDLE", "Ready!");
  publishTelemetry();
}

void loop() {
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  readSensors();

  // ===== DUAL SAFETY CHECK =====
  if (catDetected && (currentState == WARNING || currentState == MOVING_TO_DUMP || currentState == RETURNING_HOME)) {
    motorRunning = 0;
    stateTimer = 0;
    publishEvent("EMERGENCY_STOP");
    setState(EMERGENCY_STOP);
    publishTelemetry();
  }

  // ===== STATE MACHINE =====
  switch (currentState) {
    case IDLE:
      motorRunning = 0;
      if (catDetected) {
        publishEvent("CAT_ENTER");
        setState(CAT_DETECTED);
        publishTelemetry();
      }
      break;

    case CAT_DETECTED:
      motorRunning = 0;
      if (!catDetected) {
        publishEvent("CAT_LEFT");
        setState(WAITING);
        publishTelemetry();
      }
      break;

    case WAITING:
      motorRunning = 0;
      if (catDetected) {
        publishEvent("CAT_ENTER");
        setState(CAT_DETECTED);
        publishTelemetry();
      }
      break;

    case WARNING:
      if (millis() - stateTimer >= 1500) {
        publishEvent("CLEAN_START");
        motorRunning = 1;
        setState(MOVING_TO_DUMP);
        publishTelemetry();
      }
      break;

    case MOVING_TO_DUMP:
      if (millis() - lastStepTime >= 30) {
        lastStepTime = millis();
        servoAngle += 3;
        if (servoAngle >= 180) {
          servoAngle = 180;
          drumServo.write(servoAngle);
          publishEvent("DUMP_REACHED");
          setState(RETURNING_HOME);
          publishTelemetry();
        } else {
          drumServo.write(servoAngle);
        }
      }
      break;

    case RETURNING_HOME:
      if (millis() - lastStepTime >= 30) {
        lastStepTime = millis();
        servoAngle -= 3;
        if (servoAngle <= 0) {
          servoAngle = 0;
          drumServo.write(servoAngle);
          motorRunning = 0;
          publishEvent("HOME_REACHED");
          setState(HOME_COMPLETE);
          publishTelemetry();
        } else {
          drumServo.write(servoAngle);
        }
      }
      break;

    case HOME_COMPLETE:
      publishEvent("CLEAN_COMPLETE");
      setState(IDLE);
      publishTelemetry();
      break;

    case EMERGENCY_STOP:
      motorRunning = 0;
      if (!catDetected) {
        if (stateTimer == 0) {
          stateTimer = millis(); // Mèo vừa ra -> bắt đầu đếm 5 giây
        } else if (millis() - stateTimer >= 5000) {
          stateTimer = 0;
          publishEvent("AUTO_RESUME_HOME");
          motorRunning = 1;
          setState(RETURNING_HOME); // Tự động trả lồng về góc 0°
          publishTelemetry();
        }
      } else {
        stateTimer = 0; // Mèo quay lại trong lúc đếm -> reset lại từ đầu
      }
      break;
  }

  // Gửi telemetry mỗi 2 giây
  if (millis() - lastTelemetry >= 2000) {
    lastTelemetry = millis();
    publishTelemetry();
  }
}