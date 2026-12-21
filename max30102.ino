// max30102: Heart rate and SpO2 from the DFRobot MAX30102: init, restart, keep-alive, reading.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// MAX30102
// =====================================================
bool initMAX30102() {
  Serial.println("Khoi dong MAX30102...");
  Serial.println("MAX I2C: SDA=GPIO10 | SCL=GPIO9 | dia chi=0x57");

  max30102_found = false;
  max30102_ok = false;
  currentHR = 0;
  currentSpO2 = 0;
  lastValidMaxCurrentTime = 0;
  maxFingerPresent = false;
  maxConnectedButNoValue = false;
  currentMAXRedRaw = 0;
  currentMAXIRRaw = 0;

  Wire.end();
  delay(300);

  Wire.begin(MAX_SDA, MAX_SCL);
  Wire.setClock(100000);
  delay(1500);  // cho MAX san sang, tranh loi sang den nhung begin FAIL

  for (int i = 0; i < 5; i++) {
    if (MAX30102.begin()) {
      delay(300);
      MAX30102.sensorStartCollect();

      max30102_found = true;
      max30102_ok = false;
      lastValidMaxTime = millis();
      lastMaxKeepAlive = millis();
      maxNoValidStartTime = millis();
      lastMaxRestartAttempt = millis();

      Serial.println("MAX30102 OK");
      return true;
    }

    Serial.print("Thu lai MAX30102 lan ");
    Serial.println(i + 1);
    delay(800);
  }

  max30102_found = false;
  max30102_ok = false;
  lastMaxRestartAttempt = millis();
  Serial.println("MAX30102 FAIL");
  return false;
}

void restartMAX30102() {
  unsigned long now = millis();

  // Neu MAX dang loi, khong restart lien tuc moi vong lap.
  // Restart lien tuc lam Serial khung va MAX kho bat lai.
  if (lastMaxRestartAttempt > 0 && now - lastMaxRestartAttempt < MAX_NO_VALID_RESTART_MS) {
    return;
  }

  lastMaxRestartAttempt = now;

  Serial.println("MAX30102: thu khoi dong lai cham");

  max30102_found = false;
  max30102_ok = false;
  currentHR = 0;
  currentSpO2 = 0;
  lastValidMaxCurrentTime = 0;
  maxFingerPresent = false;
  maxConnectedButNoValue = false;
  currentMAXRedRaw = 0;
  currentMAXIRRaw = 0;

  Wire.end();
  delay(300);

  Wire.begin(MAX_SDA, MAX_SCL);
  Wire.setClock(100000);
  delay(1200);

  if (MAX30102.begin()) {
    delay(300);
    MAX30102.sensorStartCollect();

    max30102_found = true;
    max30102_ok = false;
    lastValidMaxTime = now;
    lastMaxKeepAlive = now;
    maxNoValidStartTime = now;

    Serial.println("MAX30102 restart OK");
  } else {
    max30102_found = false;
    max30102_ok = false;
    Serial.println("MAX30102 restart FAIL - se thu lai sau 45 giay");
  }
}


void keepMAX30102Alive() {
  unsigned long now = millis();


  if (!max30102_found) {
    restartMAX30102();
    return;
  }


  if (now - lastMaxKeepAlive >= MAX_KEEP_ALIVE_INTERVAL_MS) {
    lastMaxKeepAlive = now;
    MAX30102.sensorStartCollect();
  }
}



bool readMAX30102Raw(long &red, long &ir) {
  // Doc 1 mau RAW tu FIFO DATA cua MAX30102.
  // Thu tu 6 byte thuong la RED[18bit] + IR[18bit].
  // Dung de phan biet co dat tay hay khong, tranh hien SpO2/HR cu.
  red = 0;
  ir = 0;

  Wire.beginTransmission(MAX_I2C_ADDR);
  Wire.write(0x07); // FIFO_DATA register
  if (Wire.endTransmission(false) != 0) {
    return false;
  }

  uint8_t n = Wire.requestFrom(MAX_I2C_ADDR, 6);
  if (n < 6) {
    while (Wire.available()) Wire.read();
    return false;
  }

  uint8_t b0 = Wire.read();
  uint8_t b1 = Wire.read();
  uint8_t b2 = Wire.read();
  uint8_t b3 = Wire.read();
  uint8_t b4 = Wire.read();
  uint8_t b5 = Wire.read();

  red = ((long)(b0 & 0x03) << 16) | ((long)b1 << 8) | b2;
  ir  = ((long)(b3 & 0x03) << 16) | ((long)b4 << 8) | b5;

  return true;
}

