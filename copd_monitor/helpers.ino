// helpers: Helper functions: readiness checks, status/level text, JSON escaping, alert helpers, buzzer.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// HAM PHU
// =====================================================
bool isMaxReady() {
  // Chi so SpO2/HR hien tai chi duoc xem la hop le khi:
  // - MAX30102 co module,
  // - IR cho thay co dat tay that,
  // - HR/SpO2 vua moi cap nhat trong vai giay gan day.
  if (!max30102_found) return false;
  if (!max30102_ok) return false;
  if (!maxFingerPresent) return false;
  if (currentHR <= 0 || currentSpO2 <= 0) return false;
  if (lastValidMaxCurrentTime == 0) return false;
  if (millis() - lastValidMaxCurrentTime > MAX_CURRENT_HOLD_MS) return false;
  return true;
}


bool isTemperatureReady() {
  return (currentTemp >= 34.0 && currentTemp <= 42.0);
}


String missingVitalsText() {
  String missing = "";

  if (getRRDisplay() <= 0) addCause(missing, "RR");
  if (!isMaxReady()) addCause(missing, "SpO2/HR");
  if (!isTemperatureReady()) addCause(missing, "Nhiet do");

  if (missing.length() == 0) return "KHONG THIEU";
  return missing;
}


bool isAllVitalsReadyForCurrent() {
  return (getRRDisplay() > 0 && isMaxReady() && isTemperatureReady());
}


String levelText(int level) {
  if (level == 0) return "Binh thuong";
  if (level == 1) return "Canh bao nhe";
  if (level == 2) return "Nguy co cao";
  return "NGUY CAP / SOS";
}


String getSystemStatusMessage() {
  if (!isAllVitalsReadyForCurrent()) return "CHO DU 4 CHI SO";
  return "DANG DANH GIA 4 CHI SO";
}


String getAlertLevelText() {
  if (!isAllVitalsReadyForCurrent()) return "KHONG HIEN THI - CHUA DU 4 CHI SO";
  return levelText(alertLevel);
}


String getEarlyLevelText() {
  if (!earlyPredictReady) return "CHUA SAN SANG";
  return levelText(earlyWarningLevel);
}


String getEarlyPhaseText() {
  if (!earlyInitialStabilized) {
    if (earlyStableStart == 0) {
      return "CHO_DEO_CAM_BIEN";
    }
    return "ON_DINH_CAM_BIEN_3_PHUT_DAU";
  }

  unsigned long now = millis();
  if (earlyInitialCompletedTime > 0 && now - earlyInitialCompletedTime < EARLY_ANALYSIS_MS) {
    return "DANG_THU_DU_LIEU_NGAM_2P";
  }

  if (earlyLastPredictTime > 0 && now - earlyLastPredictTime < EARLY_PREDICT_INTERVAL_MS) {
    return earlyPredictReady ? "GIU_KET_QUA_DU_BAO_GAN_NHAT" : "CHO_LAN_DU_BAO_TIEP_THEO";
  }

  if (isEarlyMissingOverLimit()) {
    return "KHONG_DU_BAO_MAT_DU_LIEU_QUA_GIOI_HAN";
  }

  if (!earlyPredictReady) {
    return "CHUA_DU_MAU_HOP_LE_DE_DU_BAO";
  }

  return "SAN_SANG_DU_BAO_TRUOC_5_PHUT";
}


String jsonEscape(String s) {
  s.replace("\\", "\\\\");
  s.replace("\"", "\\\"");
  s.replace("\n", " ");
  s.replace("\r", " ");
  return s;
}


void addCause(String &causes, String cause) {
  if (causes.length() > 0) causes += " | ";
  causes += cause;
}


void applyAlert(int level, String cause, int &newAlertLevel, String &causes) {
  if (level > newAlertLevel) {
    newAlertLevel = level;
  }


  addCause(causes, cause);
}


void beepAlert(int level) {
#if USE_BUZZER
  if (level >= 2) {
    for (int i = 0; i < 3; i++) {
      digitalWrite(BUZZER_PIN, HIGH);
      delay(80);
      digitalWrite(BUZZER_PIN, LOW);
      delay(80);
    }
  } else if (level == 1) {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(200);
    digitalWrite(BUZZER_PIN, LOW);
  }
#endif
}
