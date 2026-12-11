// Windows-Terminalsteuerung. Das Textprotokoll wird mit der Firmware geteilt.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <windows.h>
#include <wincrypt.h>
#include <conio.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include "../src/pc_comm/control_protocol.hpp"

using namespace pc_control;
using Keys = std::array<bool, 256>;
constexpr uint32_t SEND_PERIOD_MS = 20;

Request target_axes(const Keys& keys) {
    Request r;
    r.yaw = 120 * (int(keys['E'] || keys[VK_RIGHT]) - int(keys['Q'] || keys[VK_LEFT]));
    r.lift = 350 * (int(keys[VK_UP]) - int(keys[VK_DOWN]));
    r.roll = 200 * (int(keys['D']) - int(keys['A']));
    r.pitch = 200 * (int(keys['S']) - int(keys['W']));
    return r;
}

int16_t ramp(int16_t old, int16_t target, uint32_t dt_ms) {
    const float step = 2.0f * std::min(dt_ms, uint32_t(50));
    return int16_t(std::round(std::max(old - step, std::min(float(target), old + step))));
}

Action key_action(const Keys& keys, const Keys& previous) {
    const int codes[] = {VK_ESCAPE, VK_SPACE, 'X', VK_RETURN, 'F'};
    const Action actions[] = {Action::Stop, Action::Land, Action::Release, Action::Takeoff, Action::Flip};
    for (unsigned i = 0; i < 5; ++i)
        if (keys[codes[i]] && !previous[codes[i]]) return actions[i];
    return Action::None;
}

class Client {
public:
    SOCKET sock = INVALID_SOCKET;
    Reply status;
    Request pending;
    bool confirmed = false;
    uint32_t sent_sequence = 0, last_ack = 0, last_send = 0, started = 0, session = 0;
    std::string message = "Nicht verbunden";

    ~Client() { close(); }
    bool connected() const { return sock != INVALID_SOCKET && confirmed; }
    void close(const std::string& reason = "Getrennt") {
        if (sock != INVALID_SOCKET) closesocket(sock);
        sock = INVALID_SOCKET;
        confirmed = false;
        pending.action = Action::None;
        message = reason;
    }

    bool open(uint32_t now, const char* ip = "192.168.4.1", uint16_t port = 3333) {
        if (sock != INVALID_SOCKET) return false;
        HCRYPTPROV provider = 0;
        if (!CryptAcquireContext(&provider, nullptr, nullptr, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT)) return false;
        bool random_ok = CryptGenRandom(provider, sizeof(session), reinterpret_cast<BYTE*>(&session)) != 0;
        CryptReleaseContext(provider, 0);
        if (!random_ok) return false;
        if (!session) session = 1;
        sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        address.sin_addr.s_addr = inet_addr(ip);
        u_long nonblocking = 1;
        if (sock == INVALID_SOCKET || address.sin_addr.s_addr == INADDR_NONE ||
            connect(sock, reinterpret_cast<sockaddr*>(&address), sizeof(address)) == SOCKET_ERROR ||
            ioctlsocket(sock, FIONBIO, &nonblocking) == SOCKET_ERROR) {
            close("UDP konnte nicht vorbereitet werden.");
            return false;
        }
        status = Reply();
        pending = Request();
        pending.action = Action::Hello;
        pending.sequence = 1;
        confirmed = false;
        sent_sequence = 0;
        started = last_ack = now;
        last_send = now - SEND_PERIOD_MS;
        message = "Verbinde ... Drohne muss geparkt sein";
        return true;
    }

    bool request(Action action, uint32_t now) {
        if (!connected() || pending.action == Action::Stop) return false;
        if (action == pending.action && (action == Action::Land || action == Action::Release)) return true;
        if (action == Action::Takeoff || action == Action::Flip) {
            const uint8_t required = action == Action::Takeoff ? PARKED : FLYING;
            if (pending.action != Action::None || status.mode != required || uint32_t(now - last_ack) >= TIMEOUT_MS)
                return false;
        }
        if (action == Action::None || action == Action::Hello || action == Action::Control) return false;
        if (sent_sequence == UINT32_MAX) { close("Paketnummer aufgebraucht."); return false; }
        pending = Request();
        pending.action = action;
        pending.sequence = sent_sequence + 1;
        return true;
    }

