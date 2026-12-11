import csv
from datetime import datetime
import serial

# Cấu hình cổng Serial (Đổi 'COM3' thành cổng của bạn, vd: 'COM4' hoặc '/dev/ttyUSB0')
SERIAL_PORT = 'COM7'
BAUD_RATE = 115200
CSV_FILE = '/Data/ESP32-S3-WROOM-1_N16R8_Project-test/Data/sensor_data.csv'

# Dòng ESP32 gửi: dist,lux,digital,temp,dev1,dev2,dev3,dev4
NUM_SENSOR_FIELDS = 4
NUM_DEVICES = 4

ser = serial.Serial(SERIAL_PORT, BAUD_RATE, timeout=1)

with open(CSV_FILE, mode='a', newline='', encoding='utf-8') as file:
  writer = csv.writer(file)

  # Ghi dòng tiêu đề nếu file trống
  if file.tell() == 0:
    writer.writerow(
        ['Timestamp', 'Distance_cm', 'Lux', 'Digital_Level', 'Water_Temp_C',
         'Device_1', 'Device_2', 'Device_3', 'Device_4']
    )

  try:
    while True:
      line = ser.readline().decode('utf-8', errors='ignore').strip()
      if not line:
        continue

      parts = [p.strip() for p in line.split(',')]

      # Đảm bảo dòng nhận được đúng 4 giá trị cảm biến + 4 trạng thái thiết bị (0/1)
      if len(parts) == NUM_SENSOR_FIELDS + NUM_DEVICES and all(
          p in ('0', '1') for p in parts[NUM_SENSOR_FIELDS:]
      ):
        timestamp = datetime.now().strftime('%Y-%m-%d %H:%M:%S')
        row = [timestamp] + parts
        writer.writerow(row)
        file.flush()
        print(row)

  except KeyboardInterrupt:
    print(f'\nCollection stopped. Data saved to: {CSV_FILE}')
  finally:
    ser.close()