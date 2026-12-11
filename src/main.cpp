#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>

#include "SensorWeb.h"
#include "oled_display.h"

// Ultra sonic sensor HC-SR04
const int TRIG_PIN = 9;
const int ECHO_PIN = 10;

// Light sensor LDR
const int PIN_DIGITAL = 4;
const int PIN_ANALOG  = 5;

const float V_IN    = 3.3;
const float ADC_MAX = 4095.0;
const float R_FIXED = 10000.0;
const float R_10LUX = 20000.0;
const float GAMMA   = 0.6;

// Water temperature sensor DS18B20
const int PIN_WATER_TEMP = 6;

// OLED 0.96" I2C (SSD1306).
const int OLED_SDA = 17;
const int OLED_SCL = 18;

// ====================== 4 THIẾT BỊ ĐIỀU KHIỂN QUA WIFI ======================
// Lưu ý: GPIO19/20 cũng là chân USB native của ESP32-S3 -> hãy nạp code/đọc Serial
// bằng cổng UART (cổng COM), không dùng cổng USB native.
const uint8_t DEV_COUNT = 4;
const uint8_t DEV_PINS[DEV_COUNT] = {40, 41, 21, 47};
const char *const DEV_NAMES[DEV_COUNT] = {"Device 1", "Device 2", "Device 3", "Device 4"};

// Mức logic làm thiết bị BẬT. Relay kích mức thấp (active-LOW) thì đổi thành LOW.
const uint8_t DEV_ON_LEVEL  = HIGH;
const uint8_t DEV_OFF_LEVEL = (DEV_ON_LEVEL == HIGH) ? LOW : HIGH;

// Nút nhấn chuyển màn hình OLED (pull-up nội: một đầu nối GPIO48, đầu kia nối GND)
const uint8_t PIN_BUTTON = 48;

// Nút nhấn bật/tắt: khi OLED đang hiện thiết bị nào thì nhấn sẽ đảo trạng thái thiết bị đó
// (pull-up nội: một đầu nối GPIO14, đầu kia nối GND). Đổi số chân ở đây nếu cần.
const uint8_t PIN_BUTTON_TOGGLE = 14;

const uint32_t BUTTON_DEBOUNCE_MS = 200;

const uint32_t SENSOR_PERIOD_MS = 1000;

// Object
OneWire oneWire(PIN_WATER_TEMP);
DallasTemperature waterSensor(&oneWire);

SensorWeb web;

// Màn hình OLED: 0 = cảm biến, 1..4 = trạng thái thiết bị 1..4
uint8_t screen = 0;

// Giá trị đo gần nhất (để vẽ lại OLED khi chuyển màn hình)
float distance = -1;
float lux      = -1;
float tempC    = -999;

// Nút nhấn dùng ngắt để không bị lỡ khi loop đang bận đọc cảm biến
volatile bool buttonFlag = false;
volatile uint32_t lastPressMs = 0;

void IRAM_ATTR onButtonPress() {
  uint32_t now = millis();
  if (now - lastPressMs > BUTTON_DEBOUNCE_MS) {  // chống nảy phím
    lastPressMs = now;
    buttonFlag = true;
  }
}

volatile bool toggleFlag = false;
volatile uint32_t lastToggleMs = 0;

void IRAM_ATTR onToggleButtonPress() {
  uint32_t now = millis();
  if (now - lastToggleMs > BUTTON_DEBOUNCE_MS) {
    lastToggleMs = now;
    toggleFlag = true;
  }
}

// Điều khiển chân GPIO của thiết bị (được web gọi khi bấm nút trên trang)
void applyDevice(size_t i, bool on) {
  if (i >= DEV_COUNT) return;
  digitalWrite(DEV_PINS[i], on ? DEV_ON_LEVEL : DEV_OFF_LEVEL);
  Serial.printf("%s (GPIO%u): %s\n", DEV_NAMES[i], DEV_PINS[i], on ? "ON" : "OFF");
}

// Gom trạng thái 4 thiết bị vào 1 byte để dễ phát hiện thay đổi
uint8_t deviceMask() {
  uint8_t m = 0;
  for (uint8_t i = 0; i < DEV_COUNT; i++)
    if (web.deviceState(i)) m |= (1 << i);
  return m;
}

void renderScreen() {
  if (screen == 0) {
    oledShow(distance, lux, tempC);
  } else {
    uint8_t i = screen - 1;
    bool st[DEV_COUNT];
    for (uint8_t k = 0; k < DEV_COUNT; k++) st[k] = web.deviceState(k);
    oledShowDevice(i, DEV_COUNT, DEV_NAMES[i], DEV_PINS[i], st);
  }
}

// Read object funtion
float readDistanceCm() {
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);

  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000);  // timeout 30 ms

  if (duration == 0) {
    return -1;  // hết timeout: không có vật cản hoặc quá xa
  }
  return duration * 0.0343 / 2;
}

