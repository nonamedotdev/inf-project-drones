/*
 * Überblick: PC-Anbindung der Firmware.
 * Netzwerk-Task und Flugregelung kommunizieren über feste Warteschlangen.
 * Nur die Flugschleife darf Stick[] und den Flugmodus verändern; dadurch laufen keine wartenden Netzwerkoperationen im 400-Hz-Regelpfad.
 */
#include "pc_comm.hpp"

#if STAMPFLY_PC_CONTROL
#include "control_protocol.hpp"
#include "flight_control.hpp"
#include "rc.hpp"
#include "sensor.hpp"
#include <WiFi.h>
#include <WiFiUdp.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>

namespace {
using namespace pc_control;
constexpr char SSID[] = "StampFly-Control";
constexpr char PASSWORD[] = "stampfly123";
constexpr uint16_t PORT = 3333;
// Ein Empfangseintrag enthält neben dem Nutzinhalt auch Absender und Alter der Nachricht.
struct Received { Request request; Endpoint sender; uint32_t received_ms; };
// Antworten tragen ihr Ziel mit, damit auch abgelehnte Anfragen gezielt beantwortet werden.
struct Outgoing { Reply reply; Endpoint destination; };
// Begrenzte Warteschlangen koppeln die Netzwerk-Task von der Flugschleife ab.
QueueHandle_t incoming = nullptr, outgoing = nullptr;
ControlState control;

// UDP-Pakete ausschließlich auf Kern 0 empfangen und Antworten senden. In dieser Task keine Flugzustände
// ändern.
void network_task(void*) {
    WiFiUDP udp;
    if (!udp.begin(PORT)) {
        USBSerial.println("PC control: UDP start failed; takeoff unavailable.");
        vTaskDelete(nullptr);
        return;
    }
    USBSerial.printf("PC control ready: %s, 192.168.4.1:%u\n", SSID, PORT);
    for (;;) {
        // Arbeit pro Durchlauf begrenzen, auch bei ungültigen Paketen oder voller Warteschlange.
        for (unsigned i = 0; i < 4; ++i) {
            int size = udp.parsePacket();
            if (size <= 0) break;
            Received message{};
            message.sender.address = uint32_t(udp.remoteIP());
            message.sender.port = udp.remotePort();
            message.received_ms = millis();
            // UDP liefert die Länge jeder Textnachricht. Abgeschnittene Pakete vollständig verwerfen.
            uint8_t bytes[MAX_PACKET_SIZE];
            int count = udp.read(bytes, sizeof(bytes));
            udp.flush();
            if (count == size && decode(bytes, count, message.request)) {
                xQueueSend(incoming, &message, 0);
            }
        }
        Outgoing response;
        for (unsigned i = 0; i < 4 && xQueueReceive(outgoing, &response, 0) == pdTRUE; ++i) {
            char text[MAX_PACKET_SIZE + 1];
            const size_t length = encode(response.reply, text);
            if (length && udp.beginPacket(IPAddress(response.destination.address), response.destination.port)) {
                // Nur die Nachricht senden, ohne Nullzeichen oder übrigen Pufferinhalt.
                udp.write(reinterpret_cast<const uint8_t*>(text), length);
                udp.endPacket();
            }
        }
        vTaskDelay(1);
    }
}
// Spannung in Millivolt und Höhe in Millimeter umrechnen. Ungültige Werte durch null ersetzen.
int scaled(float value, float scale, int low, int high) {
    if (!isfinite(value)) return 0;
    float result = value * scale;
    return result < low ? low : (result > high ? high : int(result));
}
// Landung oder Motorstopp priorisiert übernehmen, Achsen normieren und Winkel-/Höhenmodus festlegen. Diese
// Funktion läuft ausschließlich in der Flugschleife.
void apply_requests() {
    if (control.stop) {
        // Der Parkmodus ruft noch im selben Regelzyklus den vorhandenen Motorstopp auf.
        Mode = PARKING_MODE;
        control.stop = false;
    } else if (control.land) {
        if (Mode == FLIGHT_MODE || Mode == FLIP_MODE) {
            Mode = AUTO_LANDING_MODE;
            ahrs_reset();
        }
        control.land = false;
    }
    if (Mode != FLIGHT_MODE) control.neutral();
    Stick[RUDDER] = control.yaw / 1000.0f;
    Stick[THROTTLE] = control.lift / 1000.0f;
    Stick[AILERON] = control.roll / 1000.0f;
    Stick[ELEVATOR] = control.pitch / 1000.0f;
    // Die PC-Einmalbefehle umgehen die historische Joystick-Tasterentprellung.
    Stick[BUTTON_ARM] = 0; Stick[BUTTON_FLIP] = 0;
    Stick[CONTROLMODE] = ANGLECONTROL; Stick[ALTCONTROLMODE] = AUTO_ALT;
    // Virtuelle Joysticks haben exakt null als Mittelpunkt, auch bei der Landung.
    Rudder_center = Aileron_center = Elevator_center = 0.0f;
    Rc_err_flag = control.connected ? 0 : 1;
}
}  // Ende des dateilokalen Namensraums.