void updateHRandSpO2() {
  unsigned long now = millis();

  if (now - lastMaxRead < MAX_READ_INTERVAL_MS) return;
  lastMaxRead = now;

  if (!max30102_found) {
    currentHR = 0;
    currentSpO2 = 0;
    lastValidMaxCurrentTime = 0;
    maxFingerPresent = false;
    maxConnectedButNoValue = false;
    max30102_ok = false;
    restartMAX30102();
    return;
  }

  // 1) Cap nhat RAW de hien thi/chan doan.
  long redRaw = 0;
  long irRaw = 0;
  bool rawOk = readMAX30102Raw(redRaw, irRaw);

  bool rawLooksLikeFinger = false;
  bool rawLooksStuckNoFinger = false;

  if (rawOk) {
    currentMAXRedRaw = redRaw;
    currentMAXIRRaw = irRaw;

    bool irStuckNoFinger = (abs(irRaw - MAX_NO_FINGER_STUCK_VALUE) <= MAX_NO_FINGER_STUCK_MARGIN);
    bool redStuckNoFinger = (abs(redRaw - MAX_NO_FINGER_STUCK_VALUE) <= MAX_NO_FINGER_STUCK_MARGIN);

    rawLooksStuckNoFinger = (irStuckNoFinger && redStuckNoFinger);
    rawLooksLikeFinger = (irRaw >= MAX_FINGER_IR_THRESHOLD && !rawLooksStuckNoFinger);
  }

  // 2) V47: van goi thu vien tinh HR/SpO2 ke ca khi RAW dang quanh 65536.
  // Ly do: voi mot so module DFRobot, RAW FIFO doc truc tiep co the gan nhu dung yen,
  // nhung ham getHeartbeatSPO2() van co the tra ket qua sau vai giay dat tay.
  MAX30102.getHeartbeatSPO2();

  int hr = MAX30102._sHeartbeatSPO2.Heartbeat;
  int spo2 = MAX30102._sHeartbeatSPO2.SPO2;

  bool validMaxValue = (hr >= 35 && hr <= 220 && spo2 >= 70 && spo2 <= 100);

  if (validMaxValue) {
    currentHR = hr;
    currentSpO2 = spo2;

    max30102_ok = true;
    maxFingerPresent = true;
    maxConnectedButNoValue = false;

    lastValidMaxTime = now;
    lastValidMaxCurrentTime = now;
    maxNoValidStartTime = 0;
    return;
  }

  // 3) Chua co HR/SpO2 hop le.
  // Neu RAW cho thay kha nang co tay, hien trang thai "co ket noi - dang doi tin hieu".
  // Neu RAW bi ket 655xx, KHONG restart lien tuc; module dang OK nhung chua co chi so.
  max30102_ok = false;
  maxFingerPresent = false;
  maxConnectedButNoValue = (rawLooksLikeFinger || rawLooksStuckNoFinger || rawOk);

  if (lastValidMaxCurrentTime == 0 || now - lastValidMaxCurrentTime > MAX_CURRENT_HOLD_MS) {
    currentHR = 0;
    currentSpO2 = 0;
  }

  if (maxNoValidStartTime == 0) maxNoValidStartTime = now;

  // V47: neu MAX da begin OK thi khong restart chi vi chua dat tay/chua co HR SpO2.
  // Chi goi sensorStartCollect rat cham de giu che do do, tranh khung serial/app.
  if (maxNoValidStartTime > 0 && now - maxNoValidStartTime > MAX_NO_VALID_RESTART_MS) {
    Serial.println("MAX30102: da ket noi nhung chua co HR/SpO2 hop le >45s, khoi dong lai che do do");
    MAX30102.sensorStartCollect();
    maxNoValidStartTime = now;
  }
}
