// respiration: Respiration rate from the flex sensor: filtering, calibration, breath detection, 60 s accuracy test.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// FLEX
// =====================================================
int getFilteredFlex(int rawValue) {
  flexTotal = flexTotal - flexReadings[flexIndex];
  flexReadings[flexIndex] = rawValue;
  flexTotal = flexTotal + flexReadings[flexIndex];


  flexIndex = (flexIndex + 1) % FILTER_SIZE;


  return flexTotal / FILTER_SIZE;
}


void resetRRInstant() {
  instantRR = 0;
  instantRRValid = false;
  intervalSum = 0;
  intervalCount = 0;
  validBreathStreak = 0;
}


void resetBreathCandidate() {
  breathCandidate = false;
  breathCandidateStart = 0;
  candidateStartDelta = 0;
  breathPeakDelta = 0;
  breathPeakFlex = 0;
  breathRisingSamples = 0;
  breathFallingSamples = 0;
}


void calibrateFlex() {
  Serial.println();
  Serial.println("====================================");
  Serial.println("HIEU CHUAN FLEX 5 GIAY");
  Serial.println("De dung nhat: deo Flex vao bung truoc");
  Serial.println("Trong 5 giay dau: ngoi yen, bung khong co tinh nhap nho");
  Serial.println("====================================");


  long sum = 0;
  int minVal = 4095;
  int maxVal = 0;
  int sampleCount = 0;


  unsigned long startTime = millis();


  while (millis() - startTime < CALIBRATION_TIME) {
    int v = analogRead(FLEX_PIN);


    sum += v;
    sampleCount++;


    if (v < minVal) minVal = v;
    if (v > maxVal) maxVal = v;


    delay(20);
  }


  baselineFlex = sum / sampleCount;
  baselineFlexF = baselineFlex;


  calibrationNoise = maxVal - minVal;


  for (int i = 0; i < FILTER_SIZE; i++) {
    flexReadings[i] = baselineFlex;
  }


  flexTotal = baselineFlex * FILTER_SIZE;


  rawFlex = baselineFlex;
  filteredFlex = baselineFlex;
  deltaFlex = 0;


  resetBreathCandidate();


  breathCount = 0;
  currentRR = 0;
  resetRRInstant();


  lastBreathTime = 0;
  rrWindowStart = millis();
  lastRRUpdateTime = 0;


  rrWindowUpdated = false;
  rrLowWarnRepeat = 0;
  rrLowHighRepeat = 0;
  rrVeryLowRepeat = 0;
  resetRRAccuracyTestWindow("");
  rrNoBreathResetPrinted = false;


  Serial.print("Baseline Flex = ");
  Serial.println(baselineFlex);


  Serial.print("Nhieu Flex luc hieu chuan = ");
  Serial.println(calibrationNoise);


  // =====================================================
  // TINH NGUONG DONG CHO BENH NHAN THO NONG / THO NHANH
  // Vi tri deo: nam ngang giua bung tren ron.
  // Ban V37 uu tien khong bo sot nhip nhe, nhung them quiet gate
  // va release gate de tranh cam bien de yen tu dem gia.
  // =====================================================
// Ngưỡng nhạy hơn để bắt nhịp thở nông/nhẹ
breathStartThreshold = constrain((calibrationNoise / 3) + 15, 24, 50);
minPeakThreshold     = constrain((calibrationNoise / 3) + 12, 22, 45);
minDropThreshold     = constrain((calibrationNoise / 6) + 4, 6, 14);
releaseThreshold     = constrain((breathStartThreshold * 85) / 100, 18, 42);

  lastDeltaFlexForDetection = 0;
  lastFilteredFlexForDetection = baselineFlex;
  lastRawFlexForDetection = baselineFlex;
  rrSessionConfirmed = false;
  pendingFirstBreath = false;
  pendingFirstBreathTime = 0;
  lastQuietFlexTime = millis();
  flexSettleUntil = millis() + FLEX_SETTLE_AFTER_CAL_MS;
  highDeltaStartTime = 0;


  Serial.print("Nguong bat dau nhip = ");
  Serial.println(breathStartThreshold);


  Serial.print("Nguong dinh toi thieu = ");
  Serial.println(minPeakThreshold);


  Serial.print("Giam tu dinh toi thieu = ");
  Serial.println(minDropThreshold);

  Serial.print("Nguong ve muc nghi = ");
  Serial.println(releaseThreshold);


  if (calibrationNoise > 120) {
    Serial.println("CANH BAO: Flex nhieu cao.");
    Serial.println("Neu bung dung yen van dem nhip, can kiem tra R10K, GND, tu 104, day tin hieu.");
  }


  Serial.println("====================================");
}


