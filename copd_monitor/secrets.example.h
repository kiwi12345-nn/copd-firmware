// Copy this file to secrets.h (same folder) and fill in your own values.
// secrets.h is ignored by Git. Never commit real passwords or API keys.
#pragma once

const char* WIFI_SSID = "YOUR_WIFI_NAME";
const char* WIFI_PASSWORD = "YOUR_WIFI_PASSWORD";

// Only needed if you set ENABLE_THINGSPEAK to 1 in copd_monitor.ino
String THINGSPEAK_API_KEY = "YOUR_THINGSPEAK_WRITE_API_KEY";
