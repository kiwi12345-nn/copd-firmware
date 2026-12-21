// early_warning: Early warning: sliding window of samples and a 5-minute trend forecast (rule-based).
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// CANH BAO SOM TRUOC 5 PHUT - XU HUONG 4 CHI SO
// Giai thich:
// - 3 phut dau sau khi co du 4 chi so: chi thu thap du lieu nen va on dinh cam bien.
// - Trong 3 phut nay, khong dua ra ket luan canh bao som de tranh du bao sai.
// - Canh bao hien tai van hoat dong binh thuong trong luc cho 3 phut.
// - Sau 3 phut va 2 phut thu du lieu ngam, he thong du bao nguy co trong 5 phut tiep theo.
// =====================================================
bool isDeviceWornForEarly() {
  // Chi can co dau hieu dang deo cam bien thi bat dau dem 3 phut.
  // Khong bat buoc RR phai luon hien vi RR de bi --- trong qua trinh test.
  int rr = getRRDisplay();
  bool rrSeen = (rr > 0);
  bool maxSeen = isMaxReady();
  bool tempSeen = isTemperatureReady();

  if (rrSeen || maxSeen || tempSeen) {
    earlyLastAnySensorTime = millis();
    return true;
  }

  if (earlyLastAnySensorTime > 0 && millis() - earlyLastAnySensorTime <= EARLY_DEVICE_OFF_RESET_MS) {
    return true;
  }

  return false;
}


bool getEarlyVitalsTolerant(int &rr, int &spo2, int &hr, float &temp) {
  unsigned long now = millis();

  int rrNow = getRRDisplay();
  if (rrNow > 0) {
    earlyLastRR = rrNow;
    earlyLastRRTime = now;
  }

  if (isMaxReady()) {
    earlyLastSpO2 = currentSpO2;
    earlyLastHR = currentHR;
    earlyLastMaxTime = now;
  }

  if (isTemperatureReady()) {
    earlyLastTemp = currentTemp;
    earlyLastTempTime = now;
  }

  bool rrOk = (earlyLastRR > 0 && earlyLastRRTime > 0 && now - earlyLastRRTime <= EARLY_RR_HOLD_MS);
  bool maxOk = (earlyLastSpO2 > 0 && earlyLastHR > 0 && earlyLastMaxTime > 0 && now - earlyLastMaxTime <= EARLY_MAX_HOLD_MS);
  bool tempOk = (earlyLastTemp >= 34.0 && earlyLastTemp <= 42.0 && earlyLastTempTime > 0 && now - earlyLastTempTime <= EARLY_TEMP_HOLD_MS);

  if (!rrOk || !maxOk || !tempOk) {
    rr = 0;
    spo2 = 0;
    hr = 0;
    temp = 0.0;
    return false;
  }

  rr = earlyLastRR;
  spo2 = earlyLastSpO2;
  hr = earlyLastHR;
  temp = earlyLastTemp;
  return true;
}


bool isAllVitalsReadyForEarly() {
  int rr, spo2, hr;
  float temp;
  return getEarlyVitalsTolerant(rr, spo2, hr, temp);
}


void clearEarlyPredictionValues() {
  rrTrendPerMin = 0.0;
  spo2TrendPerMin = 0.0;
  hrTrendPerMin = 0.0;
  tempTrendPerMin = 0.0;

  rrPred2Min = 0.0;
  rrPred5Min = 0.0;
  spo2Pred2Min = 0.0;
  spo2Pred5Min = 0.0;
  hrPred2Min = 0.0;
  hrPred5Min = 0.0;
  tempPred2Min = 0.0;
  tempPred5Min = 0.0;
}


