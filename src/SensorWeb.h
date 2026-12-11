#pragma once
#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <vector>
#include <initializer_list>
#include <functional>

class SensorWeb {
public:
  // Callback duoc goi moi khi trang thai thiet bi thay doi (tu web)
  using DeviceCallback = std::function<void(size_t index, bool on)>;

  explicit SensorWeb(uint16_t port = 80);

  // Khai bao ten cac truong du lieu (theo dung thu tu khi send)
  void addField(const String &name);

  // Khai bao mot thiet bi bat/tat tu web. Tra ve chi so cua thiet bi (0, 1, 2...)
  size_t addDevice(const String &name);

  // Ket noi WiFi roi bat web server. Tra ve false neu qua timeout.
  bool begin(const char *ssid, const char *pass, uint32_t timeoutMs = 15000);

  // Dung khi ban da tu ket noi WiFi
  void startServer();

  // Day mot hang du lieu len web
  void send(std::initializer_list<float> values);
  void send(const float *values, size_t n);

  // Dat / doc trang thai thiet bi. setDeviceState se goi callback va cap nhat moi trinh duyet.
  void setDeviceState(size_t index, bool on);
  bool deviceState(size_t index) const;
  size_t deviceCount() const { return devStates_.size(); }
  void onDeviceChange(DeviceCallback cb) { deviceCb_ = cb; }

  IPAddress ip() const { return WiFi.localIP(); }
  size_t clients() { return ws_.count(); }

  // So diem toi da hien thi tren do thi (mac dinh 60)
  void setMaxPoints(uint16_t n) { maxPoints_ = n; }

private:
  String deviceStateJson() const;  // {"dev":[0,1,0,0]}

  AsyncWebServer server_;
  AsyncWebSocket ws_;
  std::vector<String> fields_;
  std::vector<String> devNames_;
  std::vector<uint8_t> devStates_;
  DeviceCallback deviceCb_;
  uint16_t maxPoints_ = 60;
  bool started_ = false;
};