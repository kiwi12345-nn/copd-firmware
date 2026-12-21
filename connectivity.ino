// connectivity: WiFi, MQTT publishing and the optional ThingSpeak upload.
// Part of the copd_monitor sketch. The Arduino IDE joins all .ino files in this
// folder into one program, so globals and settings live in copd_monitor.ino.

// =====================================================
// WIFI
// =====================================================
void connectWiFi(bool forceConnect) {
  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    return;
  }


  unsigned long now = millis();


  if (!forceConnect && now - lastWiFiRetry < WIFI_RETRY_INTERVAL_MS) {
    wifiConnected = false;
    return;
  }


  lastWiFiRetry = now;


  Serial.print("Dang ket noi WiFi");


  WiFi.disconnect(false);
  delay(200);


  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  // Khi dang chay loop, khong cho WiFi reconnect chan chuong trinh 4-5 giay.
  // Chi setup ban dau moi duoc doi ket noi.
  if (!forceConnect) {
    wifiConnected = false;
    return;
  }

  int attempt = 0;


  while (WiFi.status() != WL_CONNECTED && attempt < 15) {
    delay(300);
    Serial.print(".");
    attempt++;
  }


  if (WiFi.status() == WL_CONNECTED) {
    wifiConnected = true;
    Serial.println(" OK");
  } else {
    wifiConnected = false;
    Serial.println(" FAIL");
  }
}


// =====================================================
// MQTT
// =====================================================
void connectMQTT() {
  if (WiFi.status() != WL_CONNECTED) {
    mqttConnected = false;
    return;
  }

  if (mqttClient.connected()) {
    mqttConnected = true;
    return;
  }

  unsigned long now = millis();
  if (now - lastMQTTRetry < MQTT_RETRY_INTERVAL_MS) {
    mqttConnected = false;
    return;
  }
  lastMQTTRetry = now;

  if (!mqttConfigured) {
    mqttClient.setServer(MQTT_SERVER, MQTT_PORT);
    mqttClient.setKeepAlive(30);
    mqttClient.setSocketTimeout(1);    // giam timeout de khong bi khung 5-6 giay
    mqttClient.setBufferSize(4096);    // du cho JSON rut gon, nhe hon 8192
    mqttConfigured = true;
  }

  String clientId = String(MQTT_CLIENT_ID) + "_" + String((uint32_t)ESP.getEfuseMac(), HEX);

  if (mqttClient.connect(clientId.c_str())) {
    mqttConnected = true;
    Serial.println("MQTT CONNECT: OK");
  } else {
    mqttConnected = false;
    Serial.print("MQTT CONNECT: FAIL, state=");
    Serial.println(mqttClient.state());
  }
}