void resetEarlyWarning(String msg) {
  // Chi reset ve giai doan 3 phut dau neu CHUA hoan thanh on dinh ban dau.
  // Sau khi da on dinh 3 phut dau, mat tin hieu ngan se KHONG quay lai dem 3 phut.
  if (!earlyInitialStabilized) {
    vitalBufferIndex = 0;
    vitalBufferCount = 0;
    earlyStableStart = 0;
    earlyInitialCompletedTime = 0;
    earlyLastPredictTime = 0;
    earlyPredictionCount = 0;
    earlyNextPredictLeftSec = 0;
    earlyStableLeftSec = 180;
  } else {
    earlyStableLeftSec = 0;
  }

  earlyPredictReady = false;
  earlyWarningLevel = 0;
  earlyWarningMessage = msg;
  earlyValidSamplesLast90 = 0;
  earlyValidSamplesPrev90 = 0;
  earlyTotalSamplesLast90 = 0;
  earlyMissingRRLast90 = 0;
  earlyMissingSpO2Last90 = 0;
  earlyMissingHRLast90 = 0;
  earlyMissingTempLast90 = 0;

  if (!earlyInitialStabilized) {
    earlyWarningConclusion = "CHUA KET LUAN SOM";
  } else {
    earlyWarningConclusion = "CHUA KET LUAN SOM";
  }

  clearEarlyPredictionValues();
}


bool pushVitalSample(unsigned long now) {
  // Ham nay luu 1 mau moi moi giay cho canh bao som.
  // LUU Y QUAN TRONG:
  // - SpO2/HR tu MAX30102 co the bi thu vien tra ve loi trong vai giay
  //   du tay van dat tren cam bien.
  // - Vi vay canh bao som khong dem mat mau dua tren gia tri "tuc thoi" qua gat.
  // - Mau duoc xem la hop le neu con gia tri hop le gan nhat trong gioi han HOLD.
  // - Cach nay khong lam Flex de dem nhịp gia, vi thuat toan dem RR van giu dieu kien tang -> dinh -> giam.

  int rr = 0;
  int spo2 = 0;
  int hr = 0;
  float temp = 0.0;

  bool tolerantOk = getEarlyVitalsTolerant(rr, spo2, hr, temp);

  // Cac co nay dung de dem mat du lieu trong 2 phut sau khi da ap dung co che giu ngan han.
  // Neu cam bien chi chap chon ngan han nhung van duoc deo lien tuc thi khong khoa canh bao som.
  bool rrForEarlyOk = (rr > 0);
  bool spo2ForEarlyOk = (spo2 > 0);
  bool hrForEarlyOk = (hr > 0);
  bool tempForEarlyOk = (temp >= 32.0 && temp <= 42.0);

  vitalBuffer[vitalBufferIndex].t = now;
  vitalBuffer[vitalBufferIndex].rr = rr;
  vitalBuffer[vitalBufferIndex].spo2 = spo2;
  vitalBuffer[vitalBufferIndex].hr = hr;
  vitalBuffer[vitalBufferIndex].temp = temp;
  vitalBuffer[vitalBufferIndex].valid = tolerantOk;
  vitalBuffer[vitalBufferIndex].rrRawOk = rrForEarlyOk;
  vitalBuffer[vitalBufferIndex].spo2RawOk = spo2ForEarlyOk;
  vitalBuffer[vitalBufferIndex].hrRawOk = hrForEarlyOk;
  vitalBuffer[vitalBufferIndex].tempRawOk = tempForEarlyOk;

  vitalBufferIndex = (vitalBufferIndex + 1) % EARLY_BUFFER_SIZE;
  if (vitalBufferCount < EARLY_BUFFER_SIZE) {
    vitalBufferCount++;
  }

  return tolerantOk;
}


bool averageWindow(unsigned long now, unsigned long minAgeMs, unsigned long maxAgeMs,
                   float &avgRR, float &avgSpO2, float &avgHR, float &avgTemp, int &count) {
  float sumRR = 0.0;
  float sumSpO2 = 0.0;
  float sumHR = 0.0;
  float sumTemp = 0.0;
  count = 0;

  for (int i = 0; i < vitalBufferCount; i++) {
    if (!vitalBuffer[i].valid || vitalBuffer[i].t == 0) continue;
    if (now < vitalBuffer[i].t) continue;

    unsigned long age = now - vitalBuffer[i].t;

    if (age >= minAgeMs && age < maxAgeMs) {
      sumRR += vitalBuffer[i].rr;
      sumSpO2 += vitalBuffer[i].spo2;
      sumHR += vitalBuffer[i].hr;
      sumTemp += vitalBuffer[i].temp;
      count++;
    }
  }

  // Chi can toi thieu 10 mau hop le trong cua so de tranh bi ket o "chua du du lieu".
  // Moi mau duoc lay 1 giay/lần.
  if (count < 10) {
    avgRR = 0.0;
    avgSpO2 = 0.0;
    avgHR = 0.0;
    avgTemp = 0.0;
    return false;
  }

  avgRR = sumRR / count;
  avgSpO2 = sumSpO2 / count;
  avgHR = sumHR / count;
  avgTemp = sumTemp / count;
  return true;
}


