/*
 * Überblick: Hardwareunabhängiger C++-Test für das echte PC-Steuerprotokoll.
 * Prüft Paketformat, Sitzung, Reihenfolge, Zeitüberlauf sowie Start, Landung und Flip.
 * Läuft auf dem Rechner und wird nicht in die Drohnen-Firmware eingebaut.
 */
// Hardwareunabhängige Tests des echten Firmware-Parsers sowie der Sitzung und Verbindungsüberwachung.
#include "control_protocol.hpp"
#include <assert.h>
#include <stdio.h>

using namespace pc_control;

// Im UDP-Paket gehört das abschließende C-Nullzeichen nicht zur Nachricht.
bool parse(const char* text, Request& r) {
    return decode(reinterpret_cast<const uint8_t*>(text), strlen(text), r);
}

void test_text_protocol() {
    Request r;
    assert(parse("CTRL 12345 42 -120 350 200 -200", r));
    assert(r.action == Action::Control && r.session == 12345 && r.sequence == 42);
    assert(r.yaw == -120 && r.lift == 350 && r.roll == 200 && r.pitch == -200);
    assert(parse("CTRL 4294967295 4294967295 -1000 -1000 -1000 -1000", r));
    assert(r.session == UINT32_MAX && r.sequence == UINT32_MAX && r.pitch == -1000);
    assert(parse("HELLO 12345 43", r) && r.action == Action::Hello);
    assert(!r.yaw && !r.lift && !r.roll && !r.pitch);
    assert(parse("START 12345 43", r) && r.action == Action::Takeoff);
    assert(parse("LAND 12345 43", r) && r.action == Action::Land);
    assert(parse("STOP 12345 43", r) && r.action == Action::Stop);
    assert(parse("RELEASE 12345 43", r) && r.action == Action::Release);
    assert(parse("FLIP 12345 43", r) && r.action == Action::Flip);

    const char* invalid[] = {
        "", "START", "START 1", "START 1 2 0", "START 1 2\n", "START 1 2 LAND 1 3",
        "start 1 2", "OTHER 1 2", "START 1 2x", "HELLO -1 1", "HELLO 0 1", "HELLO 1 0",
        "HELLO 01 2", "HELLO 1 +2", "HELLO 1  2", "HELLO 1 2 ", "HELLO 1 \t2",
        "HELLO 4294967296 1", "HELLO 1 4294967296", "HELLO 1 9999999999999999999999999999",
        "CTRL 1 2 0 0 0", "CTRL 1 2 0 0 0 0 0", "CTRL 1 2 0 0 0 -1001", "CTRL 1 2 1001 0 0 0",
        "CTRL 1 2 0 1.5 0 0", "CTRL 1 2 0 0 -0 0", "CTRL 1 2 0 0 0 ", "CTRL 1 2 - 0 0 0"
    };
    for (const char* packet : invalid) assert(!parse(packet, r));
    const uint8_t hidden[] = "START 1 2\0LAND 1 3";
    assert(!decode(hidden, sizeof(hidden) - 1, r));
    const uint8_t binary[21] = {'S', 'F', 'C', '1'};
    assert(!decode(binary, sizeof(binary), r));
    uint8_t oversized[MAX_PACKET_SIZE + 1];
    memset(oversized, '1', sizeof(oversized));
    assert(!decode(oversized, sizeof(oversized), r));
    assert(r.action == Action::Flip && r.session == 12345 && r.sequence == 43);

    Reply reply; reply.session = 12345; reply.sequence = 42; reply.mode = FLYING;
    reply.yaw = -120; reply.lift = 350; reply.roll = 200; reply.pitch = -200;
    reply.battery_mv = 3850; reply.altitude_mm = 500;
    char output[MAX_PACKET_SIZE + 1];
    const char* expected = "OK 12345 42 2 -120 350 200 -200 3850 500";
    assert(encode(reply, output) == strlen(expected) && strcmp(output, expected) == 0);
    reply.result = Result::NoSession;
    reply.session = reply.sequence = UINT32_MAX;
    reply.mode = FLIPPING;
    reply.yaw = reply.lift = reply.roll = reply.pitch = -1000;
    reply.battery_mv = 65535; reply.altitude_mm = -32768;
    expected = "NO_SESSION 4294967295 4294967295 6 -1000 -1000 -1000 -1000 65535 -32768";
    assert(encode(reply, output) == strlen(expected) && strcmp(output, expected) == 0);
    reply.result = Result::OldPacket;
    assert(encode(reply, output) && strncmp(output, "OLD_PACKET ", 11) == 0);
    reply.result = Result::BadState;
    assert(encode(reply, output) && strncmp(output, "BAD_STATE ", 10) == 0);
    reply.result = Result::Busy;
    assert(encode(reply, output) && strncmp(output, "BUSY ", 5) == 0);
}

