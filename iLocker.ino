#include <SPI.h>
#include <WiFiS3.h>
#include <MFRC522.h>
#include <Wire.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <Servo.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <time.h>
#include <RTC.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

#define BLYNK_PRINT Serial
#include "arduino_secrets.h"
#include <BlynkSimpleWifi.h>

char auth[] = BLYNK_AUTH_TOKEN;
char ssid[] = SECRET_SSID;
char pass[] = SECRET_PASS;

#define RFID_VPIN           V0
#define SERVO_STATUS_VPIN   V1
#define SERVO_CONTROL_VPIN  V2
#define MPU_LOCK_VPIN       V4
#define TIMESTAMP_VPIN      V3  

#define SS_PIN  4
#define RST_PIN 7
MFRC522 rfid(SS_PIN, RST_PIN);
#define SERVO_PIN 9

#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define SCREEN_ADDRESS 0x3C
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

const char* GFORM_HOST = "docs.google.com";
const String GFORM_URL = "/forms/d/e/" SECRET_GFORM_ID "/formResponse";

Servo myServo;
Adafruit_MPU6050 mpu;
BlynkTimer timer;

// MPU Calibration & Angle
float angle_offset_y = 0;

// System State
bool mpuLockEnabled = true;
bool isUnlockedByMpu = false;
int servoControlValue = 0;
String studentID;

// Timers
unsigned long lastRfidReadTime = 0;
const long RFID_HOLD_TIME = 1500; 
unsigned long lastMpuAlertTime = 0;
const long MPU_ALERT_COOLDOWN = 3000;

// Network Client
WiFiSSLClient client;

// --- Blynk Handlers ---
BLYNK_WRITE(SERVO_CONTROL_VPIN) {
  servoControlValue = param.asInt();
  if (servoControlValue == 1) {
    myServo.write(90);
    Blynk.virtualWrite(SERVO_STATUS_VPIN, "Unlocked (Manual)");
  } else {
    myServo.write(0);
    Blynk.virtualWrite(SERVO_STATUS_VPIN, "Locked");
  }
}

