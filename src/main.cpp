#include <Arduino.h>
#include <SPI.h>
#include "mcp_can.h"
#include "FS.h"
#include "SD.h"

#define SPI_CS_PIN  D7
#define SD_CS_PIN 21  // Pinul CS pentru SD card

MCP_CAN CAN(SPI_CS_PIN); // Set CS pin

// Send CAN SD Status
bool sdOk = false;
unsigned char sdStatusOn[8] = {1, 0, 0, 0, 0, 0, 0, 0};
unsigned char sdStatusOff[8] = {0, 0, 0, 0, 0, 0, 0, 0};

struct CanMessage {
    unsigned long id;
    byte length;
    byte data[8];
};

// Buffer principal
const int MAX_MESSAGES = 100;
CanMessage messages[MAX_MESSAGES];
int msgIndex = 0;

// Buffer secundar pentru scriere pe SD
CanMessage secondaryBuffer[MAX_MESSAGES];
int secondaryIndex = 0;

// Variabile RTC
byte rtc_sec = 0;
byte rtc_min = 0;
byte rtc_hour = 0;
byte rtc_day = 0;

// Mutarea datelor din bufferul principal în bufferul secundar
void swapBuffers() {
    secondaryIndex = msgIndex;
    for(int i = 0; i < msgIndex; i++) {
        secondaryBuffer[i] = messages[i];
    }
    msgIndex = 0; // Reset buffer principal
}

// Scriere CSV
bool writeCSV(const char* path, const String& data) {
    File file = SD.open(path, FILE_APPEND);
    if(!file){
        Serial.println("Failed to open file for writing");
        return false;
    }
    if(file.println(data) == 0) { // dacă nu scrie nimic
        Serial.println("Failed to write to file");
        file.close();
        return false;
    }
    file.close();
    return true;
}

//status sd
void sdStatus(bool statusSd){
        sdOk = statusSd;
    }



// Scrie bufferul secundar în CSV
void writeSecondaryBufferToCSV(const char* path) {
    bool success = true;
    for(int i = 0; i < secondaryIndex; i++) {
        String line = "";
        line += String(secondaryBuffer[i].id, HEX);
        for(int j = 0; j < 8; j++){
            line += ",";
            if(j < secondaryBuffer[i].length) line += String(secondaryBuffer[i].data[j], HEX);
            else line += "0";
        }
        // Adăugăm datele RTC
        line += ",";
        line += String(rtc_day);
        line += ",";
        line += String(rtc_hour);
        line += ",";
        line += String(rtc_min);
        line += ",";
        line += String(rtc_sec);

        if(!writeCSV(path, line)){
            success = false;
            break; // ieșim dacă avem eroare
        }



    }
    secondaryIndex = 0; // Reset buffer secundar
  
        if(success) {
        sdStatus(true);
        Serial.println("Secondary buffer written to CSV successfully.");
    } else {
        sdStatus(false);
        Serial.println("Failed to write secondary buffer to CSV.");
    }

}

// Task citire CAN
void taskCan(void * parameter){
    for(;;){
        unsigned char len = 0;
        unsigned char buf[8];

        if(CAN_MSGAVAIL == CAN.checkReceive()) {
            CAN.readMsgBuf(&len, buf);
            unsigned long canId = CAN.getCanId();

            // Verificăm dacă e mesaj RTC
            if(canId == 0x130 && len >= 5){
                rtc_sec = buf[0];
                rtc_min = buf[1];
                rtc_hour = buf[2];
                rtc_day = buf[4];
            }

            // Salvăm mesaj normal în buffer
            if(msgIndex < MAX_MESSAGES){
                messages[msgIndex].id = canId;
                messages[msgIndex].length = len;
                for(int i = 0; i < len; i++){
                    messages[msgIndex].data[i] = buf[i];
                }
                msgIndex++;
            }

            Serial.print("ID: ");
            Serial.print(canId, HEX);
            Serial.print(" | Data: ");
            for(int i = 0; i < len; i++){
                Serial.print(buf[i], HEX);
                Serial.print(" ");
            }
            Serial.println();
        }

        if(msgIndex >= MAX_MESSAGES){
            swapBuffers(); // Mutăm datele în bufferul secundar
        }

        vTaskDelay(1);
    }
}

void taskSd(void * parameter) {   
    const TickType_t interval = pdMS_TO_TICKS(2000); // 2 secunde
    for(;;) {
        
            if (secondaryIndex > 0) {
        writeSecondaryBufferToCSV("/log.csv");
    }

    if(msgIndex > 0){
        swapBuffers();
        writeSecondaryBufferToCSV("/log.csv");
    }

        // Trimite status CAN
        if(sdOk) {
            CAN.sendMsgBuf(0x303, 0, 8, sdStatusOn);
        } else {
            CAN.sendMsgBuf(0x303, 0, 8, sdStatusOff);
        }

        vTaskDelay(interval);
    }
}




void setup() {
    Serial.begin(115200);

    while (CAN_OK != CAN.begin(CAN_250KBPS)) {
        Serial.println("CAN BUS FAIL!");
        delay(100);
    }
    Serial.println("CAN BUS OK!");

    if(!SD.begin(SD_CS_PIN)){
        Serial.println("Card Mount Failed");
        sdStatus(false);
        return;
    }

    uint8_t cardType = SD.cardType();
    if(cardType == CARD_NONE){
        Serial.println("No SD card attached");
        sdStatus(false);
        return;

    }

    Serial.print("SD Card Type: ");
    if(cardType == CARD_MMC) Serial.println("MMC");
    else if(cardType == CARD_SDHC) Serial.println("SDHC");
    else Serial.println("UNKNOWN");
    sdStatus(true);

    Serial.println("SD card initialized.");

    xTaskCreatePinnedToCore(
        taskCan,
        "TaskCan",
        4096,
        NULL,
        1,
        NULL,
        0
    );
    xTaskCreatePinnedToCore(
        taskSd,
        "TaskSd",
        4096,
        NULL,
        2,
        NULL,
        0
    );
}

void loop() {/*
    if (secondaryIndex > 0) {
        writeSecondaryBufferToCSV("/log.csv");
    }

    if(msgIndex > 0){
        swapBuffers();
        writeSecondaryBufferToCSV("/log.csv");
    }
    
    delay(10);*/
}
