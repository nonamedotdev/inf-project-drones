/*
 * SPDX-FileCopyrightText: 2024 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

/*
 * Überblick: Hardwaretaster an GPIO 0.
 * OneButton fragt ihn in einer eigenen FreeRTOS-Task ab.
 * Ein registrierter Klick löst einen Signalton und einen Neustart aus; dieser Taster ist nicht die Start-Schaltfläche im PC-Programm.
 */

#include "button.hpp"
#include "OneButton.h"
#include "led.hpp"
#include "buzzer.h"

#define PIN_INPUT 0

OneButton button(PIN_INPUT, true);

uint8_t is_long_press = 0;

void task_button_update(void *pvParameters);
void LongPressStop(void *oneButton);
void DuringLongPress(void *oneButton);
void Click(void *oneButton);

// Klickbehandlung registrieren und eine eigene Task zur Tasterabfrage anlegen.
bool init_button(void) {
    // Die Rückruffunktion für einen Tastenklick registrieren.
    button.attachClick(Click, &button);

    button.setLongPressIntervalMs(3000);

    xTaskCreatePinnedToCore(task_button_update,  // Funktion der FreeRTOS-Task.
                            "TaskButtonUpdate",  // Name der Task zur Diagnose.
                            1024 * 4,            // Reservierter Stapelspeicher in Byte (ESP32-FreeRTOS).
                            NULL,                // An die Task übergebener Parameter.
                            0,                   // Priorität der Task.
                            NULL,                // Optionaler Verweis auf die angelegte Task.
                            tskNO_AFFINITY);     // Keine feste Bindung an einen Prozessorkern.

    return true;
}

// OneButton regelmäßig abfragen; zwischen Abfragen die Task kurz schlafen lassen.
void task_button_update(void *pvParameters) {
    for (;;) {
        button.tick();
        vTaskDelay(10 / portTICK_PERIOD_MS);
    }
}

// Wird bei einem Klick auf den Hardwaretaster aufgerufen.
// Auf einen Hardwaretasterklick mit Ton und Neustart reagieren.
void Click(void *oneButton) {
    buzzer_sound(4000, 1000);
    esp_restart();
}

// Rückruf für das Loslassen nach langem Drücken; hier nicht registriert.
// Historische Behandlung des Loslassens nach langem Drücken; derzeit nicht als Rückruf registriert.
void LongPressStop(void *oneButton) {
    is_long_press = 0;
    esp_restart();
}

// Rückruf während langen Drückens; hier nicht registriert.
// Historischer Rückruf für langes Drücken; setzt lediglich den zugehörigen Merker.
void DuringLongPress(void *oneButton) {
    if (!is_long_press) {
        is_long_press = 1;
    }
}