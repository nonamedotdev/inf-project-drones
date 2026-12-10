/*
 * MIT License
 *
 * Copyright (c) 2024 Kouhei Ito
 * Copyright (c) 2024 M5Stack
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/*
 * Überblick: Anbindung der Steuerquelle.
 * Der ursprüngliche Atom-Joystick liefert ESP-NOW-Daten; die Build-Variante pc-control übernimmt stattdessen WLAN/UDP aus pc_comm.
 * Gemeinsame Schnittstelle zur Flugregelung ist das Feld Stick[] mit normierten Steuerkanälen.
 */


#include "rc.hpp"
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "flight_control.hpp"
#include "pc_comm/pc_comm.hpp"

// Deaktivierter Diagnose- oder Alternativcode: esp_now_peer_info_t slave;

volatile uint16_t Connect_flag = 0;

// Historische MAC-Adresse eines Telemetrieempfängers: 4C:75:25:AD:B6:6C.
// Historischer ATOM-Lite-Empfänger (C): 4C:75:25:AE:27:FC.
// Historische Vergleichsadresse: 4C:75:25:AD:8B:20.
// Historische Vergleichsadresse: 4C:75:25:AF:4E:84.
// Historische Vergleichsadresse: 4C:75:25:AD:8B:20.
// Historischer ATOM Lite mit roter Punktmarkierung: 4C:75:25:AD:8B:20.
uint8_t TelemAddr[6] = {0};
// Deaktivierter Diagnose- oder Alternativcode: uint8_t TelemAddr[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
volatile uint8_t MyMacAddr[6];
volatile uint8_t peer_command[4] = {0xaa, 0x55, 0x16, 0x88};
volatile uint8_t Rc_err_flag     = 0;
esp_now_peer_info_t peerInfo;

// Fernsteuerkanäle und zuletzt empfangene Adresskennung.
volatile float Stick[16];
volatile uint8_t Recv_MAC[3];

void on_esp_now_sent(const uint8_t *mac_addr, esp_now_send_status_t status);

