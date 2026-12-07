#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <Wire.h>
#include <time.h>
#include <Update.h>
#include <ArduinoJson.h>
#include <LittleFS.h>

#include "config.h"
#include "buzzer.h"
#include "display.h"
#include "stats.h"
#include "logger.h"
#include "web.h"

WebServer server(WEB_SERVER_PORT);
DNSServer dnsServer;
Preferences preferences;
ThermostatStats stats;

float currentTemp = 22.5;
float currentHum = 55.0;
float autoTarget = DEFAULT_AUTO_TARGET;
float hysteresis = DEFAULT_HYSTERESIS;
float dayTemp = DEFAULT_DAY_TEMP;
float nightTemp = DEFAULT_NIGHT_TEMP;
String dayStart = DEFAULT_DAY_START;
String nightStart = DEFAULT_NIGHT_START;
String currentMode = DEFAULT_MODE;
bool manualRelay = false;
bool relayState = false;
bool sensorFault = false;
uint8_t sensorReadFailures = 0;
unsigned long nextSensorAlarmAt = 0;
String adminPassword = DEFAULT_PASSWORD;
unsigned long lastWiFiCheck = 0;
unsigned long lastSensorRead = 0;
unsigned long buttonPressStart = 0;
bool apModeActive = false;
bool authenticated = false;
unsigned long lastMemCheck = 0;
bool buzzerEnabled = true;
bool filesystemReady = false;

// ============================================
// ДАТЧИК SHTC3
// ============================================
uint8_t shtc3Crc8(const uint8_t* data, size_t length) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < length; i++) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; bit++) {
            crc = (crc & 0x80) ? (crc << 1) ^ 0x31 : crc << 1;
        }
    }
    return crc;
}

bool readSHTC3(float &temp, float &hum) {
    Wire.beginTransmission(SHTC3_ADDR);
    Wire.write(0x35); Wire.write(0x17);
    if (Wire.endTransmission() != 0) {
        LOG_ERROR("SHTC3 wakeup failed");
        return false;
    }
    delay(1);
    
    Wire.beginTransmission(SHTC3_ADDR);
    Wire.write(0x78); Wire.write(0x66);
    if (Wire.endTransmission() != 0) {
        LOG_ERROR("SHTC3 measure failed");
        return false;
    }
    delay(12);
    
    uint8_t measurement[6];
    if (Wire.requestFrom(SHTC3_ADDR, 6) == 6) {
        for (uint8_t i = 0; i < sizeof(measurement); i++) {
            measurement[i] = static_cast<uint8_t>(Wire.read());
        }

        Wire.beginTransmission(SHTC3_ADDR);
        Wire.write(0xB0); Wire.write(0x98);
        Wire.endTransmission();

        if (shtc3Crc8(measurement, 2) != measurement[2] ||
            shtc3Crc8(measurement + 3, 2) != measurement[5]) {
            return false;
        }

        uint16_t tempRaw = (static_cast<uint16_t>(measurement[0]) << 8) | measurement[1];
        uint16_t humRaw = (static_cast<uint16_t>(measurement[3]) << 8) | measurement[4];
        
        temp = -45.0 + 175.0 * (tempRaw / 65535.0) + TEMP_CALIBRATION;
        hum = constrain(100.0 * (humRaw / 65535.0) + HUM_CALIBRATION, 0.0, 100.0);
        return true;
    }
    LOG_ERROR("SHTC3 read failed");
    return false;
}

bool readSensors() {
    float t, h;
    if (readSHTC3(t, h)) {
        currentTemp = t;
        currentHum = h;
        sensorReadFailures = 0;
        if (sensorFault) {
            sensorFault = false;
            nextSensorAlarmAt = 0;
            LOG_INFO("SHTC3 sensor recovered");
        }
        return true;
    } else {
        if (sensorReadFailures < SENSOR_FAILURE_THRESHOLD) sensorReadFailures++;
        if (!sensorFault && sensorReadFailures >= SENSOR_FAILURE_THRESHOLD) {
            sensorFault = true;
            nextSensorAlarmAt = 0;
            LOG_ERROR("SHTC3 fault after %u failures", static_cast<unsigned int>(sensorReadFailures));
        }
        Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
        Wire.setClock(100000);
        return false;
    }
}