void countMissingWindow(unsigned long now, unsigned long minAgeMs, unsigned long maxAgeMs,
                        int &total, int &missingRR, int &missingSpO2, int &missingHR, int &missingTemp) {
  total = 0;
  missingRR = 0;
  missingSpO2 = 0;
  missingHR = 0;
  missingTemp = 0;

  for (int i = 0; i < vitalBufferCount; i++) {
    if (vitalBuffer[i].t == 0) continue;
    if (now < vitalBuffer[i].t) continue;

    unsigned long age = now - vitalBuffer[i].t;
    if (age >= minAgeMs && age < maxAgeMs) {
      total++;
      if (!vitalBuffer[i].rrRawOk) missingRR++;
      if (!vitalBuffer[i].spo2RawOk) missingSpO2++;
      if (!vitalBuffer[i].hrRawOk) missingHR++;
      if (!vitalBuffer[i].tempRawOk) missingTemp++;
    }
  }
}


bool isEarlyRRGoneTooLong() {
  // RR la tin hieu theo chu ky nen khong bat buoc moi giay deu co RR moi.
  // Quy tac dung de bao ve: chi khoa canh bao som neu khong co RR hop le qua 60 giay.
  // Cach nay KHONG lam Flex de dem nhịp gia, vi khong thay doi thuat toan dem nhip.
  return (earlyLastRRTime == 0 || millis() - earlyLastRRTime > EARLY_RR_MAX_GAP_FOR_PREDICT_MS);
}


bool isEarlyMissingOverLimit() {
  return (isEarlyRRGoneTooLong() ||
          earlyMissingSpO2Last90 > EARLY_MAX_MISSING_PER_VITAL_120S ||
          earlyMissingHRLast90 > EARLY_MAX_MISSING_PER_VITAL_120S ||
          earlyMissingTempLast90 > EARLY_MAX_MISSING_PER_VITAL_120S);
}


String earlyMissingOverLimitText() {
  String s = "";
  if (isEarlyRRGoneTooLong()) addCause(s, "RR khong co gia tri hop le qua 60 giay");
  if (earlyMissingSpO2Last90 > EARLY_MAX_MISSING_PER_VITAL_120S) addCause(s, "SpO2 mat qua gioi han");
  if (earlyMissingHRLast90 > EARLY_MAX_MISSING_PER_VITAL_120S) addCause(s, "HR mat qua gioi han");
  if (earlyMissingTempLast90 > EARLY_MAX_MISSING_PER_VITAL_120S) addCause(s, "Nhiet do mat qua gioi han");
  if (s.length() == 0) return "KHONG";
  return s;
}


void applyEarlyAlert(int level, String cause, int &newLevel, String &causes) {
  if (level > newLevel) {
    newLevel = level;
  }
  addCause(causes, cause);
}


String buildEarlyConclusion(int level) {
  if (level == 0) {
    return "KET LUAN SOM: Xu huong on dinh, chua phat hien nguy co bat thuong trong 5 phut toi.";
  }

  if (level == 1) {
    return "KET LUAN SOM: Co dau hieu nguy co nhe trong 5 phut toi. Can theo doi sat, nghi ngoi va kiem tra lai cam bien.";
  }

  if (level == 2) {
    return "KET LUAN SOM: Nguy co cao trong 5 phut toi. Can bao nguoi cham soc, do lai chi so va chuan bi lien he y te neu khong cai thien.";
  }

  return "KET LUAN SOM: Nguy co rat cao/SOS trong 5 phut toi. Can xu ly kip thoi, lien he nguoi cham soc/y te hoac den co so y te gan nhat.";
}