int main() {
    test_text_protocol();
    ControlState state;
    Endpoint pc; pc.address = 1; pc.port = 40000;
    Endpoint stranger; stranger.address = 2; stranger.port = 40001;
    Request req; req.session = 1; req.sequence = 1;
    assert(state.accept(req, pc, 0, 1) == Result::BadState); // Während der Kalibrierung keine Verbindung zur Steuerung freigeben.
    assert(state.accept(req, pc, 10, PARKED) == Result::Ok);
    assert(state.accept(req, stranger, 15, PARKED) == Result::Busy);
    req.sequence = 2; req.action = Action::Takeoff;
    assert(state.accept(req, pc, 20, PARKED) == Result::Ok && state.takeoff);
    state.takeoff = false;
    assert(state.accept(req, pc, 30, PARKED) == Result::Ok && !state.takeoff); // Eine Paketwiederholung darf keinen erneuten Start auslösen.
    req.sequence = 3; req.action = Action::Control;
    req.yaw = 1000; req.lift = -1000; req.roll = 1000; req.pitch = -1000;
    assert(state.accept(req, pc, 40, FLYING) == Result::Ok);
    assert(state.yaw == 200 && state.lift == -500 && state.roll == 300 && state.pitch == -300);
    req.sequence = 2;
    assert(state.accept(req, pc, 200, FLYING) == Result::OldPacket);
    req.sequence = 3;
    assert(state.accept(req, pc, 240, FLYING) == Result::Ok);
    state.expire(290, FLYING); // Doppelte und ältere Pakete haben die Zeit bis zum Verbindungsabbruch nicht verlängert.
    assert(!state.connected && state.land && !state.yaw && !state.roll && !state.lift);
    req.sequence = 4; req.action = Action::Takeoff; req.yaw = req.lift = req.roll = req.pitch = 0;
    assert(state.accept(req, pc, 300, PARKED) == Result::NoSession);
    req.action = Action::Hello;
    assert(state.accept(req, pc, 310, PARKED) == Result::NoSession); // Ein abgelaufenes HELLO darf keine alte Sitzung wieder aktivieren.
    req.session = 2; req.sequence = 1;
    assert(state.accept(req, pc, 320, PARKED) == Result::Ok);
    req.action = Action::Takeoff; req.sequence = 2;
    assert(state.accept(req, pc, 330, PARKED) == Result::Ok && state.takeoff);
    req.action = Action::Land; req.sequence = 3;
    assert(state.accept(req, pc, 340, PARKED) == Result::Ok && !state.takeoff);
    req.sequence = 4;
    assert(state.accept(req, pc, 350, FLYING) == Result::Ok && state.land);
    state.land = false;
    req.sequence = 5;
    assert(state.accept(req, pc, 360, LANDING) == Result::Ok && !state.stop && !state.takeoff);
    req.action = Action::Stop; req.sequence = 6;
    assert(state.accept(req, pc, 370, FLYING) == Result::Ok && state.stop && !state.land);
    state.stop = false;
    req.action = Action::Release; req.sequence = 7;
    assert(state.accept(req, pc, 380, FLYING) == Result::Ok && !state.connected && state.land);
    ControlState parked;
    req = Request(); req.session = 3; req.sequence = 1;
    assert(parked.accept(req, pc, 0xfffffff0u, PARKED) == Result::Ok);
    req.action = Action::Takeoff; req.sequence = 2; req.roll = 1;
    assert(parked.accept(req, pc, 0xfffffff1u, PARKED) == Result::BadState && !parked.takeoff);
    req.roll = 0; req.sequence = 3;
    assert(parked.accept(req, pc, 0xfffffff2u, PARKED) == Result::Ok && parked.takeoff);
    parked.expire(0x000000ecu, PARKED); // Der Millisekundenzähler läuft nach etwa 49 Tagen über; die Differenz muss trotzdem stimmen.
    assert(!parked.connected && !parked.takeoff && !parked.land);

    ControlState acro;
    req = Request(); req.session = 4; req.sequence = 1;
    assert(acro.accept(req, pc, 0, PARKED) == Result::Ok);
    req.action = Action::Flip; req.sequence = 2;
    assert(acro.accept(req, pc, 1, PARKED) == Result::BadState && !acro.flip);
    req.sequence = 3;
    assert(acro.accept(req, pc, 2, LANDING) == Result::BadState && !acro.flip);
    req.sequence = 4;
    assert(acro.accept(req, pc, 3, FLYING) == Result::Ok && acro.flip);
    acro.flip = false;  // Die Flugsteuerung hat die Anforderung in get_command() bereits einmal entnommen.
    assert(acro.accept(req, pc, 4, FLYING) == Result::Ok && !acro.flip); // Das wiederholte Paket darf keinen zweiten Flip starten.
    req.sequence = 5;
    assert(acro.accept(req, pc, 5, FLIPPING) == Result::BadState && !acro.flip);
    req.action = Action::Control; req.sequence = 6; req.yaw = req.roll = 100;
    assert(acro.accept(req, pc, 100, FLIPPING) == Result::Ok && !acro.yaw && !acro.roll);
    req.sequence = 7;
    assert(acro.accept(req, pc, 300, FLIPPING) == Result::Ok && acro.connected); // Auch während des Flips halten neue Steuerpakete die Verbindung aufrecht.
    acro.expire(550, FLIPPING);
    assert(!acro.connected && acro.land && !acro.flip);
    acro.land = false;
    req = Request(); req.session = 5; req.sequence = 1;
    assert(acro.accept(req, pc, 551, PARKED) == Result::Ok);
    req.action = Action::Flip; req.sequence = 2;
    assert(acro.accept(req, pc, 552, FLYING) == Result::Ok && acro.flip);
    req.action = Action::Land; req.sequence = 3;
    assert(acro.accept(req, pc, 553, FLYING) == Result::Ok && acro.land && !acro.flip);
    req.action = Action::Flip; req.sequence = 4;
    assert(acro.accept(req, pc, 554, FLYING) == Result::BadState && !acro.flip); // Eine Landung hat Vorrang vor einem weiteren Flip.
    acro.land = false;
    req.sequence = 5;
    assert(acro.accept(req, pc, 555, FLYING) == Result::Ok && acro.flip);
    req.action = Action::Stop; req.sequence = 6;
    assert(acro.accept(req, pc, 556, FLYING) == Result::Ok && acro.stop && !acro.flip);
    acro.stop = false;
    req.action = Action::Flip; req.sequence = 7;
    assert(acro.accept(req, pc, 557, FLYING) == Result::Ok && acro.flip);
    acro.expire(807, FLYING);
    assert(!acro.connected && !acro.flip && acro.land); // Bei Verbindungsabbruch auch eine noch nicht ausgeführte Flip-Anforderung löschen.
    // Verzögerte erste Bestätigung: HELLO-Wiederholungen dürfen eine geparkte
    // Sitzung bei 300 ms noch nicht verlieren. Sie verlängern die Frist nicht.
    ControlState idle;
    req = Request(); req.session = 6; req.sequence = 1;
    assert(idle.accept(req, pc, 0, PARKED) == Result::Ok);
    assert(idle.accept(req, pc, 300, PARKED) == Result::Ok && idle.connected);
    idle.expire(999, PARKED);
    assert(idle.connected && !idle.land && !idle.takeoff);
    idle.expire(1000, PARKED);
    assert(!idle.connected && !idle.land);
    req.session = 7; req.sequence = 1;
    assert(idle.accept(req, pc, 1001, PARKED) == Result::Ok);
    req.action = Action::Takeoff; req.sequence = 2;
    assert(idle.accept(req, pc, 1002, PARKED) == Result::Ok && idle.takeoff);
    idle.expire(1252, PARKED);
    assert(!idle.connected && !idle.takeoff); // Ausstehender Start bleibt auf 250 ms begrenzt.
    puts("Firmware protocol, ownership, replay, limits, takeoff/landing, flip and timeout tests passed.");
}
