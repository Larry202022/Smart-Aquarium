#pragma once
#include <stdint.h>

// Khởi động OLED SSD1306 128x64 qua I2C. Trả về true nếu thành công.
bool oledBegin(int sdaPin, int sclPin);

// Vẽ 3 giá trị cảm biến lên màn hình. Gọi mỗi khi có số đo mới.
// Quy ước giá trị lỗi: distance < 0, lux < 0, tempC == -999.
// Nếu OLED chưa khởi động được thì hàm tự bỏ qua, không gây lỗi.
void oledShow(float distance, float lux, float tempC);

// Man hinh trang thai 1 thiet bi: ten, chan GPIO, chu ON/OFF lon,
// va hang o nho o duoi cho biet trang thai ca `count` thiet bi (o dac = ON).
// `states` la mang `count` phan tu, `index` la thiet bi dang xem.
void oledShowDevice(uint8_t index, uint8_t count, const char *name, uint8_t pin, const bool *states);