// Rückruffunktion beim Empfang eines ESP-NOW-Pakets.
// Originales 25-Byte-Joystick-Paket in Stick[] übernehmen. Dieser ESP-NOW-Pfad verwendet data_len nicht zur
// Längenprüfung; die strenge UDP-Prüfung ist eine getrennte PC-Erweiterung.
void OnDataRecv(const uint8_t *mac_addr, const uint8_t *recv_data, int data_len) {
    Connect_flag = 0;

    uint8_t *d_int;
    // Deaktivierter Diagnose- oder Alternativcode: int16_t d_short;
    float d_float;

    if (!TelemAddr[0] && !TelemAddr[1] && !TelemAddr[2] && !TelemAddr[3] && !TelemAddr[4] && !TelemAddr[5]) {
        memcpy(TelemAddr, mac_addr, 6);
        memcpy(peerInfo.peer_addr, TelemAddr, 6);
        peerInfo.channel = CHANNEL;
        peerInfo.encrypt = false;
        if (esp_now_add_peer(&peerInfo) != ESP_OK) {
            USBSerial.println("Failed to add peer2");
            memset(TelemAddr, 0, 6);
        } else {
            esp_now_register_send_cb(on_esp_now_sent);
        }
    }

    Recv_MAC[0] = recv_data[0];
    Recv_MAC[1] = recv_data[1];
    Recv_MAC[2] = recv_data[2];

    if ((recv_data[0] == MyMacAddr[3]) && (recv_data[1] == MyMacAddr[4]) && (recv_data[2] == MyMacAddr[5])) {
        Rc_err_flag = 0;
    } else {
        Rc_err_flag = 1;
        return;
    }

    // Einfache Prüfsumme über die ersten 24 Bytes des Joystick-Pakets.
    uint8_t check_sum = 0;
    for (uint8_t i = 0; i < 24; i++) check_sum = check_sum + recv_data[i];
    // Deaktivierter Diagnose- oder Alternativcode: if (check_sum!=recv_data[23])USBSerial.printf("checksum=%03d recv_sum=%03d\n\r", check_sum, recv_data[23]);
    if (check_sum != recv_data[24]) {
        Rc_err_flag = 1;
        return;
    }

    d_int         = (uint8_t *)&d_float;
    d_int[0]      = recv_data[3];
    d_int[1]      = recv_data[4];
    d_int[2]      = recv_data[5];
    d_int[3]      = recv_data[6];
    Stick[RUDDER] = d_float;

    d_int[0]        = recv_data[7];
    d_int[1]        = recv_data[8];
    d_int[2]        = recv_data[9];
    d_int[3]        = recv_data[10];
    Stick[THROTTLE] = d_float;

    d_int[0]       = recv_data[11];
    d_int[1]       = recv_data[12];
    d_int[2]       = recv_data[13];
    d_int[3]       = recv_data[14];
    Stick[AILERON] = d_float;

    d_int[0]        = recv_data[15];
    d_int[1]        = recv_data[16];
    d_int[2]        = recv_data[17];
    d_int[3]        = recv_data[18];
    Stick[ELEVATOR] = d_float;

    Stick[BUTTON_ARM]     = recv_data[19];  // Start-/Landetaster des ursprünglichen Controllers.
    Stick[BUTTON_FLIP]    = recv_data[20];
    Stick[CONTROLMODE]    = recv_data[21];  // Auswahl zwischen Drehratenregelung und Winkelstabilisierung.
    Stick[ALTCONTROLMODE] = recv_data[22];  // Auswahl der Höhenregelung.

    ahrs_reset_flag = recv_data[23];

    Stick[LOG] = 0.0;
    // Deaktivierter Diagnose- oder Alternativcode: if (check_sum!=recv_data[23])USBSerial.printf("checksum=%03d recv_sum=%03d\n\r", check_sum, recv_data[23]);

#if 0
  USBSerial.printf("%6.3f %6.3f %6.3f %6.3f %6.3f %6.3f %6.3f %6.3f  %6.3f\n\r", 
                                            Stick[THROTTLE],
                                            Stick[AILERON],
                                            Stick[ELEVATOR],
                                            Stick[RUDDER],
                                            Stick[BUTTON_ARM],
                                            Stick[BUTTON_FLIP],
                                            Stick[CONTROLMODE],
                                            Stick[ALTCONTROLMODE],
                                            Stick[LOG]);
#endif
}

// Rückruffunktion mit dem Ergebnis einer ESP-NOW-Übertragung.
uint8_t esp_now_send_status;
// Letzten Sendestatus speichern, damit die Telemetrie ihn außerhalb des Rückrufs auswerten kann.
void on_esp_now_sent(const uint8_t *mac_addr, esp_now_send_status_t status) {
    esp_now_send_status = status;
}