void sendMQTTData() {
  unsigned long now = millis();


  if (now - lastMQTTSend < MQTT_UPDATE_INTERVAL_MS) return;


  lastMQTTSend = now;


  if (WiFi.status() != WL_CONNECTED) {
    wifiConnected = false;
    mqttConnected = false;
    connectWiFi(false);
    return;
  }


  wifiConnected = true;


  if (!mqttClient.connected()) {
    mqttConnected = false;
    connectMQTT();
  }


  if (!mqttClient.connected()) {
    mqttConnected = false;
    return;
  }


  mqttClient.loop();


  int rrDisplayNow = getRRDisplay();
  bool rrValidNow = isRRValueValid(rrDisplayNow);
  bool maxReadyNow = isMaxReady();
  bool spo2ValidNow = (maxReadyNow && currentSpO2 >= 50 && currentSpO2 <= 100);
  bool hrValidNow = (maxReadyNow && currentHR >= 30 && currentHR <= 240);

  // NTC co the van doc nhiet do moi truong khi khong deo.
  // De tranh giao dien hien sai khi khong deo cam bien, chi hien nhiet do khi he thong
  // dang co dau hieu dang deo it nhat 1 cam bien chinh: Flex co RR hop le hoac MAX co tay.
  bool tempRawValidNow = isTemperatureReady();
  bool tempDisplayNow = (tempRawValidNow && (rrValidNow || maxReadyNow));

  bool fullVitalsReadyNow = (rrValidNow && spo2ValidNow && hrValidNow && tempDisplayNow);
  bool deviceWornNow = (rrValidNow || maxReadyNow || tempDisplayNow);

  int readyValue = fullVitalsReadyNow ? 1 : 0;
  int alertValue = alertLevel;                    // CANH BAO HIEN TAI
  int predictValue = earlyPredictReady ? earlyWarningLevel : 0;


  String json = "{";
  json += "\"device\":\"COPD_01\",";
  json += "\"ready\":" + String(readyValue) + ",";
  json += "\"device_worn\":" + String(deviceWornNow ? 1 : 0) + ",";
  json += "\"rr\":" + String(rrValidNow ? rrDisplayNow : 0) + ",";
  json += "\"rr_text\":\"" + jsonEscape(getRRMinuteCounterText()) + "\",";
  json += "\"rr_count_60s\":" + String(rrTestBreathCount) + ",";
  json += "\"rr_window_elapsed_sec\":" + String(getRRWindowElapsedSec()) + ",";

  if (spo2ValidNow) json += "\"spo2\":" + String(currentSpO2) + ",";
  else json += "\"spo2\":null,";

  if (hrValidNow) json += "\"hr\":" + String(currentHR) + ",";
  else json += "\"hr\":null,";

  if (tempDisplayNow) json += "\"temp\":" + String(currentTemp, 1) + ",";
  else json += "\"temp\":null,";

  json += "\"alert_level\":" + String(alertLevel) + ",";
  json += "\"predict_ready\":" + String(earlyPredictReady ? 1 : 0) + ",";
  json += "\"predict_level\":" + String(predictValue) + ",";
  json += "\"predict_count\":" + String(earlyPredictionCount) + ",";
  json += "\"stable_left_sec\":" + String(earlyStableLeftSec) + ",";
  json += "\"valid_samples_120s\":" + String(earlyValidSamplesLast90) + ",";
  json += "\"rr_pred_5min\":" + String(rrPred5Min, 1) + ",";
  json += "\"spo2_pred_5min\":" + String(spo2Pred5Min, 1) + ",";
  json += "\"hr_pred_5min\":" + String(hrPred5Min, 1) + ",";
  json += "\"temp_pred_5min\":" + String(tempPred5Min, 1) + ",";
  json += "\"wifi\":" + String(WiFi.status() == WL_CONNECTED ? 1 : 0) + ",";
  json += "\"mqtt\":" + String(mqttClient.connected() ? 1 : 0);
  json += "}";

  bool sent = mqttClient.publish(MQTT_TOPIC, json.c_str());
  mqttConnected = sent;

  if (!sent) {
    Serial.print("MQTT PUBLISH: FAIL | len=");
    Serial.print(json.length());
    Serial.print(" | buffer=4096 | state=");
    Serial.println(mqttClient.state());
  }
}



// =====================================================
// THINGSPEAK
// =====================================================
void sendThingSpeakData() {
#if !ENABLE_THINGSPEAK
  return;
#endif

  unsigned long now = millis();


  if (now - lastThingSpeakSend < THINGSPEAK_UPDATE_INTERVAL_MS) return;


  lastThingSpeakSend = now;


  if (WiFi.status() != WL_CONNECTED) {
    wifiConnected = false;
    connectWiFi(false);
    return;
  }


  HTTPClient http;
  http.setTimeout(700);


  String url = String(THINGSPEAK_URL) +
               "?api_key=" + THINGSPEAK_API_KEY +
               "&field1=" + String(getRRDisplay()) +
               "&field2=" + String(isMaxReady() ? currentHR : 0) +
               "&field3=" + String(isMaxReady() ? currentSpO2 : 0) +
               "&field4=" + String(currentTemp, 1) +
               "&field5=" + String(deltaFlex) +
               "&field6=" + String(alertLevel) +
               "&field7=" + String(earlyPredictReady ? earlyWarningLevel : 0) +
               "&field8=" + String(spo2Pred5Min, 1);


  http.begin(url);
  http.GET();
  http.end();
}
