#ifndef THERMOSTAT_STATS_H
#define THERMOSTAT_STATS_H

#include <Arduino.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include "logger.h"

#define STATS_INTERVAL_MS 3600000
#define STATS_RETRY_INTERVAL_MS 60000
#define MAX_RECORDS 720
#define STATS_FILE "/stats.json"
#define STATS_TEMP_FILE "/stats.tmp"
#define STATS_BACKUP_FILE "/stats.bak"

class ThermostatStats {
private:
    unsigned long lastSaveTime;
    unsigned long lastAttemptTime;
    bool statsEnabled;
    bool hasSavedThisBoot;
    bool hasAttemptedThisBoot;
    bool timeWarningLogged;

    bool recoverFiles() {
        if (!LittleFS.exists(STATS_FILE) && LittleFS.exists(STATS_BACKUP_FILE)) {
            if (!LittleFS.rename(STATS_BACKUP_FILE, STATS_FILE)) {
                LOG_ERROR("Statistics: cannot restore backup file");
                return false;
            }
        }
        if (LittleFS.exists(STATS_TEMP_FILE) && !LittleFS.remove(STATS_TEMP_FILE)) {
            LOG_ERROR("Statistics: cannot remove incomplete temporary file");
            return false;
        }
        if (LittleFS.exists(STATS_FILE) && LittleFS.exists(STATS_BACKUP_FILE)) {
            LittleFS.remove(STATS_BACKUP_FILE);
        }
        return true;
    }

    bool writeStatsDocument(DynamicJsonDocument& doc) {
        File tempFile = LittleFS.open(STATS_TEMP_FILE, "w");
        if (!tempFile) {
            LOG_ERROR("Statistics: cannot open temporary file for writing");
            return false;
        }
        size_t expectedSize = measureJson(doc);
        size_t written = serializeJson(doc, tempFile);
        tempFile.close();
        if (written == 0 || written != expectedSize) {
            LOG_ERROR("Statistics: incomplete write");
            return false;
        }

        File verifyFile = LittleFS.open(STATS_TEMP_FILE, "r");
        if (!verifyFile) return false;
        size_t actualSize = verifyFile.size();
        verifyFile.close();
        if (actualSize != expectedSize) return false;

        if (LittleFS.exists(STATS_BACKUP_FILE) && !LittleFS.remove(STATS_BACKUP_FILE)) {
            return false;
        }
        bool hadCurrent = LittleFS.exists(STATS_FILE);
        if (hadCurrent && !LittleFS.rename(STATS_FILE, STATS_BACKUP_FILE)) {
            return false;
        }
        if (!LittleFS.rename(STATS_TEMP_FILE, STATS_FILE)) {
            if (hadCurrent) LittleFS.rename(STATS_BACKUP_FILE, STATS_FILE);
            return false;
        }
        if (hadCurrent && LittleFS.exists(STATS_BACKUP_FILE)) {
            LittleFS.remove(STATS_BACKUP_FILE);
        }
        return true;
    }
    
public:
    ThermostatStats()
        : lastSaveTime(0), lastAttemptTime(0), statsEnabled(true), hasSavedThisBoot(false),
          hasAttemptedThisBoot(false), timeWarningLogged(false) {}
    
    void begin(bool storageAvailable = true) {
        statsEnabled = storageAvailable;
        if (statsEnabled) {
            statsEnabled = recoverFiles();
            LOG_INFO("Statistics storage %s", statsEnabled ? "ready" : "unavailable");
        } else {
            LOG_ERROR("Statistics storage disabled");
        }
    }
    
    void enable() { statsEnabled = true; }
    void disable() { statsEnabled = false; }
    
    void update(float temperature, float humidity) {
        if (!statsEnabled) return;

        time_t timestamp = time(nullptr);
        if (timestamp < 100000) {
            if (!timeWarningLogged) {
                LOG_WARN("Statistics waiting for valid system time");
                timeWarningLogged = true;
            }
            return;
        }
        timeWarningLogged = false;

        unsigned long now = millis();
        if (hasSavedThisBoot && now - lastSaveTime < STATS_INTERVAL_MS) return;
        if (hasAttemptedThisBoot && now - lastAttemptTime < STATS_RETRY_INTERVAL_MS) return;

        lastAttemptTime = now;
        hasAttemptedThisBoot = true;
        if (saveRecord(temperature, humidity)) {
            lastSaveTime = now;
            hasSavedThisBoot = true;
        }
    }
    