// Steuerkanäle neutral setzen und genau die gewählte Steuerquelle initialisieren.
void rc_init(void) {
    // Alle Fernsteuerkanäle zunächst neutral setzen.
    for (uint8_t i = 0; i < 16; i++) Stick[i] = 0.0;

#if STAMPFLY_PC_CONTROL
    Rc_err_flag = 1;
    if (!pc_comm_init()) USBSerial.println("PC control initialization failed; takeoff unavailable.");
    return;
#endif

    // ESP-NOW für die Joystick-Variante initialisieren.
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    WiFi.macAddress((uint8_t *)MyMacAddr);
    USBSerial.printf("MAC ADDRESS: %02X:%02X:%02X:%02X:%02X:%02X\r\n", MyMacAddr[0], MyMacAddr[1], MyMacAddr[2],
                     MyMacAddr[3], MyMacAddr[4], MyMacAddr[5]);

    if (esp_now_init() == ESP_OK) {
        USBSerial.println("ESPNow Init Success");
    } else {
        USBSerial.println("ESPNow Init Failed");
        ESP.restart();
    }

    // Broadcast-Empfänger zur Bekanntgabe der eigenen MAC-Adresse anlegen.
    uint8_t addr[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    memcpy(peerInfo.peer_addr, addr, 6);
    peerInfo.channel = CHANNEL;
    peerInfo.encrypt = false;
    if (esp_now_add_peer(&peerInfo) != ESP_OK) {
        USBSerial.println("Failed to add peer");
        return;
    }
    esp_wifi_set_channel(CHANNEL, WIFI_SECOND_CHAN_NONE);

    // Eigene MAC-Adresse und Funkkanal mehrfach bekanntgeben.
    for (uint16_t i = 0; i < 50; i++) {
        send_peer_info();
        delay(50);
        USBSerial.printf("%d\n", i);
    }

    // Erneute ESP-NOW-Initialisierung aus dem ursprünglichen Herstellerablauf.
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    if (esp_now_init() == ESP_OK) {
        USBSerial.println("ESPNow Init Success2");
    } else {
        USBSerial.println("ESPNow Init Failed2");
        ESP.restart();
    }

    // Rückruffunktion für eingehende ESP-NOW-Daten registrieren.
    esp_now_register_recv_cb(OnDataRecv);
    USBSerial.println("ESP-NOW Ready.");
}

// Eigene MAC-Adresse, Funkkanal und Protokollkennung zur Joystick-Kopplung senden.
void send_peer_info(void) {
    uint8_t data[11];
    data[0] = CHANNEL;
    memcpy(&data[1], (uint8_t *)MyMacAddr, 6);
    memcpy(&data[1 + 6], (uint8_t *)peer_command, 4);
    esp_now_send(peerInfo.peer_addr, data, 11);
}

// ESP-NOW-Telemetrie an den gekoppelten Empfänger senden und den gemerkten Fehlerstatus zurückgeben.
uint8_t telemetry_send(uint8_t *data, uint16_t datalen) {
    static uint32_t cnt       = 0;
    static uint8_t error_flag = 0;
    static uint8_t state      = 0;

    esp_err_t result;

    if ((error_flag == 0) && (state == 0)) {
        result = esp_now_send(peerInfo.peer_addr, data, datalen);
        cnt    = 0;
    } else
        cnt++;

    if (esp_now_send_status == 0) {
        error_flag = 0;
        // Deaktivierter Diagnose- oder Alternativcode: state = 0;
    } else {
        error_flag = 1;
        // Deaktivierter Diagnose- oder Alternativcode: state = 1;
    }
    // Nach einem Sendefehler später einen neuen Übertragungsversuch erlauben.
    if (cnt > 500) {
        error_flag = 0;
        cnt        = 0;
    }
    cnt++;
    // Deaktivierter Diagnose- oder Alternativcode: USBSerial.printf("%6d %d %d\r\n", cnt, error_flag, esp_now_send_status);

    return error_flag;
}

// Leerer historischer Abschluss der Fernsteueranbindung; aktuell keine Freigabeoperation enthalten.
void rc_end(void) {
    // Deaktivierter Diagnose- oder Alternativcode: Ps3.end();
}

// PC: zeitbasierte Sitzungsüberwachung abfragen. Joystick: Aufrufe seit dem letzten Empfang zählen; 40
// Aufrufe bei 400 Hz entsprechen ungefähr 100 ms.
uint8_t rc_isconnected(void) {
#if STAMPFLY_PC_CONTROL
    return pc_comm_connected();
#else
    bool status;
    Connect_flag++;
    if (Connect_flag < 40)
        status = 1;
    else
        status = 0;
    // Deaktivierter Diagnose- oder Alternativcode: USBSerial.printf("%d \n\r", Connect_flag);
    return status;
#endif
}

// Leerer historischer Platzhalter für eine Fernsteuerungsdemonstration.
void rc_demo() {
}