void evaluateEarlyWarningRules() {
  int newEarlyLevel = 0;
  String earlyCauses = "";

  int rrPredRound = (int)round(rrPred5Min);
  int spo2PredRound = (int)round(spo2Pred5Min);
  int hrPredRound = (int)round(hrPred5Min);

  int rrLevel = getRRLevelMedical(rrPredRound);
  int spo2Level = getSpo2LevelCOPD(spo2PredRound);
  int hrLevel = getHRLevelMedical(hrPredRound);
  int tempLevel = getTempLevelMedical(tempPred5Min);

  if (rrLevel > 0) applyEarlyAlert(rrLevel, "DU BAO RR=" + String(rrPred5Min, 1) + " TRONG 5 PHUT", newEarlyLevel, earlyCauses);
  if (spo2Level > 0) applyEarlyAlert(spo2Level, "DU BAO SpO2=" + String(spo2Pred5Min, 1) + " TRONG 5 PHUT", newEarlyLevel, earlyCauses);
  if (hrLevel > 0) applyEarlyAlert(hrLevel, "DU BAO HR=" + String(hrPred5Min, 1) + " TRONG 5 PHUT", newEarlyLevel, earlyCauses);
  if (tempLevel > 0) applyEarlyAlert(tempLevel, "DU BAO T=" + String(tempPred5Min, 1) + " TRONG 5 PHUT", newEarlyLevel, earlyCauses);

  // Canh bao ket hop theo huong COPD: SpO2 giam kem RR/HR tang nguy hiem hon tung chi so rieng le.
  if (spo2Pred5Min <= 87.0 && rrPred5Min >= 25.0) {
    applyEarlyAlert(3, "DU BAO RR CAO + SpO2 THAP", newEarlyLevel, earlyCauses);
  } else if (spo2Pred5Min <= 87.0 && rrPred5Min >= 21.0) {
    applyEarlyAlert(2, "DU BAO RR TANG + SpO2 THAP", newEarlyLevel, earlyCauses);
  }

  if (spo2Pred5Min <= 87.0 && hrPred5Min >= 111.0) {
    applyEarlyAlert(2, "DU BAO SpO2 THAP + HR TANG", newEarlyLevel, earlyCauses);
  }

  // Xu huong xau: uu tien khi SpO2 dang giam va RR/HR dang tang.
  if (spo2TrendPerMin <= -0.5 && rrTrendPerMin >= 1.0 && hrTrendPerMin >= 2.0) {
    applyEarlyAlert(3, "XU HUONG XAU: SpO2 GIAM + RR TANG + HR TANG", newEarlyLevel, earlyCauses);
  } else if (spo2TrendPerMin <= -0.3 && rrTrendPerMin >= 0.8) {
    applyEarlyAlert(2, "XU HUONG XAU: SpO2 GIAM + RR TANG", newEarlyLevel, earlyCauses);
  }

  if (earlyCauses.length() == 0) {
    earlyCauses = "XU HUONG ON DINH - CHUA THAY NGUY CO 5 PHUT TOI";
  }

  earlyPredictReady = true;
  earlyWarningLevel = newEarlyLevel;
  earlyWarningMessage = earlyCauses;
  earlyWarningConclusion = buildEarlyConclusion(newEarlyLevel);
}