    bool saveRecord(float temperature, float humidity) {
        if (!statsEnabled) return false;
        time_t now = time(nullptr);
        if (now < 100000) return false;
        
        float tempNorm = roundf(temperature * 10) / 10.0;
        int humNorm = round(humidity);
        
        DynamicJsonDocument doc(65536);
        JsonArray records;
        
        if (LittleFS.exists(STATS_FILE)) {
            File file = LittleFS.open(STATS_FILE, "r");
            if (!file) return false;
            DeserializationError error = deserializeJson(doc, file);
            file.close();
            if (error) return false;
        }
        
        records = doc.as<JsonArray>();
        if (records.isNull()) {
            if (!doc.isNull()) return false;
            records = doc.to<JsonArray>();
        }

        if (records.size() >= MAX_RECORDS) {
            records.remove(0);
        }
        
        JsonObject record = records.createNestedObject();
        if (record.isNull()) return false;
        record["t"] = (uint32_t)now;
        record["tmp"] = tempNorm;
        record["hum"] = humNorm;
        if (!writeStatsDocument(doc)) return false;
        LOG_INFO("Statistics sample saved: %.1f C, %d%%, records=%u",
                 tempNorm, humNorm, static_cast<unsigned int>(records.size()));
        return true;
    }
    
    bool getStats(int days, String& output) {
        if (!statsEnabled) return false;
        time_t now = time(nullptr);
        uint32_t windowSeconds = static_cast<uint32_t>(days) * 86400UL;
        uint32_t start = now > static_cast<time_t>(windowSeconds)
            ? static_cast<uint32_t>(now - windowSeconds)
            : 0;
        
        if (!LittleFS.exists(STATS_FILE)) {
            output = "{\"data\":[]}";
            return true;
        }

        File file = LittleFS.open(STATS_FILE, "r");
        if (!file) return false;
        size_t fileSize = file.size();
        DynamicJsonDocument doc(65536);
        DeserializationError error = deserializeJson(doc, file);
        file.close();
        if (error) return false;

        JsonArray records = doc.as<JsonArray>();
        if (records.isNull()) return false;

        output = "";
        output.reserve(fileSize + 16);
        output = "{\"data\":[";
        bool first = true;
        char point[80];
        for (JsonVariant v : records) {
            uint32_t timestamp = v["t"].as<uint32_t>();
            if (timestamp < start) continue;

            int length = snprintf(
                point, sizeof(point), "%s{\"t\":%lu,\"tmp\":%.1f,\"hum\":%d}",
                first ? "" : ",",
                static_cast<unsigned long>(timestamp),
                v["tmp"].as<float>(),
                v["hum"].as<int>());
            if (length < 0 || static_cast<size_t>(length) >= sizeof(point)) return false;
            output += point;
            first = false;
        }
        output += "]}";
        return true;
    }
    
    int getRecordCount() {
        if (!statsEnabled || !LittleFS.exists(STATS_FILE)) return 0;
        File file = LittleFS.open(STATS_FILE, "r");
        if (!file) return 0;
        DynamicJsonDocument doc(65536);
        DeserializationError error = deserializeJson(doc, file);
        file.close();
        if (error) return 0;
        return doc.as<JsonArray>().size();
    }
    
    size_t getFileSize() {
        if (!statsEnabled || !LittleFS.exists(STATS_FILE)) return 0;
        File file = LittleFS.open(STATS_FILE, "r");
        if (!file) return 0;
        size_t size = file.size();
        file.close();
        return size;
    }
    
    bool clearAll() {
        if (!statsEnabled) return false;
        if (LittleFS.exists(STATS_TEMP_FILE)) LittleFS.remove(STATS_TEMP_FILE);
        if (LittleFS.exists(STATS_BACKUP_FILE)) LittleFS.remove(STATS_BACKUP_FILE);
        if (LittleFS.exists(STATS_FILE) && !LittleFS.remove(STATS_FILE)) return false;
        lastSaveTime = 0;
        lastAttemptTime = 0;
        hasSavedThisBoot = false;
        hasAttemptedThisBoot = false;
        return true;
    }
};

#endif