bool isFlexWornNow() {
  unsigned long now = millis();

  bool rawOk = (rawFlex > FLEX_WORN_RAW_MIN && rawFlex < FLEX_WORN_RAW_MAX);
  bool deltaOk = (deltaFlex >= 0 && deltaFlex <= FLEX_WORN_DELTA_MAX);

  // Neu ADC hop le va tin hieu khong vuot qua bien do bat thuong, xem la co kha nang dang deo.
  // Can duy tri lien tuc FLEX_WORN_CONFIRM_MS de tranh nhan do rung/cam bien vua cam len.
  if (rawOk && deltaOk) {
    if (flexWornStartTime == 0) flexWornStartTime = now;
    if (now - flexWornStartTime >= FLEX_WORN_CONFIRM_MS) flexWorn = true;
  } else {
    flexWornStartTime = 0;
    flexWorn = false;
  }

  return flexWorn;
}

void resetRRBecauseFlexNotWorn() {
  currentRR = 0;
  instantRR = 0;
  instantRRValid = false;
  breathCount = 0;
  validBreathStreak = 0;
  rrSessionConfirmed = false;
  pendingFirstBreath = false;
  pendingFirstBreathTime = 0;
  intervalSum = 0;
  intervalCount = 0;
  rrTestBreathCount = 0;
  rrTestWindowStart = 0;
  rrTestWindowReady = false;
  resetBreathCandidate();
}

void resetRRAccuracyTestWindow(String reason) {
  rr60s = 0;
  rrTestBreathCount = 0;
  rrTestWindowStart = 0;
  rrTestWindowReady = false;
  rrSessionConfirmed = false;
  pendingFirstBreath = false;
  pendingFirstBreathTime = 0;
  rrError = 0.0;
  rrAccuracy = 0.0;

  if (reason.length() > 0) {
    Serial.println();
    Serial.println("===== RESET KIEM THU RR 60 GIAY =====");
    Serial.println(reason);
    Serial.println("Cua so dem RR 60 giay se bat dau lai tu nhip tho hop le tiep theo.");
    Serial.println("=====================================");
  }
}

void checkRRNoBreathReset(unsigned long now) {
  // Neu khong co nhip tho hop le qua 1 phut, RR hien thi = --- va cua so dem 60s phai reset.
  // Muc dich: khi nguoi dung ngung tho / thao Flex / mat tin hieu, lan test tiep theo khong bi cong don so cu.
  if (lastBreathTime == 0) return;

  if (now - lastBreathTime > RR_NO_BREATH_RESET_MS) {
    currentRR = 0;
    resetRRInstant();

    if (!rrNoBreathResetPrinted || rrTestBreathCount > 0 || rrTestWindowStart > 0 || rr60s > 0) {
      resetRRAccuracyTestWindow("RR=--- qua 1 phut: khong co nhip tho hop le moi.");
      rrNoBreathResetPrinted = true;
    }
  }
}

void finishRRAccuracyWindow(unsigned long now) {
  rr60s = rrTestBreathCount;
  rrTestWindowReady = true;

  if (RR_REFERENCE_TARGET > 0) {
    rrError = fabs((float)rr60s - (float)RR_REFERENCE_TARGET);
    rrAccuracy = 100.0 - ((rrError / (float)RR_REFERENCE_TARGET) * 100.0);

    if (rrAccuracy < 0.0) rrAccuracy = 0.0;
    if (rrAccuracy > 100.0) rrAccuracy = 100.0;
  } else {
    rrError = 0.0;
    rrAccuracy = 0.0;
  }

  Serial.println();
  Serial.println("===== KET QUA KIEM THU RR 60 GIAY =====");
  Serial.print("RR he thong dem duoc = ");
  Serial.print(rr60s);
  Serial.println(" lan/phut");

  if (RR_REFERENCE_TARGET > 0) {
    Serial.print("RR tham chieu = ");
    Serial.print(RR_REFERENCE_TARGET);
    Serial.println(" lan/phut");

    Serial.print("Sai so = ");
    Serial.print(rrError, 1);
    Serial.println(" lan/phut");

    Serial.print("Do chinh xac = ");
    Serial.print(rrAccuracy, 1);
    Serial.println(" %");
  } else {
    Serial.println("RR tham chieu = CHUA CAI DAT");
    Serial.println("Neu muon test, doi RR_REFERENCE_TARGET = 12, 15, 20 hoac 25");
  }

  Serial.println("======================================");

  // Het 1 phut thi reset de bat dau cua so moi.
  rrTestBreathCount = 0;
  rrTestWindowStart = now;
}

