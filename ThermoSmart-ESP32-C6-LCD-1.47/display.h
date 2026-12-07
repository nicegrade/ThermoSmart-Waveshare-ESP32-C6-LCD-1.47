#ifndef THERMOSTAT_DISPLAY_H
#define THERMOSTAT_DISPLAY_H

#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7789.h>
#include <WiFi.h>
#include "config.h"

Adafruit_ST7789 tft = Adafruit_ST7789(&SPI, TFT_CS_PIN, TFT_DC_PIN, TFT_RST_PIN);

// Палитра RGB565
#define COL_BG          0x10A2
#define COL_CARD        0x2124
#define COL_TEXT        0xFFFF
#define COL_MUTED       0x9CD3
#define COL_HEAT        0xFD20
#define COL_COOL        0x5D9F
#define COL_OK          0x3666
#define COL_ERR         0xF986

static float prevTemp = -999.0;
static float prevHum = -999.0;
static float prevTarget = -999.0;
static bool prevRelay = false;
static bool prevFault = false;
static String prevMode = "";
static String prevNetInfo = "";
static bool forceRedraw = true;

void displayInit() {
    ledcAttach(TFT_BL_PIN, 5000, 8);
    ledcWrite(TFT_BL_PIN, constrain(TFT_BL_BRIGHTNESS, 10, 128));

    SPI.begin(TFT_SCLK_PIN, -1, TFT_MOSI_PIN, TFT_CS_PIN);
    
    tft.init(172, 320);
    tft.setRotation(TFT_ROTATION);
    tft.fillScreen(COL_BG);
    
    tft.setTextColor(COL_TEXT);
    tft.setTextSize(2);
    tft.setCursor(85, 75);
    tft.print("ThermoSmart");
    forceRedraw = true;
}

void displayUpdate(float temp, float hum, float target, bool relay, bool fault, const String& mode, bool apMode) {
    String netInfo;
    if (apMode) {
        netInfo = "AP: " + String(AP_SSID) + " (" + WiFi.softAPIP().toString() + ")";
    } else if (WiFi.status() == WL_CONNECTED) {
        netInfo = "IP: " + WiFi.localIP().toString();
    } else {
        netInfo = "Wi-Fi: no connection";
    }

    if (forceRedraw) {
        tft.fillScreen(COL_BG);
        tft.drawFastHLine(10, 26, 300, COL_CARD);
        tft.fillRoundRect(10, 34, 185, 104, 8, COL_CARD);
        tft.fillRoundRect(203, 34, 107, 49, 8, COL_CARD);
        tft.fillRoundRect(203, 89, 107, 49, 8, COL_CARD);
        tft.drawFastHLine(10, 146, 300, COL_CARD);

        tft.setTextSize(1);
        tft.setTextColor(COL_MUTED);
        tft.setCursor(20, 42);  tft.print("TEMPERATURE");
        tft.setCursor(213, 42); tft.print("HUMIDITY");
        tft.setCursor(213, 97); tft.print("TARGET");

        prevTemp = -999.0;
        prevHum = -999.0;
        prevTarget = -999.0;
        prevMode = "";
        prevNetInfo = "";
        forceRedraw = false;
    }

    if (mode != prevMode || relay != prevRelay || fault != prevFault) {
        tft.fillRect(10, 4, 300, 20, COL_BG);
        tft.setTextSize(2);
        tft.setTextColor(COL_TEXT);
        tft.setCursor(12, 6);
        String modeLabel = (mode == "auto") ? "AUTO" : (mode == "daynight") ? "DAY/NIGHT" : "MANUAL";
        tft.print(modeLabel);

        uint16_t pillCol = fault ? COL_ERR : (relay ? COL_HEAT : COL_CARD);
        tft.fillRoundRect(203, 3, 107, 20, 4, pillCol);
        tft.setTextSize(1);
        tft.setTextColor(COL_TEXT);
        tft.setCursor(fault ? 225 : (relay ? 232 : 235), 9);
        tft.print(fault ? "SENSOR ERR" : (relay ? "HEATING" : "IDLE"));

        prevMode = mode;
        prevRelay = relay;
        prevFault = fault;
    }

    if (abs(temp - prevTemp) >= 0.05 || fault != prevFault) {
        tft.fillRect(18, 60, 170, 65, COL_CARD);
        tft.setTextSize(5);
        tft.setTextColor(fault ? COL_ERR : COL_TEXT);
        tft.setCursor(20, 72);
        if (fault) {
            tft.print("--.-");
        } else {
            tft.print(temp, 1);
        }
        tft.setTextSize(2);
        tft.setTextColor(COL_MUTED);
        tft.print(" C");
        prevTemp = temp;
    }

    if (abs(hum - prevHum) >= 0.5 || fault != prevFault) {
        tft.fillRect(212, 55, 90, 22, COL_CARD);
        tft.setTextSize(2);
        tft.setTextColor(COL_COOL);
        tft.setCursor(213, 58);
        if (fault) tft.print("-- %");
        else { tft.print((int)round(hum)); tft.print(" %"); }
        prevHum = hum;
    }

    if (abs(target - prevTarget) >= 0.05 || mode != prevMode) {
        tft.fillRect(212, 110, 90, 22, COL_CARD);
        tft.setTextSize(2);
        tft.setTextColor(COL_HEAT);
        tft.setCursor(213, 113);
        if (mode == "manual") {
            tft.print(relay ? "ON" : "OFF");
        } else {
            tft.print(target, 1);
            tft.print(" C");
        }
        prevTarget = target;
    }

    if (netInfo != prevNetInfo) {
        tft.fillRect(10, 152, 300, 16, COL_BG);
        tft.setTextSize(1);
        tft.setTextColor((WiFi.status() == WL_CONNECTED || apMode) ? COL_OK : COL_MUTED);
        tft.setCursor(12, 155);
        tft.print(netInfo);
        prevNetInfo = netInfo;
    }
}

#endif
