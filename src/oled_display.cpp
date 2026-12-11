#include "oled_display.h"

#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#include "icons.h"

// ====================== THÔNG SỐ OLED ======================
static const int SCREEN_WIDTH  = 128;
static const int SCREEN_HEIGHT = 64;
static const uint8_t OLED_ADDR = 0x3C;  // một số module dùng 0x3D
static const int VALUE_RIGHT   = 108;   // mép phải của giá trị (x), đơn vị nằm sau mép này

static Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);  // -1: không có chân reset
static bool oledOk = false;  // chỉ vẽ khi OLED đã khởi động thành công

// Mỗi cảm biến một hàng cao 21 px:
//   [icon]  [icon cảnh báo nếu lỗi]      [giá trị chữ to, căn phải] [đơn vị nhỏ]
static void drawRow(int y, const unsigned char* icon, const char* value,
                    const char* unit, bool isError) {
  // Icon cảm biến bên trái, căn giữa theo chiều dọc của hàng
  display.drawBitmap(0, y + 2, icon, 16, 16, SSD1306_WHITE);

  // Khi lỗi: thêm icon cảnh báo ngay cạnh icon cảm biến
  if (isError) {
    display.drawBitmap(20, y + 2, ICON_WARN, 16, 16, SSD1306_WHITE);
  }

  // Giá trị (chữ to), căn phải để các con số thẳng hàng với nhau
  display.setTextSize(2);
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(value, 0, 0, &x1, &y1, &w, &h);
  display.setCursor(VALUE_RIGHT - w, y + 3);
  display.print(value);

  // Đơn vị (chữ nhỏ, thẳng đáy với giá trị)
  display.setTextSize(1);
  display.setCursor(VALUE_RIGHT + 3, y + 11);
  display.print(unit);
}

bool oledBegin(int sdaPin, int sclPin) {
  Wire.begin(sdaPin, sclPin);
  Wire.setClock(400000);

  oledOk = display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (oledOk) {
    display.clearDisplay();
    display.setTextSize(2);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 24);
    display.print("Dang do...");
    display.display();
  }
  return oledOk;
}

void oledShow(float distance, float lux, float tempC) {
  if (!oledOk) return;

  char buf[12];

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // Hàng 1: khoảng cách
  if (distance < 0) {
    drawRow(0, ICON_DIST, "Out", "", false);   // không có vật cản trong tầm đo (không phải lỗi)
  } else {
    snprintf(buf, sizeof(buf), "%.1f", distance);
    drawRow(0, ICON_DIST, buf, "cm", false);
  }

  // Hàng 2: độ sáng
  if (lux < 0) {
    drawRow(21, ICON_LIGHT, "ERR", "", true);
  } else if (lux > 99999) {
    drawRow(21, ICON_LIGHT, ">99999", "lx", false);
  } else {
    snprintf(buf, sizeof(buf), "%.2f", lux);
    drawRow(21, ICON_LIGHT, buf, "lx", false);
  }

  // Hàng 3: nhiệt độ nước
  if (tempC == -999) {
    drawRow(42, ICON_TEMP, "ERR", "", true);   // không tìm thấy DS18B20
  } else {
    snprintf(buf, sizeof(buf), "%.1f", tempC);
    drawRow(42, ICON_TEMP, buf, "C", false);
  }

  // Hai đường kẻ ngang ngăn cách các hàng
  display.drawFastHLine(0, 20, SCREEN_WIDTH, SSD1306_WHITE);
  display.drawFastHLine(0, 41, SCREEN_WIDTH, SSD1306_WHITE);

  // Chấm nhấp nháy góc phải trên: cho biết chương trình đang chạy
  static bool beat = false;
  beat = !beat;
  if (beat) {
    display.fillCircle(125, 3, 2, SSD1306_WHITE);
  }

  display.display();  // phải gọi để đẩy nội dung lên màn hình
}


// ====================== MÀN HÌNH THIẾT BỊ ======================
void oledShowDevice(uint8_t index, uint8_t count, const char *name, uint8_t pin, const bool *states) {
  if (!oledOk || index >= count) return;

  bool on = states[index];
  char buf[12];
  int16_t x1, y1;
  uint16_t w, h;

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  // Tiêu đề: tên thiết bị bên trái, chân GPIO bên phải
  display.setTextSize(1);
  display.setCursor(0, 1);
  display.print(name);
  snprintf(buf, sizeof(buf), "GPIO%u", pin);
  display.getTextBounds(buf, 0, 0, &x1, &y1, &w, &h);
  display.setCursor(SCREEN_WIDTH - w, 1);
  display.print(buf);
  display.drawFastHLine(0, 10, SCREEN_WIDTH, SSD1306_WHITE);

  // Trạng thái lớn ở giữa: ON = nền đặc chữ đen, OFF = khung viền chữ trắng
  const char *txt = on ? "ON" : "OFF";
  display.setTextSize(4);
  display.getTextBounds(txt, 0, 0, &x1, &y1, &w, &h);
  if (on) {
    display.fillRoundRect(8, 13, 112, 38, 6, SSD1306_WHITE);
    display.setTextColor(SSD1306_BLACK);
  } else {
    display.drawRoundRect(8, 13, 112, 38, 6, SSD1306_WHITE);
  }
  display.setCursor((SCREEN_WIDTH - w) / 2 - x1, 16 - y1);
  display.print(txt);

  // Hàng ô nhỏ dưới cùng: trạng thái tất cả thiết bị, gạch chân thiết bị đang xem
  display.setTextSize(1);
  const int boxW = 24, gap = 8;
  int startX = (SCREEN_WIDTH - (count * boxW + (count - 1) * gap)) / 2;
  for (uint8_t i = 0; i < count; i++) {
    int x = startX + i * (boxW + gap);
    if (states[i]) {
      display.fillRect(x, 53, boxW, 9, SSD1306_WHITE);
      display.setTextColor(SSD1306_BLACK);
    } else {
      display.drawRect(x, 53, boxW, 9, SSD1306_WHITE);
      display.setTextColor(SSD1306_WHITE);
    }
    display.setCursor(x + boxW / 2 - 2, 54);
    display.print(i + 1);
    if (i == index) display.drawFastHLine(x, 63, boxW, SSD1306_WHITE);
  }
  display.setTextColor(SSD1306_WHITE);

  display.display();
}