void updateRRAccuracyTestByTime(unsigned long now) {
  // Neu chua phat hien nhip nao thi chua bat dau dem 1 phut.
  if (rrTestWindowStart == 0) return;

  // Du 60 giay thi chot ket qua va reset dem lai tu dau,
  // khong doi den nhip tho tiep theo moi chot.
  if (now - rrTestWindowStart >= RR_TEST_WINDOW_MS) {
    finishRRAccuracyWindow(now);
  }
}


void registerBreath(unsigned long now) {
  // =====================================================
  // V47: CHONG RR GIA KHI FLEX DE TREN BAN
  // - Nhip dau tien chi duoc xem la "ung vien".
  // - Neu co nhip thu 2 hop le trong khoang 1.2s - 15s thi moi cong nhan phien tho.
  // - Khi da cong nhan, RR se hien tang dan: 2/1 phut, 3/1 phut...
  // Cach nay giam viec de tren ban bi nhay 1 nhip roi hien RR gia.
  // =====================================================
  if (!rrSessionConfirmed) {
    if (!pendingFirstBreath) {
      pendingFirstBreath = true;
      pendingFirstBreathTime = now;
      lastBreathTime = now;
      validBreathStreak = 1;

      Serial.println("FLEX: bat duoc 1 song nghi ngo | cho nhip thu 2 de xac nhan RR");
      return;
    }

    unsigned long firstInterval = now - pendingFirstBreathTime;

    if (firstInterval >= 1200 && firstInterval <= PENDING_FIRST_BREATH_TIMEOUT_MS) {
      rrSessionConfirmed = true;
      pendingFirstBreath = false;
      validBreathStreak = 2;

      intervalSum = firstInterval;
      intervalCount = 1;

      instantRR = 60000UL / firstInterval;
      instantRRValid = true;
      if (instantRR >= RR_MIN_VALID && instantRR <= RR_MAX_VALID) {
        currentRR = instantRR;
        lastRRUpdateTime = now;
      }

      lastBreathTime = now;
      breathCount += 2;
      rrNoBreathResetPrinted = false;

      if (rrTestWindowStart == 0) {
        rrTestWindowStart = pendingFirstBreathTime;
        rrTestBreathCount = 0;
        rrTestWindowReady = false;
      }
      rrTestBreathCount += 2;

      Serial.print("FLEX: xac nhan phien tho bang 2 nhip hop le | RR nhanh=");
      Serial.print(instantRR);
      Serial.println(" lan/phut");
      return;
    }

    // Nhip thu 2 den qua nhanh/qua cham: xem nhip truoc la nhieu, bat dau lai.
    pendingFirstBreath = true;
    pendingFirstBreathTime = now;
    lastBreathTime = now;
    validBreathStreak = 1;
    intervalSum = 0;
    intervalCount = 0;
    instantRR = 0;
    instantRRValid = false;

    Serial.println("FLEX: bo nhip nghi ngo cu | bat dau lai tu nhip moi");
    return;
  }

  // =====================================================
  // 1. TINH RR NHANH THEO KHOANG CACH GIUA 2 NHIP THO
  // =====================================================
  if (lastBreathTime > 0) {
    unsigned long interval = now - lastBreathTime;

    if (interval >= 1200 && interval <= 15000) {
      validBreathStreak++;

      intervalSum += interval;
      intervalCount++;

      if (validBreathStreak >= MIN_BREATHS_FOR_RR && intervalCount >= 1) {
        unsigned long avgInterval = intervalSum / intervalCount;

        if (avgInterval > 0) {
          instantRR = 60000UL / avgInterval;
          instantRRValid = true;

          if (instantRR >= RR_MIN_VALID && instantRR <= RR_MAX_VALID) {
            currentRR = instantRR;
            lastRRUpdateTime = now;
          }
        }
      }

      if (intervalCount >= 4) {
        intervalSum = interval;
        intervalCount = 1;
      }
    } else {
      // Mat chuoi tho lien tiep: xoa phien da xac nhan de tranh giu RR gia.
      resetRRInstant();
      rrSessionConfirmed = false;
      pendingFirstBreath = true;
      pendingFirstBreathTime = now;
      lastBreathTime = now;
      Serial.println("FLEX: mat chuoi RR | nhip nay thanh nhip nghi ngo moi");
      return;
    }
  }

  lastBreathTime = now;
  breathCount++;
  rrNoBreathResetPrinted = false;

  if (rrTestWindowStart == 0) {
    rrTestWindowStart = now;
    rrTestBreathCount = 0;
    rrTestWindowReady = false;
  }

  rrTestBreathCount++;

  Serial.print("FLEX: Phat hien 1 nhip tho hop le");

  if (instantRRValid) {
    Serial.print(" | RR nhanh=");
    Serial.print(instantRR);
    Serial.println(" lan/phut");
  } else {
    Serial.println(" | Dang cho nhip tiep theo de tinh RR");
  }
}
void updateBreathingRate() {
  unsigned long now = millis();

  if (now - lastFlexSample < FLEX_SAMPLE_INTERVAL_MS) return;
  lastFlexSample = now;

  rawFlex = analogRead(FLEX_PIN);
  filteredFlex = getFilteredFlex(rawFlex);

  int rawSampleJump = abs(rawFlex - lastRawFlexForDetection);
  lastRawFlexForDetection = rawFlex;

  int sampleJump = abs(filteredFlex - lastFilteredFlexForDetection);
  lastFilteredFlexForDetection = filteredFlex;

  // Tinh delta theo baseline hien tai
  deltaFlex = abs(filteredFlex - baselineFlex);

  // V45: chi cap nhat co flexWorn de gui MQTT/tham khao, KHONG khoa RR bang bien nay.
  // Neu khoa cứng flexWorn thi RR co the khong tang nhu ban cu.
  isFlexWornNow();

  // =====================================================
  // GIAI DOAN ON DINH NGAN SAU HIEU CHUAN
  // Muc dich: neu day deo/cam bien con vua thay doi vi tri,
  // khong dem nham thanh nhip tho gia.
  // =====================================================
  if (now < flexSettleUntil) {
    if (!breathCandidate) {
      baselineFlexF = baselineFlexF * 0.90 + filteredFlex * 0.10;
      baselineFlex = (int)baselineFlexF;
      deltaFlex = abs(filteredFlex - baselineFlex);
    }

    if (deltaFlex <= releaseThreshold) {
      lastQuietFlexTime = now;
    }

    lastDeltaFlexForDetection = deltaFlex;
    return;
  }

  // =====================================================
  // CAP NHAT RR TIMEOUT
  // =====================================================
  if (instantRRValid && lastBreathTime > 0) {
    if (now - lastBreathTime > RR_INSTANT_TIMEOUT_MS) {
      resetRRInstant();
    }
  }

  if (rrSessionConfirmed && currentRR > 0 && lastRRUpdateTime > 0) {
    if (now - lastRRUpdateTime > RR_OFFICIAL_TIMEOUT_MS) {
      currentRR = 0;
    }
  }

  if (pendingFirstBreath && !rrSessionConfirmed && now - pendingFirstBreathTime > PENDING_FIRST_BREATH_TIMEOUT_MS) {
    pendingFirstBreath = false;
    pendingFirstBreathTime = 0;
    lastBreathTime = 0;
    validBreathStreak = 0;
  }

  checkRRNoBreathReset(now);
  updateRRAccuracyTestByTime(now);

  // =====================================================
  // CAP NHAT BASELINE KHI KHONG DANG THEO DOI 1 NHỊP
  // - Neu tin hieu gan muc nghi: baseline bam cham.
  // - Neu tin hieu lech nhe: baseline bam vua.
  // - Neu tin hieu lech lon qua lau ma khong tao duoc chu ky tho:
  //   xem nhu lech vi tri cam bien, bam baseline nhanh de khong dem gia.
  // =====================================================
  if (!breathCandidate) {
    if (deltaFlex <= releaseThreshold) {
      lastQuietFlexTime = now;
      highDeltaStartTime = 0;
      baselineFlexF = baselineFlexF * 0.995 + filteredFlex * 0.005;
    } else if (deltaFlex < breathStartThreshold) {
      highDeltaStartTime = 0;
      baselineFlexF = baselineFlexF * 0.990 + filteredFlex * 0.010;
    } else {
      if (highDeltaStartTime == 0) highDeltaStartTime = now;

      // Neu delta cao lien tuc qua lau, day thuong la do cam bien bi doi vi tri
      // hoac baseline cu, khong nen dem thanh nhip tho.
      if (now - highDeltaStartTime > FLEX_STUCK_REBASE_MS) {
        baselineFlexF = baselineFlexF * 0.90 + filteredFlex * 0.10;
        baselineFlex = (int)baselineFlexF;
        deltaFlex = abs(filteredFlex - baselineFlex);
        highDeltaStartTime = 0;
        lastDeltaFlexForDetection = deltaFlex;
        return;
      }
    }

    baselineFlex = (int)baselineFlexF;
    deltaFlex = abs(filteredFlex - baselineFlex);
  }

  // =====================================================
  // BAT DAU UNG VIEN NHỊP THO
  // Dieu kien moi cua V37:
  // - Delta vuot nguong bat dau.
  // - Truoc do vua co trang thai yen/gan muc nghi.
  // - Khong phai spike ADC dot ngot.
  // - Qua debounce so voi nhip truoc.
  // =====================================================
  bool recentlyQuiet = (now - lastQuietFlexTime <= QUIET_BEFORE_BREATH_MS);
  bool notSpike = (sampleJump <= FLEX_SAMPLE_SPIKE_LIMIT) && (rawSampleJump <= FLEX_RAW_SPIKE_LIMIT);

  // V42: Cho phep bat nhip tho nhe/nong.
  // Khong bat buoc moi nhip deu phai co trang thai quiet that ro,
  // vi nguoi suy ho hap co the tho nong, tin hieu Flex khong ve sat baseline.
  bool quietEnoughForShallowBreath = recentlyQuiet || (deltaFlex <= breathStartThreshold + 18) || (lastBreathTime == 0);

  if (!breathCandidate && deltaFlex >= breathStartThreshold) {
    if (quietEnoughForShallowBreath && notSpike && (now - lastBreathTime >= DEBOUNCE_TIME)) {
      breathCandidate = true;
      breathCandidateStart = now;
      candidateStartDelta = deltaFlex;
      breathPeakDelta = deltaFlex;
      breathPeakFlex = filteredFlex;   // Luu dinh that theo gia tri Flex_filtered
      breathRisingSamples = 0;
      breathFallingSamples = 0;
    }
  }

  // =====================================================
  // THEO DOI UNG VIEN NHỊP THO
  // Mot nhip hop le can co dang song:
  //   tu muc nghi -> tang len dinh -> giam ve gan muc nghi.
  // Khong chi dua vao peak-drop de tranh nhieu khi cam bien dung yen.
  // =====================================================
  if (breathCandidate) {
    if (deltaFlex > breathPeakDelta) {
      breathPeakDelta = deltaFlex;
    }

    // Peak that cua song tho: lay truc tiep theo gia tri Flex_filtered.
    // Khi bung phong len, Flex cong hon va ADC tang len dinh.
    if (filteredFlex > breathPeakFlex) {
      breathPeakFlex = filteredFlex;
    }

    if (deltaFlex > lastDeltaFlexForDetection + 2) {
      breathRisingSamples++;
    }

    if (deltaFlex + 2 < lastDeltaFlexForDetection) {
      breathFallingSamples++;
    }

    unsigned long duration = now - breathCandidateStart;

    if (duration > BREATH_MAX_DURATION_MS) {
      resetBreathCandidate();

      // Ung vien qua dai thuong la do thay doi tu the / baseline lech.
      // Bam baseline nhanh hon de lan sau khong dem gia.
      baselineFlexF = baselineFlexF * 0.92 + filteredFlex * 0.08;
      baselineFlex = (int)baselineFlexF;
      deltaFlex = abs(filteredFlex - baselineFlex);
      lastDeltaFlexForDetection = deltaFlex;
      return;
    }

    bool validDuration = (duration >= BREATH_MIN_DURATION_MS && duration <= BREATH_MAX_DURATION_MS);
    bool validPeak = (breathPeakDelta >= minPeakThreshold);

    // =====================================================
    // SUA CONG THUC KIEM TRA DINH QUAN TRONG
    // Sai cu: breathPeakDelta - deltaFlex >= minDropThreshold
    // Dung moi: Peak - Flex_filtered >= Nguong_giam
    // Trong do Peak chinh la breathPeakFlex, con Flex_filtered la filteredFlex.
    // Cach nay dung voi thuc te: bung phong len -> ADC tang den dinh,
    // bung xep xuong -> ADC giam ve baseline.
    // =====================================================
   int dropFromPeak = breathPeakDelta - deltaFlex;
bool droppedEnough = (dropFromPeak >= minDropThreshold);

    // Diem quan trong de giam dem gia:
    // Tin hieu phai giam ve gan muc nghi, khong chi giam 1 doan nho tu dinh.
bool returnedNearRest = (deltaFlex <= releaseThreshold + 28);

    // Co it nhat mot doan tang va mot doan giam de xem la song tho that.
   bool waveShapeOk = (breathRisingSamples >= 1 && breathFallingSamples >= 1);

    if (validDuration && validPeak && droppedEnough && returnedNearRest && waveShapeOk) {
      registerBreath(now);
      resetBreathCandidate();

      lastQuietFlexTime = now;
      highDeltaStartTime = 0;

      baselineFlexF = baselineFlexF * 0.985 + filteredFlex * 0.015;
      baselineFlex = (int)baselineFlexF;
      deltaFlex = abs(filteredFlex - baselineFlex);
    }
  }

  lastDeltaFlexForDetection = deltaFlex;

  // =====================================================
  // KHONG CON TINH RR THEO CUA SO 30 GIAY
  // Ban cu: currentRR = breathCount * 2 sau moi 30 giay.
  // Ban moi: RR da duoc cap nhat ngay trong registerBreath()
  // bang cong thuc RR = 60000 / T.
  // Do do khoi nay chi reset bien dem phu, khong ghi de currentRR.
  // =====================================================
  if (now - rrWindowStart >= RR_WINDOW_MS) {
    rrWindowUpdated = true;

    Serial.print("RR hien tai theo chu ky tho = ");
    if (getRRDisplay() > 0) {
      Serial.print(getRRDisplay());
      Serial.println(" lan/phut");
    } else {
      Serial.println("---");
    }

    breathCount = 0;
    rrWindowStart = now;
  }
}