float readLux(int analogValue) {
  float R_LDR;
  float V_out = analogValue * (V_IN / ADC_MAX);

  // Avoid division to 0 when Vout get 0 or V_in
  if (V_out <= 0.001 || V_out >= V_IN - 0.001) {
    return -1;
  }

  R_LDR = R_FIXED * V_out / (V_IN - V_out);
  float numerator = R_10LUX *pow(10.0, GAMMA);
  return pow(numerator / R_LDR, 1.0 / GAMMA);
}

// Đọc không chặn: lấy kết quả lần đo trước, rồi ra lệnh đo lần mới.
// (Kiểu cũ phải đợi ~750 ms mỗi lần đọc nên nút nhấn/OLED sẽ bị trễ.)
float readWaterTempC() {
  float t = waterSensor.getTempCByIndex(0);
  waterSensor.requestTemperatures();

  if (t == DEVICE_DISCONNECTED_C)
    return -999;
  return t;
}

void setup() {
  Serial.begin(115200);

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);

  pinMode(PIN_DIGITAL, INPUT);

  // 4 thiết bị: ghi mức TẮT trước rồi mới đặt OUTPUT để tránh relay nháy khi khởi động
  for (uint8_t i = 0; i < DEV_COUNT; i++) {
    digitalWrite(DEV_PINS[i], DEV_OFF_LEVEL);
    pinMode(DEV_PINS[i], OUTPUT);
    digitalWrite(DEV_PINS[i], DEV_OFF_LEVEL);
    web.addDevice(DEV_NAMES[i]);
  }
  web.onDeviceChange(applyDevice);

  // Nút nhấn đổi màn hình
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_BUTTON), onButtonPress, FALLING);

  // Nút bật/tắt thiết bị đang hiển thị
  pinMode(PIN_BUTTON_TOGGLE, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_BUTTON_TOGGLE), onToggleButtonPress, FALLING);

  waterSensor.begin();
  waterSensor.setWaitForConversion(false);  // không chặn khi đo
  waterSensor.requestTemperatures();        // lần đo đầu tiên, đọc ở vòng loop kế tiếp

  if (!oledBegin(OLED_SDA, OLED_SCL))
    Serial.println("Loi: khong tim thay OLED (kiem tra day SDA/SCL, dia chi 0x3C)");

  web.addField("Distance (cm)");
  web.addField("Light (lux)");
  web.addField("Digital state light sensor");
  web.addField("Temperature (°C)");
  if (!web.begin("esp32", "11111111"))
    Serial.println("Loi: khong ket noi duoc WiFi (van dung duoc nut nhan + OLED)");
  Serial.println(WiFi.localIP());
}

void loop() {
  static uint32_t lastSensorMs = millis();  // lần đo đầu tiên sau 1 giây
  static uint8_t lastMask = 0;
  bool redraw = false;

  // 1) Nút nhấn: 0 -> 1 -> 2 -> 3 -> 4 -> 0 ...
  if (buttonFlag) {
    buttonFlag = false;
    screen = (screen + 1) % (DEV_COUNT + 1);
    redraw = true;
  }

  // 1b) Nút bật/tắt: chỉ có tác dụng khi đang ở màn hình thiết bị (không phải màn cảm biến).
  //     setDeviceState sẽ đổi chân GPIO và tự đồng bộ lên web.
  if (toggleFlag) {
    toggleFlag = false;
    if (screen != 0) {
      uint8_t i = screen - 1;
      web.setDeviceState(i, !web.deviceState(i));
    }
  }

  // 2) Thiết bị vừa được bật/tắt (từ web hoặc từ nút) -> cập nhật OLED -> cập nhật OLED nếu đang xem màn hình thiết bị
  uint8_t mask = deviceMask();
  if (mask != lastMask) {
    lastMask = mask;
    if (screen != 0) redraw = true;
  }

  // 3) Đọc cảm biến mỗi 1 giây
  if (millis() - lastSensorMs >= SENSOR_PERIOD_MS) {
    lastSensorMs = millis();

    distance = readDistanceCm();

    int analogValue  = analogRead(PIN_ANALOG);
    int digitalLevel = digitalRead(PIN_DIGITAL);
    lux = readLux(analogValue);

    tempC = readWaterTempC();

    // Print the results
    // Dòng CSV cho save_csv.py: dist,lux,digital,temp,dev1,dev2,dev3,dev4 (thiết bị: 1 = ON, 0 = OFF)
    Serial.printf("%.2f,%.2f,%d,%.2f,%d,%d,%d,%d\n", distance, lux, digitalLevel, tempC,
                  web.deviceState(0), web.deviceState(1), web.deviceState(2), web.deviceState(3));
    web.send({distance, (float)lux, (float)digitalLevel, tempC});

    if (screen == 0) redraw = true;
  }

  if (redraw) renderScreen();

  delay(5);
}