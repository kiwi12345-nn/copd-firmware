// alerts: Current alert level (0-3) from the four vital signs.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// RR LOW REPEAT
// =====================================================
void updateRRLowRepeatCounters() {
  if (!rrWindowUpdated) return;


  rrWindowUpdated = false;


  // RR 1-5 bpm: van ghi nhan vi day co the la tho rat cham.
  // Nhung de tranh nhieu do Flex bat thieu nhip, chi canh bao nang khi lap lai.
  if (currentRR >= 1 && currentRR <= 5) {
    rrVeryLowRepeat++;
  } else {
    rrVeryLowRepeat = 0;
  }


  if (currentRR >= 8 && currentRR <= 11) {
    rrLowWarnRepeat++;
  } else {
    rrLowWarnRepeat = 0;
  }


  if (currentRR >= 6 && currentRR <= 7) {
    rrLowHighRepeat++;
  } else {
    rrLowHighRepeat = 0;
  }


  if (currentRR == 0) {
    rrLowWarnRepeat = 0;
    rrLowHighRepeat = 0;
    rrVeryLowRepeat = 0;
  }
}


// =====================================================
// NGUONG CANH BAO THAM KHAO Y KHOA CHO COPD
// - SpO2 88-92%: tham khao GOLD/NICE cho benh nhan COPD co nguy co tang CO2.
// - RR, HR, nhiet do: tham khao cach phan tang dau hieu sinh ton cua NEWS2.
// Luu y: He thong KHONG ap dung NEWS2 day du vi chua do huyet ap,
// y thuc va tinh trang tho oxy.
// =====================================================
int getRRLevelMedical(int rr) {
  if (rr <= 0) return -1;

  if (rr <= 8 || rr >= 31) return 3;
  if ((rr >= 9 && rr <= 11) || (rr >= 25 && rr <= 30)) return 2;
  if (rr >= 21 && rr <= 24) return 1;
  if (rr >= 12 && rr <= 20) return 0;

  return 1;
}

int getSpo2LevelCOPD(int spo2) {
  if (spo2 <= 0) return -1;

  if (spo2 <= 85) return 3;
  if ((spo2 >= 86 && spo2 <= 87) || spo2 >= 95) return 2;
  if (spo2 >= 93 && spo2 <= 94) return 1;
  if (spo2 >= 88 && spo2 <= 92) return 0;

  return 1;
}

int getHRLevelMedical(int hr) {
  if (hr <= 0) return -1;

  if (hr <= 40 || hr >= 131) return 3;
  if ((hr >= 41 && hr <= 50) || (hr >= 111 && hr <= 130)) return 2;
  if (hr >= 91 && hr <= 110) return 1;
  if (hr >= 51 && hr <= 90) return 0;

  return 1;
}

int getTempLevelMedical(float temp) {
  if (temp < 20.0 || temp > 50.0) return -1;

  if (temp <= 35.0) return 3;
  if ((temp >= 35.1 && temp <= 35.9) || temp >= 39.1) return 2;
  if (temp >= 38.1 && temp <= 39.0) return 1;
  if (temp >= 36.0 && temp <= 38.0) return 0;

  return 1;
}

String levelCauseText(String name, int level, String valueText) {
  if (level <= 0) return "";

  String s = name + " BAT THUONG (" + valueText + ")";
  if (level == 1) s += " - M1";
  else if (level == 2) s += " - M2";
  else if (level == 3) s += " - M3";
  return s;
}

// =====================================================
// CANH BAO 4 CHI SO
// =====================================================
void evaluateAlert() {
  unsigned long now = millis();

  int rrNowForAlert = getRRDisplay();
  int rrFast = getRRForFastHighAlert();

  // Neu co RR nhanh hop le va du it nhat 3 nhip, uu tien RR nhanh cho canh bao RR cao.
  if (rrFast > 0) {
    rrNowForAlert = rrFast;
  }

  int newAlertLevel = 0;
  String causes = "";
  alertLevel = 0;
  alertMessage = "";

  // Neu RR ve lai >=6 thi xoa bo dem RR thap cu de tranh giu canh bao sai.
  if (rrNowForAlert >= 6) {
    rrVeryLowRepeat = 0;
    rrLowWarnRepeat = 0;
    rrLowHighRepeat = 0;
  }

  // Chua du 4 chi so thi khong ket luan canh bao.
  if (!isAllVitalsReadyForCurrent()) {
    alertLevel = 0;
    alertMessage = "CHUA DU 4 CHI SO - KHONG KET LUAN CANH BAO | THIEU: " + missingVitalsText();
    return;
  }

  // =====================================================
  // DANH GIA THEO BO NGUONG M0-M3 THAM KHAO GOLD/NICE/NEWS2
  // =====================================================
  int rrLevel = getRRLevelMedical(rrNowForAlert);
  int spo2Level = getSpo2LevelCOPD(currentSpO2);
  int hrLevel = getHRLevelMedical(currentHR);
  int tempLevel = getTempLevelMedical(currentTemp);

  if (rrLevel < 0 || spo2Level < 0 || hrLevel < 0 || tempLevel < 0) {
    alertLevel = 0;
    alertMessage = "DU LIEU KHONG HOP LE - KHONG KET LUAN CANH BAO | THIEU: " + missingVitalsText();
    return;
  }

  newAlertLevel = max(max(rrLevel, spo2Level), max(hrLevel, tempLevel));

  if (rrLevel > 0) {
    addCause(causes, levelCauseText("RR", rrLevel, String(rrNowForAlert) + " lan/phut"));
  }

  if (spo2Level > 0) {
    addCause(causes, levelCauseText("SpO2", spo2Level, String(currentSpO2) + " %"));
  }

  if (hrLevel > 0) {
    addCause(causes, levelCauseText("HR", hrLevel, String(currentHR) + " lan/phut"));
  }

  if (tempLevel > 0) {
    addCause(causes, levelCauseText("Nhiet do", tempLevel, String(currentTemp, 1) + " C"));
  }

  // =====================================================
  // CANH BAO KET HOP - UU TIEN COPD
  // =====================================================
  if (rrNowForAlert >= 25 && currentSpO2 <= 87) {
    applyAlert(3, "RR CAO + SpO2 THAP", newAlertLevel, causes);
  }
  else if (rrNowForAlert >= 21 && currentSpO2 <= 87) {
    applyAlert(2, "RR TANG + SpO2 THAP", newAlertLevel, causes);
  }

  if (rrNowForAlert >= 25 && currentHR >= 111) {
    applyAlert(2, "RR CAO + HR TANG", newAlertLevel, causes);
  }

  if (currentSpO2 <= 87 && currentHR >= 111) {
    applyAlert(2, "SpO2 THAP + HR TANG", newAlertLevel, causes);
  }

  // =====================================================
  // KET LUAN BINH THUONG
  // =====================================================
  if (causes.length() == 0) {
    causes = "DU 4 CHI SO - BINH THUONG THEO BO NGUONG COPD M0-M3";
    newAlertLevel = 0;
  }

  alertLevel = newAlertLevel;
  alertMessage = causes;

  beepAlert(alertLevel);
}