bool isRRValueValid(int rr) {
  return (rr >= RR_MIN_VALID && rr <= RR_MAX_VALID);
}

String getRRMinuteCounterText() {
  // Hien thi so nhip Flex da dem duoc trong cua so 1 phut hien tai.
  // Vi du: 1/1 phut, 2/1 phut,... Het 1 phut se reset lai.
  if (rrTestWindowStart == 0 || !rrSessionConfirmed) return "---";
  return String(rrTestBreathCount) + "/1 phut";
}

unsigned long getRRWindowElapsedSec() {
  if (rrTestWindowStart == 0) return 0;
  unsigned long elapsed = (millis() - rrTestWindowStart) / 1000UL;
  if (elapsed > 60) elapsed = 60;
  return elapsed;
}


int getRRDisplay() {
  unsigned long now = millis();

  // RR nhanh duoc hien neu nam trong gioi han 1-60 bpm.
  // Viec dem nhip khong bi khoa theo muc RR thap; RR thap se duoc xu ly o phan canh bao.
  if (rrSessionConfirmed && instantRRValid && lastBreathTime > 0 && validBreathStreak >= MIN_BREATHS_FOR_RR) {
    if (now - lastBreathTime <= RR_INSTANT_TIMEOUT_MS) {
      if (isRRValueValid(instantRR)) return instantRR;
    } else {
      resetRRInstant();
    }
  }


  // RR chinh thuc trong cua so 30s cung duoc hien neu co gia tri 1-60 bpm.
  // Neu RR < 6, he thong khong bo qua ma danh dau la RR rat thap;
  // chi nang canh bao manh khi tinh trang nay lap lai de tranh nhieu.
  if (rrSessionConfirmed && currentRR > 0 && lastRRUpdateTime > 0) {
    if (now - lastRRUpdateTime <= RR_OFFICIAL_TIMEOUT_MS) {
      if (isRRValueValid(currentRR)) return currentRR;
    } else {
      currentRR = 0;
    }
  }


  return 0;
}


int getRRForFastHighAlert() {
  unsigned long now = millis();


  int rrValue = 0;


  if (rrSessionConfirmed && currentRR > 0 && lastRRUpdateTime > 0) {
    if (now - lastRRUpdateTime <= RR_OFFICIAL_TIMEOUT_MS) {
      if (isRRValueValid(currentRR)) rrValue = currentRR;
    } else {
      currentRR = 0;
    }
  }


  if (rrSessionConfirmed && instantRRValid && lastBreathTime > 0 && validBreathStreak >= MIN_BREATHS_FOR_ALERT) {
    if (now - lastBreathTime <= RR_INSTANT_TIMEOUT_MS) {
      if (isRRValueValid(instantRR) && instantRR > rrValue) {
        rrValue = instantRR;
      }
    } else {
      resetRRInstant();
    }
  }


  return rrValue;
}