// Warteschlangen und WLAN-Zugangspunkt anlegen, dann die Netzwerk-Task starten. Rückgabe false bedeutet:
// Steuerung konnte nicht vollständig vorbereitet werden.
bool pc_comm_init() {
    incoming = xQueueCreate(8, sizeof(Received));
    outgoing = xQueueCreate(8, sizeof(Outgoing));
    if (!incoming || !outgoing) return false;
    IPAddress ip(192, 168, 4, 1);
    if (!WiFi.mode(WIFI_AP) || !WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0)) ||
        !WiFi.softAP(SSID, PASSWORD, CHANNEL, false, 1)) return false;
    // Die Build-Variante legt die Steuerquelle fest; PC und Joystick senden nicht gleichzeitig Steuerwerte.
    return xTaskCreatePinnedToCore(network_task, "pc_udp", 4096, nullptr, 1, nullptr, 0) == pdPASS;
}

// Timeout prüfen und höchstens vier wartende Nachrichten übernehmen. Antworten enthalten einen konsistenten
// Schnappschuss aus derselben Flugschleife.
void pc_comm_update() {
    if (!incoming || !outgoing) return;
    uint32_t now = millis();
    control.expire(now, Mode);
    apply_requests();
    Received message;
    for (unsigned i = 0; i < 4 && xQueueReceive(incoming, &message, 0) == pdTRUE; ++i) {
        now = millis();
        // Zu lange wartende Pakete dürfen weder eine Sitzung wiederbeleben noch verspätet starten.
        if (uint32_t(now - message.received_ms) >= TIMEOUT_MS) continue;
        Result result = control.accept(message.request, message.sender, now, Mode);
        apply_requests();
        Outgoing response{};
        response.destination = message.sender;
        Reply& reply = response.reply;
        reply.session = message.request.session; reply.sequence = message.request.sequence;
        reply.result = result; reply.mode = Mode;
        reply.yaw = control.yaw; reply.lift = control.lift; reply.roll = control.roll; reply.pitch = control.pitch;
        reply.battery_mv = scaled(Voltage, 1000, 0, 65535);
        reply.altitude_mm = scaled(Altitude2, 1000, -32768, 32767);
        xQueueSend(outgoing, &response, 0);
    }
}

// Den von der Flugschleife verwalteten Verbindungszustand abfragen.
bool pc_comm_connected() { return control.connected; }
// Startanforderung einmalig entnehmen und danach löschen; keine automatische Wiederholung.
bool pc_comm_takeoff_requested() {
    bool requested = control.connected && control.takeoff;
    control.takeoff = false;
    return requested;
}
// Flip-Anforderung einmalig entnehmen und danach löschen; die originale Manöversequenz läuft in
// flight_control.cpp.
bool pc_comm_flip_requested() {
    bool requested = control.connected && control.flip;
    control.flip = false;
    return requested;
}
#endif
