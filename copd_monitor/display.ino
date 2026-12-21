// display: OLED screen and Serial status output.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// OLED
// =====================================================
void displayOLED() {
  unsigned long now = millis();

  if (now - lastOLEDUpdate < OLED_UPDATE_INTERVAL_MS) return;
  lastOLEDUpdate = now;

  int rrShow = getRRDisplay();

  // Ket qua canh bao hien tai
  String currentResult;
  if (!isAllVitalsReadyForCurrent()) {
    currentResult = "CHUA DU";
  } else if (alertLevel >= 3) {
    currentResult = "SOS";
  } else if (alertLevel == 2) {
    currentResult = "NGUY CO";
  } else if (alertLevel == 1) {
    currentResult = "THEO DOI";
  } else {
    currentResult = "BINH THUONG";
  }

  // Ket qua canh bao som
  String earlyResult;
  if (!earlyPredictReady) {
    earlyResult = "CHUA SS";
  } else if (earlyWarningLevel >= 3) {
    earlyResult = "SOS";
  } else if (earlyWarningLevel == 2) {
    earlyResult = "NGUY CO";
  } else if (earlyWarningLevel == 1) {
    earlyResult = "THEO DOI";
  } else {
    earlyResult = "BINH THUONG";
  }

  bool sosBlink = (alertLevel >= 3 || (earlyPredictReady && earlyWarningLevel >= 3));
  bool blinkOn = ((millis() / 500) % 2 == 0);

  u8g2.clearBuffer();
  u8g2.drawFrame(0, 0, 128, 64);

  u8g2.setFont(u8g2_font_6x10_tf);
  u8g2.setCursor(24, 8);
  u8g2.print("COPD MONITOR");

  // Dong 1: RR dem theo cua so 1 phut va HR
  u8g2.setCursor(5, 22);
  u8g2.print("RR:");
  u8g2.print(getRRMinuteCounterText());

  u8g2.setCursor(68, 22);
  u8g2.print("HR:");
  if (isMaxReady()) u8g2.print(currentHR);
  else u8g2.print("---");

  // Dong 2: SpO2 va nhiet do
  u8g2.setCursor(5, 34);
  u8g2.print("O2:");
  if (isMaxReady()) {
    u8g2.print(currentSpO2);
    u8g2.print("%");
  } else {
    u8g2.print("---");
  }

  u8g2.setCursor(68, 34);
  u8g2.print("T:");
  if (isTemperatureReady()) u8g2.print(currentTemp, 1);
  else u8g2.print("---");

  // Dong 3: Ket qua canh bao hien tai
  u8g2.setCursor(5, 48);
  if (sosBlink && !blinkOn) {
    u8g2.print("HT: !!! SOS !!!");
  } else {
    u8g2.print("HT: ");
    u8g2.print(currentResult);
  }

  // Dong 4: Ket qua canh bao som
  u8g2.setCursor(5, 60);
  if (sosBlink && !blinkOn && earlyPredictReady && earlyWarningLevel >= 3) {
    u8g2.print("SOM: !!! SOS !!!");
  } else {
    u8g2.print("SOM: ");
    u8g2.print(earlyResult);
  }

  u8g2.sendBuffer();
}


// =====================================================
// SERIAL
// =====================================================
void outputSerialStatus() {
  unsigned long now = millis();


  if (now - lastSerialUpdate < SERIAL_UPDATE_INTERVAL_MS) return;


  lastSerialUpdate = now;


  int rrShow = getRRDisplay();


  Serial.println();
  Serial.println("----- COPD STATUS -----");


  Serial.print("MAX: ");
  if (isMaxReady()) Serial.println("DA CO TAY");
  else if (max30102_found && maxConnectedButNoValue) Serial.println("DA KET NOI - CHUA CO CHI SO");
  else Serial.println("CHO DAT TAY");

  Serial.print("MAX IR Raw: ");
  Serial.println(currentMAXIRRaw);


  Serial.print("RR: ");
  Serial.println(getRRMinuteCounterText());


  Serial.print("SpO2: ");
  if (isMaxReady()) {
    Serial.print(currentSpO2);
    Serial.println(" %");
  } else {
    Serial.println("---");
  }


  Serial.print("HR: ");
  if (isMaxReady()) {
    Serial.print(currentHR);
    Serial.println(" bpm");
  } else {
    Serial.println("---");
  }


  Serial.print("Temp: ");
  if (isTemperatureReady()) {
    Serial.print(currentTemp, 1);
    Serial.println(" *C");
  } else {
    Serial.println("---");
  }


  Serial.print("Flex Raw: ");
  Serial.println(rawFlex);


  Serial.print("Flex Filtered: ");
  Serial.println(filteredFlex);


  Serial.print("Flex Baseline: ");
  Serial.println(baselineFlex);


  Serial.print("Flex Delta: ");
  Serial.println(deltaFlex);


  Serial.print("Trang thai: ");
  Serial.println(getSystemStatusMessage());


  Serial.println();
  Serial.println("=== CANH BAO HIEN TAI ===");
  Serial.print("Chi so hien tai: RR=");
  Serial.print(getRRMinuteCounterText());
  Serial.print(" | SpO2=");
  if (isMaxReady()) Serial.print(currentSpO2); else Serial.print("---");
  Serial.print(" | HR=");
  if (isMaxReady()) Serial.print(currentHR); else Serial.print("---");
  Serial.print(" | T=");
  if (isTemperatureReady()) {
    Serial.print(currentTemp, 1);
    Serial.println(" *C");
  } else {
    Serial.println("---");
  }

  Serial.print("Muc canh bao hien tai: ");
  Serial.println(getAlertLevelText());



  Serial.println();
  Serial.println("=== CANH BAO SOM TRUOC 5 PHUT ===");

  Serial.print("Chi so du bao: RR=");
  if (earlyLastRR > 0 && millis() - earlyLastRRTime <= EARLY_RR_HOLD_MS) Serial.print(earlyLastRR); else Serial.print("---");
  Serial.print(" | SpO2=");
  if (earlyLastSpO2 > 0 && millis() - earlyLastMaxTime <= EARLY_MAX_HOLD_MS) Serial.print(earlyLastSpO2); else Serial.print("---");
  Serial.print(" | HR=");
  if (earlyLastHR > 0 && millis() - earlyLastMaxTime <= EARLY_MAX_HOLD_MS) Serial.print(earlyLastHR); else Serial.print("---");
  Serial.print(" | T=");
  if (earlyLastTemp >= 32.0 && earlyLastTemp <= 42.0 && millis() - earlyLastTempTime <= EARLY_TEMP_HOLD_MS) Serial.print(earlyLastTemp, 1); else Serial.print("---");
  Serial.println(" *C");

  Serial.print("So lan du bao: ");
  Serial.println(earlyPredictionCount);

  Serial.print("On dinh con lai: ");
  Serial.print(earlyStableLeftSec);
  Serial.println(" giay");

  Serial.print("Mau hop le 2 phut: ");
  Serial.println(earlyValidSamplesLast90);

  Serial.print("Muc canh bao som: ");
  Serial.println(getEarlyLevelText());
  Serial.println();
  Serial.print("WiFi: ");
  Serial.println(wifiConnected ? "OK" : "FAIL");


  Serial.print("MQTT: ");
  Serial.println(mqttConnected ? "OK" : "FAIL");


  Serial.println("-----------------------");
}