// ============================================
// НАСТРОЙКИ И ПАМЯТЬ
// ============================================
void loadSettings() {
    preferences.begin("thermostat", false);
    currentMode = preferences.getString("mode", DEFAULT_MODE);
    autoTarget = constrain(preferences.getFloat("autoTarget", DEFAULT_AUTO_TARGET), MIN_TEMP, MAX_TEMP);
    hysteresis = constrain(preferences.getFloat("hysteresis", DEFAULT_HYSTERESIS), MIN_HYSTERESIS, MAX_HYSTERESIS);
    dayTemp = constrain(preferences.getFloat("dayTemp", DEFAULT_DAY_TEMP), MIN_TEMP, MAX_TEMP);
    nightTemp = constrain(preferences.getFloat("nightTemp", DEFAULT_NIGHT_TEMP), MIN_TEMP, MAX_TEMP);
    dayStart = preferences.getString("dayStart", DEFAULT_DAY_START);
    nightStart = preferences.getString("nightStart", DEFAULT_NIGHT_START);
    manualRelay = preferences.getBool("manualRelay", false);
    adminPassword = preferences.getString("admin_password", DEFAULT_PASSWORD);
    buzzerEnabled = preferences.getBool("buzzerEnabled", true);
    preferences.end();
}

void saveAllSettings() {
    preferences.begin("thermostat", false);
    preferences.putString("mode", currentMode);
    preferences.putFloat("autoTarget", autoTarget);
    preferences.putFloat("hysteresis", hysteresis);
    preferences.putFloat("dayTemp", dayTemp);
    preferences.putFloat("nightTemp", nightTemp);
    preferences.putString("dayStart", dayStart);
    preferences.putString("nightStart", nightStart);
    preferences.putBool("manualRelay", manualRelay);
    preferences.putString("admin_password", adminPassword);
    preferences.putBool("buzzerEnabled", buzzerEnabled);
    preferences.end();
}

void factoryReset() {
    LOG_WARN("Factory reset initiated");
    preferences.begin("thermostat", false); preferences.clear(); preferences.end();
    preferences.begin("wifi", false); preferences.clear(); preferences.end();
    ThermoSmartLogger::clear();
    delay(500);
    ESP.restart();
}

void checkBootButton() {
    if (digitalRead(BOOT_BUTTON_PIN) == LOW) {
        if (buttonPressStart == 0) {
            buttonPressStart = millis();
        } else if (millis() - buttonPressStart > RESET_HOLD_TIME) {
            LOG_WARN("Factory reset via BOOT button");
            factoryReset();
        }
    } else {
        if (buttonPressStart > 0 && millis() - buttonPressStart > 100) {
            if (buzzerEnabled) buzzerClick();
        }
        buttonPressStart = 0;
    }
}

void checkWiFi() {
    if (apModeActive) return;
    if (WiFi.status() != WL_CONNECTED) {
        if (millis() - lastWiFiCheck > 10000) {
            lastWiFiCheck = millis();
            LOG_WARN("WiFi disconnected, reconnecting...");
            WiFi.reconnect();
            if (WiFi.status() != WL_CONNECTED) {
                LOG_WARN("Switching to fallback AP mode");
                apModeActive = true;
                authenticated = false;
                WiFi.mode(WIFI_AP_STA);
                WiFi.softAP(AP_SSID, AP_PASSWORD);
                dnsServer.start(53, "*", WiFi.softAPIP());
            }
        }
    }
}

bool connectToWiFi() {
    preferences.begin("wifi", false);
    String ssid = preferences.getString("ssid", "");
    String password = preferences.getString("password", "");
    preferences.end();
    
    if (ssid.length() == 0) return false;
    
    WiFi.mode(WIFI_STA);
    WiFi.begin(ssid.c_str(), password.c_str());
    
    int attempts = 0;
    while (WiFi.status() != WL_CONNECTED && attempts < 40) {
        delay(500);
        attempts++;
    }
    return (WiFi.status() == WL_CONNECTED);
}

bool syncNTP() {
    configTime(5 * 3600, 0, "pool.ntp.org", "time.nist.gov");
    time_t now = time(nullptr);
    int attempts = 0;
    while (now < 100000 && attempts < 20) {
        delay(500);
        now = time(nullptr);
        attempts++;
    }
    return (now >= 100000);
}

bool initLittleFS() {
    if (!LittleFS.begin(true)) {
        Serial.println("ERROR: LittleFS mount failed");
        return false;
    }
    return true;
}

