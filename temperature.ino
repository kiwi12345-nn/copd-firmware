// temperature: Body temperature from the NTC 10K thermistor.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// NTC10K
// =====================================================
float readTemperature() {
  int adcValue = analogRead(NTC_PIN);


  ntcTotal = ntcTotal - ntcReadings[ntcIndex];


  ntcReadings[ntcIndex] = adcValue;


  ntcTotal = ntcTotal + ntcReadings[ntcIndex];


  ntcIndex = (ntcIndex + 1) % NTC_FILTER_SIZE;


  int filteredADC = ntcTotal / NTC_FILTER_SIZE;


  float voltage = filteredADC * (3.3 / 4095.0);


  if (voltage >= 3.3) voltage = 3.29;
  if (voltage <= 0.0) voltage = 0.01;


  // Mạch đang dùng: 3.3V -> NTC -> ADC -> R10K -> GND
  // Công thức đúng cho kiểu mắc này:
  // Vout = Vcc * R10K / (R_NTC + R10K)
  // => R_NTC = R10K * (Vcc - Vout) / Vout
  // Nếu mắc ngược lại 3.3V -> R10K -> ADC -> NTC -> GND
  // thì mới dùng công thức: R_NTC = Vout * R10K / (Vcc - Vout)
  float ntcResistance = SERIES_RESISTOR * (3.3 - voltage) / voltage;


  float tempKelvin = 1.0 / (
    (1.0 / T0) + (1.0 / BETA) * log(ntcResistance / R25)
  );


  float tempCelsius = tempKelvin - 273.15 + tempOffset;

  // Không ép về 32°C nữa vì sẽ che lỗi đo nhiệt độ.
  // Nếu giá trị quá vô lý thì giữ giá trị cũ để tránh nhảy loạn.
  if (isnan(tempCelsius) || tempCelsius < 20.0 || tempCelsius > 50.0) {
    return currentTemp;
  }


  return tempCelsius;
}


void updateTemperatureFast() {
  unsigned long now = millis();


  if (now - lastNTCRead < NTC_READ_INTERVAL_MS) return;


  lastNTCRead = now;
  currentTemp = readTemperature();
}