void evaluateEarlyWarning() {
  unsigned long now = millis();

  if (now - lastEarlySample < EARLY_SAMPLE_INTERVAL_MS) return;
  lastEarlySample = now;

  bool deviceWorn = isDeviceWornForEarly();
  bool readyNow = isAllVitalsReadyForEarly();

  // Neu thao het cam bien qua lau thi moi reset lai tu dau.
  // Khong reset giai doan on dinh chi vi RR tam thoi bi ---.
  if (!deviceWorn) {
    // Chi khi thao/mat TOAN BO cam bien qua lau moi khoi dong lai tu dau.
    // Truong hop nay khac voi RR=--- ngan han.
    earlyInitialStabilized = false;
    resetEarlyWarning("CHO DEO CAM BIEN");
    return;
  }

  // GIAI DOAN 1: 3 PHUT DAU SAU KHI DEO CAM BIEN
  // Dong ho on dinh chi chay mot lan, khong quay lai giai doan on dinh khi RR mat ngan.
  if (!earlyInitialStabilized) {
    if (earlyStableStart == 0) {
      earlyStableStart = now;
    }

    if (readyNow) {
      pushVitalSample(now);
    }

    unsigned long stableTime = now - earlyStableStart;
    if (stableTime < EARLY_STABILIZATION_MS) {
      earlyStableLeftSec = (EARLY_STABILIZATION_MS - stableTime + 999) / 1000;
      earlyPredictReady = false;
      earlyWarningLevel = 0;
      earlyWarningMessage = "DANG ON DINH CAM BIEN 3 PHUT DAU";
      earlyWarningConclusion = "CHUA KET LUAN SOM";
      clearEarlyPredictionValues();
      return;
    }

    // Da het 3 phut dau. Tu luc nay tro di KHONG reset lai 3 phut vi RR=--- ngan han.
    earlyInitialStabilized = true;
    earlyInitialCompletedTime = now;
    earlyLastPredictTime = 0;
    earlyPredictionCount = 0;
    earlyNextPredictLeftSec = EARLY_ANALYSIS_MS / 1000;
    earlyStableLeftSec = 0;
    earlyPredictReady = false;
    earlyWarningLevel = 0;
    earlyWarningMessage = "DANG THU DU LIEU NGAM 2P";
    earlyWarningConclusion = "CHUA KET LUAN SOM";
    clearEarlyPredictionValues();
    return;
  }

  // GIAI DOAN 2: SAU 3 PHUT DAU, THU DU LIEU NGAM 2P
  // Moi giay deu luu 1 mau de dem so lan tung chi so bi mat.
  // RR/SpO2/HR/T mat ngan han van co the dung gia tri hop le gan nhat,
  // nhung neu bat ky chi so nao mat >15 lan trong 2 phut thi KHONG dua ra canh bao som.
  pushVitalSample(now);

  if (earlyInitialCompletedTime > 0 && now - earlyInitialCompletedTime < EARLY_ANALYSIS_MS) {
    unsigned long left = EARLY_ANALYSIS_MS - (now - earlyInitialCompletedTime);
    earlyNextPredictLeftSec = (left + 999) / 1000;
    earlyPredictReady = false;
    earlyWarningLevel = 0;
    earlyWarningMessage = "DANG THU DU LIEU NGAM 2P";
    earlyWarningConclusion = "CHUA KET LUAN SOM";
    clearEarlyPredictionValues();
    return;
  }

  // Da co du 2 phut du lieu moi nhat. Tu day tro di chi tinh toan va in ket qua du bao MOI moi 2 phut/lần.
  // Giua hai lan cap nhat, van tiep tuc thu mau moi nhung giu ket qua du bao gan nhat.
  if (earlyLastPredictTime > 0 && now - earlyLastPredictTime < EARLY_PREDICT_INTERVAL_MS) {
    unsigned long left = EARLY_PREDICT_INTERVAL_MS - (now - earlyLastPredictTime);
    earlyNextPredictLeftSec = (left + 999) / 1000;
    return;
  }
  earlyNextPredictLeftSec = 0;

  float rrNowAvg, spo2NowAvg, hrNowAvg, tempNowAvg;
  float rrPrev, spo2Prev, hrPrev, tempPrev;
  int countNow = 0;
  int countPrev = 0;

  bool okNow = averageWindow(now, 0, EARLY_ANALYSIS_MS, rrNowAvg, spo2NowAvg, hrNowAvg, tempNowAvg, countNow);
  bool okPrev = averageWindow(now, EARLY_ANALYSIS_MS, EARLY_ANALYSIS_MS * 2, rrPrev, spo2Prev, hrPrev, tempPrev, countPrev);

  earlyValidSamplesLast90 = countNow;
  earlyValidSamplesPrev90 = countPrev;

  countMissingWindow(now, 0, EARLY_ANALYSIS_MS,
                     earlyTotalSamplesLast90,
                     earlyMissingRRLast90,
                     earlyMissingSpO2Last90,
                     earlyMissingHRLast90,
                     earlyMissingTempLast90);

  // Trong 2 phut, neu bat ky chi so nao bi mat >15 lan thi KHONG dua ra canh bao som.
  // Dieu nay tranh du bao sai khi cam bien chap chon qua nhieu.
  if (isEarlyMissingOverLimit()) {
    earlyLastPredictTime = now;
    earlyPredictionCount++;
    earlyPredictReady = false;
    earlyWarningLevel = 0;
    earlyWarningMessage = "KHONG DU BAO: " + earlyMissingOverLimitText();
    earlyWarningConclusion = "CHUA KET LUAN SOM - DU LIEU CAM BIEN KHONG ON DINH";
    clearEarlyPredictionValues();
    return;
  }

  // 2 phut co khoang 90 mau. Chi can du 30 mau hop le de du bao.
  // RR=--- vai lan KHONG lam mat du bao, neu khong vuot qua 15 lan/2 phut.
  if (!okNow || countNow < EARLY_MIN_VALID_SAMPLES_120S) {
    earlyLastPredictTime = now;
    earlyPredictionCount++;
    earlyPredictReady = false;
    earlyWarningLevel = 0;
    earlyWarningMessage = "CHUA DU MAU HOP LE DE DU BAO SOM";
    earlyWarningConclusion = "CHUA KET LUAN SOM";
    clearEarlyPredictionValues();
    return;
  }

  float rrNow = rrNowAvg;
  float spo2Now = spo2NowAvg;
  float hrNow = hrNowAvg;
  float tempNow = tempNowAvg;

  if (okPrev && countPrev >= EARLY_MIN_VALID_SAMPLES_120S) {
    float analysisMinutes = EARLY_ANALYSIS_MS / 60000.0;
    rrTrendPerMin = (rrNow - rrPrev) / analysisMinutes;
    spo2TrendPerMin = (spo2Now - spo2Prev) / analysisMinutes;
    hrTrendPerMin = (hrNow - hrPrev) / analysisMinutes;
    tempTrendPerMin = (tempNow - tempPrev) / analysisMinutes;
  } else {
    rrTrendPerMin = 0.0;
    spo2TrendPerMin = 0.0;
    hrTrendPerMin = 0.0;
    tempTrendPerMin = 0.0;
  }

  // Gioi han toc do thay doi de tranh du bao qua da khi cam bien nhieu.
  // Đây là giới hạn kỹ thuật bảo vệ, không phải kết luận y khoa.
  rrTrendPerMin = constrain(rrTrendPerMin, -4.0, 4.0);
  spo2TrendPerMin = constrain(spo2TrendPerMin, -3.0, 1.0);
  hrTrendPerMin = constrain(hrTrendPerMin, -12.0, 12.0);
  tempTrendPerMin = constrain(tempTrendPerMin, -0.5, 0.5);

  rrPred2Min = rrNow + rrTrendPerMin * 2.0;
  rrPred5Min = rrNow + rrTrendPerMin * 5.0;

  spo2Pred2Min = spo2Now + spo2TrendPerMin * 2.0;
  spo2Pred5Min = spo2Now + spo2TrendPerMin * 5.0;

  hrPred2Min = hrNow + hrTrendPerMin * 2.0;
  hrPred5Min = hrNow + hrTrendPerMin * 5.0;

  tempPred2Min = tempNow + tempTrendPerMin * 2.0;
  tempPred5Min = tempNow + tempTrendPerMin * 5.0;

  if (rrPred2Min < 0) rrPred2Min = 0;
  if (rrPred5Min < 0) rrPred5Min = 0;
  if (spo2Pred2Min < 0) spo2Pred2Min = 0;
  if (spo2Pred5Min < 0) spo2Pred5Min = 0;
  if (spo2Pred2Min > 100) spo2Pred2Min = 100;
  if (spo2Pred5Min > 100) spo2Pred5Min = 100;
  if (hrPred2Min < 0) hrPred2Min = 0;
  if (hrPred5Min < 0) hrPred5Min = 0;

  evaluateEarlyWarningRules();
  earlyLastPredictTime = now;
  earlyPredictionCount++;
}