String getCurrentPeriod() {
    time_t now = time(nullptr);
    if (now < 100000) return "day";
    struct tm* timeinfo = localtime(&now);
    char currentTime[6];
    sprintf(currentTime, "%02d:%02d", timeinfo->tm_hour, timeinfo->tm_min);
    if (strcmp(currentTime, nightStart.c_str()) >= 0 || strcmp(currentTime, dayStart.c_str()) < 0) {
        return "night";
    }
    return "day";
}

float getCurrentTarget() {
    if (currentMode == "manual") return manualRelay ? MAX_TEMP : MIN_TEMP;
    if (currentMode == "auto") return autoTarget;
    return getCurrentPeriod() == "night" ? nightTemp : dayTemp;
}

void updateThermostatLogic() {
    float target = getCurrentTarget();
    bool newRelayState = relayState;
    
    if (sensorFault && currentMode != "manual") {
        newRelayState = false;
    } else if (currentMode == "manual") {
        newRelayState = manualRelay;
    } else {
        if (!relayState && currentTemp <= target - hysteresis) {
            newRelayState = true;
        } else if (relayState && currentTemp >= target) {
            newRelayState = false;
        }
    }
    
    if (newRelayState != relayState) {
        if (newRelayState) {
            if (buzzerEnabled) buzzerLongBeep();
            neopixelWrite(RGB_LED_PIN, 40, 10, 0);
            LOG_RELAY(true, currentTemp, currentHum, target);
        } else {
            if (buzzerEnabled) buzzerDoubleLongBeep();
            neopixelWrite(RGB_LED_PIN, 0, 0, 0);
            LOG_RELAY(false, currentTemp, currentHum, target);
        }
        relayState = newRelayState;
        digitalWrite(RELAY_PIN, relayState ? RELAY_ON : RELAY_OFF);
    }
}

void updateSensorFaultAlarm() {
    if (!sensorFault) { nextSensorAlarmAt = 0; return; }
    unsigned long now = millis();
    if (nextSensorAlarmAt == 0 || static_cast<long>(now - nextSensorAlarmAt) >= 0) {
        if (buzzerEnabled) buzzerDoubleLongBeep();
        nextSensorAlarmAt = now + SENSOR_ALARM_INTERVAL;
    }
}

void checkMemory() {
    if (millis() - lastMemCheck > MEMORY_CHECK_INTERVAL) {
        if (ESP.getFreeHeap() < CRITICAL_MEMORY_THRESHOLD) {
            LOG_ERROR("Low memory, restarting...");
            ESP.restart();
        }
        lastMemCheck = millis();
    }
}

void setup() {
    Serial.begin(115200);
    
    pinMode(RELAY_PIN, OUTPUT);
    digitalWrite(RELAY_PIN, RELAY_OFF);
    relayState = false;
    
    pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);
    neopixelWrite(RGB_LED_PIN, 0, 0, 0);
    
    displayInit();
    
    Wire.begin(I2C_SDA_PIN, I2C_SCL_PIN);
    Wire.setClock(100000);
    
    filesystemReady = initLittleFS();
    ThermoSmartLogger::begin(filesystemReady);
    stats.begin(filesystemReady);
    buzzerInit(BUZZER_PIN);
    
    loadSettings();
    if (buzzerEnabled) buzzerDoubleClick();
    
    if (connectToWiFi()) {
        initWebServer();
        syncNTP();
    } else {
        setupAPMode();
    }
    
    delay(300);
    readSensors();
    displayUpdate(currentTemp, currentHum, getCurrentTarget(), relayState, sensorFault, currentMode, apModeActive);
}

void loop() {
    checkBootButton();
    checkMemory();
    checkWiFi();
    
    if (apModeActive) {
        dnsServer.processNextRequest();
    }
    server.handleClient();
    
    if (millis() - lastSensorRead > SENSOR_READ_INTERVAL) {
        lastSensorRead = millis();
        if (readSensors()) {
            stats.update(currentTemp, currentHum);
        }
        updateThermostatLogic();
        displayUpdate(currentTemp, currentHum, getCurrentTarget(), relayState, sensorFault, currentMode, apModeActive);
    }
    
    static unsigned long lastFlush = 0;
    if (millis() - lastFlush > 60000) {
        ThermoSmartLogger::flush();
        lastFlush = millis();
    }
    
    buzzerUpdate();
    updateSensorFaultAlarm();
    delay(10);
}