    void tick(uint32_t now, Request axes = Request()) {
        if (sock == INVALID_SOCKET) return;
        // Empfang begrenzen, damit die Tastatur auch bei vielen Paketen bedienbar bleibt.
        for (unsigned i = 0; i < 32; ++i) {
            uint8_t bytes[MAX_PACKET_SIZE + 1];
            const int count = recv(sock, reinterpret_cast<char*>(bytes), sizeof(bytes), 0);
            if (count == SOCKET_ERROR) {
                int error = WSAGetLastError();
                if (error == WSAEWOULDBLOCK) break;
                if (error == WSAEMSGSIZE) continue;
                close("UDP-Empfangsfehler " + std::to_string(error));
                return;
            }
            Reply reply;
            if (!decode(bytes, count, reply) || reply.session != session ||
                reply.sequence <= status.sequence || reply.sequence > sent_sequence || reply.result == Result::OldPacket)
                continue;
            if (reply.result == Result::NoSession) { close("Drohne hat die Sitzung beendet."); return; }
            const bool matches = pending.action != Action::None && reply.sequence == pending.sequence;
            if (pending.action != Action::None && !matches && reply.result != Result::Ok) continue;
            if (!confirmed && (reply.result == Result::Busy || reply.result == Result::BadState)) continue;
            if (reply.result == Result::Ok) {
                if (matches && pending.action == Action::Release) { close("Getrennt; Landung angefordert."); return; }
                message = "Verbunden";
            } else if (reply.result == Result::BadState && matches) {
                message = "Befehl im aktuellen Zustand abgelehnt";
            } else {
                close("Sitzung abgelehnt.");
                return;
            }
            status = reply;
            last_ack = now;
            confirmed = true;
            if (matches) pending.action = Action::None;
        }
        const bool idle = status.mode == PARKED && pending.action != Action::Takeoff;
        const uint32_t timeout = idle ? PARK_TIMEOUT_MS : TIMEOUT_MS;
        if (connected() && uint32_t(now - last_ack) >= timeout) {
            close("Verbindung verloren, keine neue Antwort.");
            return;
        }
        if (!confirmed && uint32_t(now - started) >= 5000) { close("Keine Verbindung nach 5 s."); return; }
        if (uint32_t(now - last_send) < SEND_PERIOD_MS) return;
        Request packet = pending;
        if (pending.action == Action::None) {
            if (sent_sequence == UINT32_MAX) { close("Paketnummer aufgebraucht."); return; }
            packet = status.mode == FLYING ? axes : Request();
            packet.action = Action::Control;
            packet.sequence = sent_sequence + 1;
        }
        packet.session = session;
        char text[MAX_PACKET_SIZE + 1];
        size_t length = encode(packet, text);
        if (!length || send(sock, text, int(length), 0) != int(length)) {
            close("UDP-Sendefehler.");
            return;
        }
        sent_sequence = packet.sequence;
        last_send = now;
    }
};

Keys read_keys(HWND terminal) {
    Keys keys{};
    if (GetForegroundWindow() != terminal) return keys;
    // Eingaben nicht nach dem Ende an die Shell weiterreichen.
    while (_kbhit()) _getwch();
    const int codes[] = {'W', 'A', 'S', 'D', 'Q', 'E', 'F', 'X',
                         VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_SPACE, VK_ESCAPE};
    for (int code : codes) keys[code] = (GetAsyncKeyState(code) & 0x8000) != 0;
    return keys;
}

#ifndef STAMPFLY_CONTROLLER_TEST
volatile LONG stopping = 0;
BOOL WINAPI console_event(DWORD event) {
    if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) return FALSE;
    InterlockedExchange(&stopping, 1);
    return TRUE;
}

int main() {
    std::puts("StampFly - Terminalsteuerung\n"
              "W/S vor/zurueck, A/D seitlich, Pfeile links/rechts (Q/E) drehen, Pfeile hoch/runter Hoehe.\n"
              "Enter starten, F Flip, Leertaste landen, Esc NOT-AUS, X oder Strg+C beenden.\n"
              "NOT-AUS stoppt die Motoren sofort. Terminal aktiv halten. Fensterwechsel fordert Landung an.\n"
              "Ab dem Start keine weiteren Ausgaben.");
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) { std::puts("Winsock konnte nicht starten."); return 1; }
    int result = 0;
    {
        Client client;
        HWND terminal = GetForegroundWindow();
        Keys previous = read_keys(terminal);
        Request axes;
        uint32_t last = GetTickCount();
        bool was_focused = true, quiet = false, announced = false;
        SetConsoleCtrlHandler(console_event, TRUE);
        if (!client.open(last)) std::puts("Verbindung konnte nicht vorbereitet werden.");
        while (client.sock != INVALID_SOCKET && !InterlockedCompareExchange(&stopping, 0, 0)) {
            const uint32_t now = GetTickCount();
            const bool focused = GetForegroundWindow() == terminal;
            Keys keys = read_keys(terminal);
            if (!focused && was_focused) client.request(Action::Land, now);
            was_focused = focused;
            Action action = key_action(keys, previous);
            previous = keys;
            if (action != Action::None) {
                bool accepted = client.request(action, now);
                quiet = quiet || (accepted && action == Action::Takeoff);
                if (action == Action::Release) break;
            }
            const bool flying = client.connected() && client.status.mode == FLYING;
            quiet = quiet || flying;
            Request target = focused && flying ? target_axes(keys) : Request();
            axes.yaw = ramp(axes.yaw, target.yaw, now - last);
            axes.lift = ramp(axes.lift, target.lift, now - last);
            axes.roll = ramp(axes.roll, target.roll, now - last);
            axes.pitch = ramp(axes.pitch, target.pitch, now - last);
            last = now;
            client.tick(now, axes);
            if (client.connected() && !announced) {
                if (!quiet) std::puts("Verbunden. Enter startet.");
                announced = true;
            }
            Sleep(5);
        }
        if (client.sock == INVALID_SOCKET) {
            if (!quiet) std::puts(client.message.c_str());
            result = 1;
        }
        client.request(Action::Release, GetTickCount());
        uint32_t end = GetTickCount();
        while (client.sock != INVALID_SOCKET && uint32_t(GetTickCount() - end) < 300) {
            client.tick(GetTickCount());
            Sleep(5);
        }
        SetConsoleCtrlHandler(console_event, FALSE);
    }
    WSACleanup();
    return result;
}
#endif
