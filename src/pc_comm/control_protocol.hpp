/*
 * Überblick: Hardwareunabhängiges PC-Steuerprotokoll.
 * Jedes UDP-Paket enthält einen ASCII-Text wie "START 12345 43" oder "CTRL 12345 44 0 0 0 -200".
 * Geprüfte Sitzung und aufsteigende Paketnummern verhindern eine erneute Ausführung von Befehlswiederholungen.
 * Die Zustandslogik wird auch von nativen C++-Tests verwendet.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pc_control {
// Im Flug nach 250 ms ohne neue Daten landen. Die reine Parkverbindung erhält
// mehr Toleranz für kurze WLAN- und Rechnerpausen; eine Startanforderung nicht.
constexpr uint32_t TIMEOUT_MS = 250;
constexpr uint32_t PARK_TIMEOUT_MS = 1000;
// Der feste Puffer reicht auch für die längste Antwort. Das abschließende Nullzeichen bleibt lokal.
constexpr size_t MAX_PACKET_SIZE = 80;
// HELLO verbindet neutral, CTRL überträgt Achsen. Die übrigen Aktionen sind Einmalbefehle.
enum class Action : uint8_t { Hello, Control, Takeoff, Land, Stop, Release, Flip };
// Ergebnis der Verarbeitung, nicht der Nachweis einer tatsächlich ausgeführten Bewegung.
enum class Result : uint8_t { Ok, Busy, NoSession, OldPacket, BadState };
constexpr uint8_t PARKED = 3, FLYING = 2, LANDING = 5, FLIPPING = 6;

// Inhalt einer geprüften Anfrage. Achsenreihenfolge: Gier, Höhenänderung, Roll, Nick.
// session kennzeichnet den Programmlauf; sequence wächst bei jeder neuen Nachricht.
struct Request {
    uint32_t session = 0, sequence = 0;
    int16_t yaw = 0, lift = 0, roll = 0, pitch = 0;
    Action action = Action::Hello;
};
// IP-Adresse und UDP-Port identifizieren gemeinsam den Besitzer einer aktiven Sitzung.
// Dies ist eine Sitzungszuordnung und keine kryptografische Authentifizierung.
struct Endpoint {
    uint32_t address = 0;
    uint16_t port = 0;
    bool operator==(const Endpoint& other) const { return address == other.address && port == other.port; }
};
// Bestätigung mit Betriebszustand und übernommenen Achsen. Batterie in Millivolt,
// geschätzte Höhe in Millimetern; die Achsen sind weiterhin normierte Ganzzahlwerte.
struct Reply {
    uint32_t session = 0, sequence = 0;
    Result result = Result::Ok;
    uint8_t mode = 0;
    int16_t yaw = 0, lift = 0, roll = 0, pitch = 0;
    uint16_t battery_mv = 0;
    int16_t altitude_mm = 0;
};

// Erst die ganze Dezimalzahl lesen und prüfen, dann im kleineren Zielfeld speichern.
// So kann z. B. eine zu große Paketnummer nicht zu einer kleinen Nummer überlaufen.
template <typename T>
inline bool read_number(const char* text, long long low, long long high, T& out) {
    const char* digits = text + (*text == '-' ? 1 : 0);
    if ((*digits < '1' || *digits > '9') && strcmp(text, "0") != 0) return false;
    char* end;
    const long long value = strtoll(text, &end, 10);
    if (*end != '\0' || value < low || value > high) return false;
    out = static_cast<T>(value);
    return true;
}

// Befehl, Sitzung und Paketnummer stehen immer am Anfang. Nur CTRL hat vier weitere Felder.
inline bool decode(const uint8_t* data, size_t size, Request& out) {
    if (!size || size > MAX_PACKET_SIZE || memchr(data, '\0', size)) return false;
    char text[MAX_PACKET_SIZE + 1];
    memcpy(text, data, size);
    text[size] = '\0';

    // An jedem Leerzeichen beginnt ein neues Feld. Zusätzliche oder leere Felder sind ungültig.
    char* fields[7] = {text};
    size_t count = 1;
    for (size_t i = 0; i < size; ++i) {
        if (text[i] != ' ') continue;
        if (count == 7) return false;
        text[i] = '\0';
        fields[count++] = text + i + 1;
    }

    Request r;
    if      (strcmp(fields[0], "HELLO") == 0)   r.action = Action::Hello;
    else if (strcmp(fields[0], "CTRL") == 0)    r.action = Action::Control;
    else if (strcmp(fields[0], "START") == 0)   r.action = Action::Takeoff;
    else if (strcmp(fields[0], "LAND") == 0)    r.action = Action::Land;
    else if (strcmp(fields[0], "STOP") == 0)    r.action = Action::Stop;
    else if (strcmp(fields[0], "RELEASE") == 0) r.action = Action::Release;
    else if (strcmp(fields[0], "FLIP") == 0)    r.action = Action::Flip;
    else return false;

    if (count != (r.action == Action::Control ? 7u : 3u)) return false;
    if (!read_number(fields[1], 1, UINT32_MAX, r.session) ||
        !read_number(fields[2], 1, UINT32_MAX, r.sequence)) return false;
    if (r.action == Action::Control) {
        if (!read_number(fields[3], -1000, 1000, r.yaw) ||
            !read_number(fields[4], -1000, 1000, r.lift) ||
            !read_number(fields[5], -1000, 1000, r.roll) ||
            !read_number(fields[6], -1000, 1000, r.pitch)) return false;
    }
    // Einmalbefehle behalten die neutralen Achsen aus Request. Nur vollständige Nachrichten übergeben.
    out = r;
    return true;
}

// Die Antwort bestätigt die Paketnummer und enthält zugleich die Werte für das PC-Fenster.
// Rückgabe ist die tatsächliche Textlänge. Eine unvollständige Antwort nie versenden.
inline size_t encode(const Reply& r, char (&text)[MAX_PACKET_SIZE + 1]) {
    const char* result;
    switch (r.result) {
        case Result::Ok:        result = "OK"; break;
        case Result::Busy:      result = "BUSY"; break;
        case Result::NoSession: result = "NO_SESSION"; break;
        case Result::OldPacket: result = "OLD_PACKET"; break;
        case Result::BadState:  result = "BAD_STATE"; break;
        default: return 0;
    }
    const int length = snprintf(text, sizeof(text), "%s %lu %lu %d %d %d %d %d %d %d",
        result, static_cast<unsigned long>(r.session), static_cast<unsigned long>(r.sequence),
        r.mode, r.yaw, r.lift, r.roll, r.pitch, r.battery_mv, r.altitude_mm);
    return length > 0 && size_t(length) <= MAX_PACKET_SIZE ? size_t(length) : 0;
}
// Achsenwert auf die beidseitige Firmwaregrenze begrenzen.
inline int16_t limit(int16_t value, int16_t cap) { return value < -cap ? -cap : (value > cap ? cap : value); }

// Nur in der Flugschleife verwenden; die WLAN-Task übergibt Nachrichten über Warteschlangen.
class ControlState {
public:
    // Einmalanforderungen bleiben bis zur Übernahme oder bis zu einer höher priorisierten Aktion gesetzt.
    bool connected = false, takeoff = false, land = false, stop = false, flip = false;
    int16_t yaw = 0, lift = 0, roll = 0, pitch = 0;

    // Alle vier virtuellen Achsen auf null setzen.
    void neutral() { yaw = lift = roll = pitch = 0; }
    // Verbindungsfrist mit überlaufsicherer Zeitdifferenz prüfen. Bei Ablauf Sitzung sperren und
    // gegebenenfalls landen; außerhalb normalen Flugs bleiben die Achsen neutral.
    void expire(uint32_t now, uint8_t mode) {
        const uint32_t timeout = mode == PARKED && !takeoff && !flip ? PARK_TIMEOUT_MS : TIMEOUT_MS;
        if (connected && uint32_t(now - last_rx_) >= timeout) {
            connected = false;
            takeoff = flip = false;
            neutral();
            if (mode == FLYING || mode == FLIPPING) land = true;
        }
        if (mode != FLYING) { neutral(); flip = false; }
    }
    // Paket einer Sitzung zuordnen, Reihenfolge prüfen und zulässige Aktion vormerken. Paketduplikate liefern
    // das gespeicherte Ergebnis, führen die Aktion aber nicht erneut aus.
    Result accept(const Request& r, Endpoint sender, uint32_t now, uint8_t mode) {
        expire(now, mode);
        if (r.action == Action::Hello) {
            if (connected) {
                if (!(sender == owner_) || r.session != session_) return Result::Busy;
                // Verlorene Verbindungsbestätigung erneut senden; dabei die Verbindungsfrist nicht verlängern.
                return r.sequence == sequence_ ? Result::Ok : Result::OldPacket;
            }
            // Verspätete HELLO-Pakete dürfen abgelaufene oder freigegebene Sitzungen nicht reaktivieren.
            if (r.session == session_) return Result::NoSession;
            if (mode != PARKED || r.yaw || r.lift || r.roll || r.pitch) return Result::BadState;
            owner_ = sender; session_ = r.session; sequence_ = r.sequence; last_rx_ = now;
            connected = true; takeoff = land = stop = flip = false; neutral();
            last_result_ = Result::Ok;
            return Result::Ok;
        }
        if (!connected || !(sender == owner_) || r.session != session_) return Result::NoSession;
        if (r.sequence == sequence_) return last_result_;
        // Vor dem Überlauf der Paketnummer neu verbinden; ältere Pakete dürfen keinen Start auslösen.
        if (r.sequence < sequence_) return Result::OldPacket;
        sequence_ = r.sequence;
        last_rx_ = now;
        Result result = Result::Ok;
        switch (r.action) {
            case Action::Control:
                // Während Flip, Landung und Parken keine Bewegungsachsen übernehmen.
                if (mode == FLYING && !flip) {
                    yaw = limit(r.yaw, 200); lift = limit(r.lift, 500);
                    roll = limit(r.roll, 300); pitch = limit(r.pitch, 300);
                } else neutral();
                break;
            case Action::Takeoff:
                // Nur geparkt, verbunden und mit neutralen Achsen einen Start vormerken.
                if (mode == PARKED && !r.yaw && !r.lift && !r.roll && !r.pitch && !land && !stop) {
                    takeoff = true;
                } else result = Result::BadState;
                break;
            case Action::Land:
            case Action::Release:
                // Landung ist kein Umschalter: ein bereits geparktes Gerät wird dadurch nie gestartet.
                takeoff = flip = false; neutral();
                if (mode == FLYING || mode == FLIPPING) land = true;
                if (r.action == Action::Release) connected = false;
                break;
            case Action::Stop:
                // Sofortiger Motorstopp hat Vorrang vor allen ausstehenden Manövern.
                takeoff = land = flip = false; stop = true; neutral();
                break;
            case Action::Flip:
                // Nur im normalen Flug; bis zum Ende der Herstellersequenz keine weiteren Flips.
                if (mode == FLYING && !flip && !land && !stop) {
                    flip = true;
                    neutral();
                } else result = Result::BadState;
                break;
            default: result = Result::BadState; break;
        }
        last_result_ = result;
        return result;
    }
private:
    // Empfangszeit wird ausschließlich bei neuen Paketen erneuert, nicht bei Paketduplikaten.
    Endpoint owner_;
    uint32_t session_ = 0, sequence_ = 0, last_rx_ = 0;
    Result last_result_ = Result::Ok;
};
}  // Ende des Namensraums pc_control.
