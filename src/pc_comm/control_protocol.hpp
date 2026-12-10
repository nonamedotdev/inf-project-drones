/*
 * Überblick: Hardwareunabhängiges PC-Steuerprotokoll.
 * Anfragen bestehen aus 21 Bytes, Antworten aus 26 Bytes; Mehrbytezahlen sind Little Endian.
 * Geprüfte Sitzung und aufsteigende Paketnummern verhindern eine erneute Ausführung von Befehlswiederholungen.
 * Die Zustandslogik wird auch von nativen C++-Tests verwendet.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace pc_control {
// Im Flug nach 250 ms ohne neue Daten landen. Die reine Parkverbindung erhält
// mehr Toleranz für kurze WLAN- und Rechnerpausen; eine Startanforderung nicht.
constexpr uint32_t TIMEOUT_MS = 250;
constexpr uint32_t PARK_TIMEOUT_MS = 1000;
// Explizites Byteformat statt sizeof(Request): C++ kann zwischen Feldern Füllbytes einfügen.
constexpr size_t REQUEST_SIZE = 21;
constexpr size_t REPLY_SIZE = 26;
// HELLO verbindet neutral; CONTROL überträgt Achsen; die weiteren Aktionen sind Einmalbefehle.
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
// Vier Netzwerkbytes ohne Ausrichtungsannahmen zu einer Little-Endian-Zahl zusammensetzen.
inline uint32_t read32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
// Zwei Bytes in einen vorzeichenbehafteten Little-Endian-Achsenwert umrechnen.
inline int16_t read16(const uint8_t* p) {
    const uint16_t value = uint16_t(p[0]) | (uint16_t(p[1]) << 8);
    return value <= 32767 ? int16_t(value) : int16_t(int32_t(value) - 65536);
}
// 16-Bit-Zahl in zwei Bytes schreiben, niedrigstwertiges Byte zuerst.
inline void write16(uint8_t* p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
// 32-Bit-Zahl in vier Bytes schreiben, niedrigstwertiges Byte zuerst.
inline void write32(uint8_t* p, uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) p[i] = uint8_t(v >> (8 * i));
}
// Exakte Paketlänge, Kennung, Aktion, Sitzung und Achsenbereiche prüfen. out wird erst nach erfolgreicher
// Prüfung ersetzt.
inline bool decode(const uint8_t* data, size_t size, Request& out) {
    if (size != REQUEST_SIZE || memcmp(data, "SFC1", 4) != 0 || data[20] > uint8_t(Action::Flip)) return false;
    Request r;
    r.session = read32(data + 4); r.sequence = read32(data + 8);
    r.yaw = read16(data + 12); r.lift = read16(data + 14);
    r.roll = read16(data + 16); r.pitch = read16(data + 18);
    r.action = Action(data[20]);
    if (!r.session || !r.sequence || r.yaw < -1000 || r.yaw > 1000 || r.lift < -1000 || r.lift > 1000 ||
        r.roll < -1000 || r.roll > 1000 || r.pitch < -1000 || r.pitch > 1000) return false;
    out = r;
    return true;
}
// Statusantwort byteweise erzeugen; keine C++-Struktur direkt über das Netzwerk senden, weil deren
// Speicherlayout abweichen kann.
inline void encode(const Reply& r, uint8_t* data) {
    memcpy(data, "SFA1", 4);
    write32(data + 4, r.session); write32(data + 8, r.sequence);
    data[12] = uint8_t(r.result); data[13] = r.mode;
    write16(data + 14, uint16_t(r.yaw)); write16(data + 16, uint16_t(r.lift));
    write16(data + 18, uint16_t(r.roll)); write16(data + 20, uint16_t(r.pitch));
    write16(data + 22, r.battery_mv); write16(data + 24, uint16_t(r.altitude_mm));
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