// --- Helper function to get compile time as UTC epoch ---
unsigned long compileTimeToEpoch() {
  const char *compileDate = __DATE__;
  const char *compileTime = __TIME__;
  char s_month[4];
  int day, year, hour, minute, second;
  
  sscanf(compileDate, "%s %d %d", s_month, &day, &year);
  sscanf(compileTime, "%d:%d:%d", &hour, &minute, &second);

  int month = 0;
  const char *month_names[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  for (int i = 0; i < 12; i++) {
    if (strcmp(s_month, month_names[i]) == 0) {
      month = i + 1;
      break;
    }
  }

  struct tm t;
  t.tm_year = year - 1900;
  t.tm_mon = month - 1;
  t.tm_mday = day;
  t.tm_hour = hour;
  t.tm_min = minute;
  t.tm_sec = second;
  t.tm_isdst = -1;

  time_t epoch = mktime(&t);
  // Manually subtract 7 hours to correct for timezone issue during compilation
  epoch -= 7 * 3600; 
  
  return epoch;
}

// --- Setup ---
void setup() {
  Serial.begin(115200);
  while (!Serial);

  Wire.begin();
  SPI.begin();
  
  myServo.attach(SERVO_PIN);
  myServo.write(0);

  // Initialize MPU6050
  if (!mpu.begin()) {
    Serial.println("Failed to find MPU6050 chip");
    while (1) { delay(10); }
  }
  Serial.println("MPU6050 Found!");

  // --- MPU6050 Calibration ---
  Serial.println("\n--- MPU6050 Calibration ---");
  Serial.println("Please place the device on a level surface and keep it still for 5 seconds.");
  delay(5000);

  float sum_y = 0;
  int num_readings = 200;
  sensors_event_t a, g, temp;
  
  for (int i = 0; i < num_readings; i++) {
    mpu.getEvent(&a, &g, &temp);
    sum_y += atan2(a.acceleration.y, a.acceleration.z) * 180.0 / PI;
    delay(10);
  }
  angle_offset_y = sum_y / num_readings;

  Serial.print("Calibration complete. Angle Offset Y: ");
  Serial.println(angle_offset_y);
  Serial.println("--------------------------\n");
  
  // Initialize OLED Display
  if (!display.begin(SSD1306_SWITCHCAPVCC, SCREEN_ADDRESS)) {
    Serial.println(F("SSD1306 allocation failed"));
    for (;;);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("Connecting to WiFi...");
  display.display();

  // Connect to WiFi
  Serial.print("Connecting to ");
  Serial.println(ssid);
  while (WiFi.begin(ssid, pass) != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConnected to WiFi");
  
  // --- Set RTC time from compile time ---
  RTC.begin();
  Serial.println("Setting RTC time from compile time...");
  unsigned long compileEpoch = compileTimeToEpoch();
  RTCTime timeToSet(compileEpoch);
  RTC.setTime(timeToSet);
  Serial.println("RTC time set.");
  
  // Connect to Blynk
  Blynk.begin(auth, ssid, pass);

  timer.setInterval(1000L, updateOledDisplay);
  
  rfid.PCD_Init();
  Serial.println("RFID Reader Initialized. Scan a card.");
}

// --- Main Loop ---
void loop() {
  Blynk.run();
  timer.run();
  handleRFID();
  handleMPU();
}

// --- Time Helper ---
String getCurrentTimestamp() {
  RTCTime currentTime;
  RTC.getTime(currentTime);
  unsigned long epochTime = currentTime.getUnixTime();
  
  if (epochTime == 0) return "Time not set";
  
  epochTime += 7 * 3600; // Apply GMT+7 offset

  time_t now = epochTime;
  struct tm *timeinfo = gmtime(&now);

  char timestampBuffer[20];
  strftime(timestampBuffer, sizeof(timestampBuffer), "%Y-%m-%d %H:%M:%S", timeinfo);
  return String(timestampBuffer);
}

// --- RFID Handler ---
void handleRFID() {
  if (millis() - lastRfidReadTime < RFID_HOLD_TIME) return;
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  String uidString = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    uidString += (rfid.uid.uidByte[i] < 0x10 ? "0" : "");
    uidString += String(rfid.uid.uidByte[i], HEX);
  }
  uidString.toUpperCase();
  Serial.print("UID: ");
  Serial.println(uidString);

  if (uidString.equals(CARD1_UID) || uidString.equals(CARD2_UID)) {
    myServo.write(90);
    Blynk.virtualWrite(SERVO_STATUS_VPIN, "Unlocked by RFID");

    String timestamp = getCurrentTimestamp();
    Serial.println("Card Scanned at: " + timestamp);
    Blynk.virtualWrite(TIMESTAMP_VPIN, timestamp);

    if (isUnlockedByMpu) {
      isUnlockedByMpu = false;
    }

    display.clearDisplay();
    display.setTextSize(2);
    display.setCursor(0, 20);

    if(uidString.equals(CARD1_UID)) {
      display.println(CARD1_NAME);
      display.println(CARD1_ID);
      Blynk.virtualWrite(RFID_VPIN, CARD1_ID " " CARD1_NAME);
      studentID = CARD1_ID " " CARD1_NAME;
    } else {
      display.println(CARD2_NAME);
      display.println(CARD2_ID);
      Blynk.virtualWrite(RFID_VPIN, CARD2_ID " " CARD2_NAME);
      studentID = CARD2_ID " " CARD2_NAME;
    }
    display.display();

    sendToGoogleForm(studentID);

  } else {
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("Unknown Card!");
    display.display();
    Blynk.virtualWrite(RFID_VPIN, "Unknown UID: " + uidString);
  }

  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
  lastRfidReadTime = millis();
}

// --- MPU Handler ---
void handleMPU() {
  if (servoControlValue == 0) {
    if (!mpuLockEnabled || millis() - lastMpuAlertTime < MPU_ALERT_COOLDOWN) return;

    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    
    float angle_y = atan2(a.acceleration.y, a.acceleration.z) * 180.0 / PI;
    float calibrated_angle_y = angle_y - angle_offset_y;
    
    int currentServoAngle = myServo.read();

    // if (calibrated_angle_y > 90.0) { 
    //   if (currentServoAngle != 90) {
    //     Serial.print("Tilt detected (");
    //     Serial.print(calibrated_angle_y, 1);
    //     Serial.println(" deg). Unlocking door!");
        
    //     myServo.write(90);
    //     Blynk.virtualWrite(SERVO_STATUS_VPIN, "Unlocked");
    //     isUnlockedByMpu = true;
    //     lastMpuAlertTime = millis();
    //   }
    // } 
    if (calibrated_angle_y < -13.0) {
      if (currentServoAngle != 0) {
        Serial.print("Device is level (");
        Serial.print(calibrated_angle_y, 1);
        Serial.println(" deg). Locking door!");
        delay(2000);
        myServo.write(0);
        Blynk.virtualWrite(SERVO_STATUS_VPIN, "Locked");
        isUnlockedByMpu = false;
        lastMpuAlertTime = millis();
      }
    }
  }
}

// --- OLED Update ---
void updateOledDisplay() {
  RTCTime currentTime;
  RTC.getTime(currentTime);
  unsigned long epochTime = currentTime.getUnixTime();
  if (epochTime == 0) return;

  epochTime += 7 * 3600;

  time_t now = epochTime;
  struct tm *timeinfo = gmtime(&now);

  char dateBuffer[11];
  char timeBuffer[9];
  strftime(dateBuffer, sizeof(dateBuffer), "%Y-%m-%d", timeinfo);
  strftime(timeBuffer, sizeof(timeBuffer), "%H:%M:%S", timeinfo);

  if (millis() - lastRfidReadTime > 2000) {
    display.clearDisplay();
    display.setTextSize(2);
    display.setCursor(0, 10);
    display.setTextColor(SSD1306_WHITE);
    display.println(dateBuffer);
    display.setTextSize(2);
    display.setCursor(0, 35);
    display.println(timeBuffer);
    display.display();
  }
}

// --- Google Form Sender ---
void sendToGoogleForm(String studentID) {
  String postData = SECRET_GFORM_ENTRY "=" + studentID;
  
  Serial.println("Sending data to Google Form...");

  if (client.connect(GFORM_HOST, 443)) { 
    client.println("POST " + GFORM_URL + " HTTP/1.1");
    client.println("Host: " + String(GFORM_HOST));
    client.println("Content-Type: application/x-www-form-urlencoded");
    client.println("Content-Length: " + String(postData.length()));
    client.println("Connection: close");
    client.println();
    client.print(postData);

    unsigned long timeout = millis();
    while (client.available() == 0) {
      if (millis() - timeout > 5000) {
        Serial.println(">>> Client Timeout !");
        client.stop();
        return;
      }
    }
    
    String responseHeader = client.readStringUntil('\n');
    if (responseHeader.indexOf("200 OK") != -1 || responseHeader.indexOf("302 Found") != -1) {
       Serial.println("Data sent to Google Form successfully.");
    } else {
       Serial.print("Failed to send data. Response: ");
       Serial.println(responseHeader);
    }
    client.stop();
  } else {
    Serial.println("Connection to Google Form host failed.");
  }
}
