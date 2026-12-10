"""Lokale UDP-Integrationstests; alle Pakete gehen an einen Testserver, nie an eine echte Drohne."""

import socket
from contextlib import redirect_stdout
from io import StringIO
import struct
import sys
import threading
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from controller import ControlClient, normalize_key, press_key, probe, ramp_axes, target_axes
from protocol import Action, REPLY, REQUEST, Result, pack_request, unpack_reply


class ProtocolTests(unittest.TestCase):
    """Paketformat, Tastenabbildung und Eingaberampen ohne Netzwerk prüfen."""
    def test_wire_format_and_validation(self):
        """Bytes mit einem festen Referenzpaket vergleichen und ungültige Antworten ablehnen."""
        data = pack_request(0x12345678, 42, (-120, 350, 200, -200))
        self.assertEqual(data.hex(), "53464331785634122a00000088ff5e01c80038ff01")
        for invalid in (b"", b"SFA1", bytes(26), b"SFA1" + bytes(22)):
            with self.assertRaises(ValueError):
                unpack_reply(invalid)
        with self.assertRaises(ValueError):
            pack_request(1, 1, (1001, 0, 0, 0))

    def test_key_state_and_ramp(self):
        """Kombinationen und Gegentasten sowie begrenzte Übergänge der Achsen prüfen."""
        self.assertEqual(target_axes({"w", "a", "e", "Up"}), (120, 350, -200, -200))
        self.assertEqual(target_axes({"w", "s", "a", "d", "q", "e", "Up", "Down"}), (0, 0, 0, 0))
        self.assertEqual(ramp_axes((0, 0, 0, 0), (120, 350, 200, -200), 0.02), (40, 40, 40, -40))
        self.assertEqual(ramp_axes((40, 40, 40, -40), (0, 0, 0, 0), 0.02), (0, 0, 0, 0))

    def test_arrow_keys_rotate_without_increasing_alias_speed(self):
        """Seitliche Pfeiltasten und Q/E prüfen; gleichgerichtete Doppeltasten dürfen nicht schneller drehen."""
        self.assertEqual(target_axes({"Left"}), (-120, 0, 0, 0))
        self.assertEqual(target_axes({"Right"}), (120, 0, 0, 0))
        self.assertEqual(target_axes({"Right", "e"}), (120, 0, 0, 0))
        self.assertEqual(target_axes({"Left", "Right"}), (0, 0, 0, 0))
        self.assertEqual(target_axes({"q", "Right"}), (0, 0, 0, 0))

    def test_flip_key_is_one_shot_until_release(self):
        """Gedrücktes F darf auch bei vielen Wiederholungsereignissen nur eine Flip-Anforderung erzeugen."""
        keys = set()
        self.assertIsNone(press_key(keys, "Right"))
        self.assertEqual(press_key(keys, "f"), Action.FLIP)
        for _ in range(50):
            self.assertIsNone(press_key(keys, "F"))
        self.assertEqual(target_axes(keys), (120, 0, 0, 0))
        keys.discard(normalize_key("F"))
        self.assertEqual(press_key(keys, "F"), Action.FLIP)
        self.assertEqual(press_key(keys, "space"), Action.LAND)
        self.assertEqual(pack_request(1, 1, action=Action.FLIP)[20], 6)


class UdpTests(unittest.TestCase):
    """Echten UDP-Client ausschließlich gegen einen lokalen Testserver betreiben."""
    def setUp(self):
        """Lokalen Server auf einem freien Port starten und einen frischen Client anlegen."""
        self.server = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.server.bind(("127.0.0.1", 0))
        self.server.settimeout(0.02)
        self.requests = []
        self.silent = False
        self.stop_answers_after = None
        self.halt = threading.Event()
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()
        self.client = ControlClient(*self.server.getsockname())
        self.client.connect()

    def tearDown(self):
        """Nach dem Test Socket und Server-Thread zuverlässig beenden."""
        self.client.close()
        self.halt.set()
        self.thread.join(1)
        self.server.close()

    def serve(self):
        """Minimale Testgegenstelle für Statusantworten und absichtlich gestörte Kommunikation."""
        mode = 3
        while not self.halt.is_set():
            try:
                data, address = self.server.recvfrom(128)
            except socket.timeout:
                continue
            magic, session, sequence, yaw, lift, roll, pitch, action = REQUEST.unpack(data)
            self.requests.append((sequence, action, yaw, lift, roll, pitch))
            if self.silent or (self.stop_answers_after is not None and time.monotonic() >= self.stop_answers_after):
                continue
            if action == Action.TAKEOFF:
                mode = 2
            elif action == Action.FLIP:
                mode = 6
            elif action in (Action.LAND, Action.RELEASE):
                mode = 5 if mode in (2, 6) else mode
            elif action == Action.STOP:
                mode = 3
            values = (yaw, lift, roll, pitch) if mode == 2 else (0, 0, 0, 0)
            reply = REPLY.pack(b"SFA1", session, sequence, Result.OK, mode, *values, 3850, 500)
            # Fehlerhafte Nachrichten dürfen die Sitzung weder stören noch herstellen.
            self.server.sendto(b"bad", address)
            self.server.sendto(reply, address)

    def until(self, condition, axes=(0, 0, 0, 0), timeout=1):
        """Client bis zur erwarteten Bedingung aktualisieren; bei Zeitüberschreitung den Test abbrechen."""
        deadline = time.monotonic() + timeout
        while not condition() and time.monotonic() < deadline:
            self.client.tick(axes)
            time.sleep(0.003)
        self.assertTrue(condition(), self.client.message)

    def test_handshake_takeoff_axes_landing_and_release(self):
        """Verbindung, ausdrücklichen Start, Achsenübernahme, Landung und Freigabe durchlaufen."""
        self.until(lambda: self.client.connected)
        self.assertEqual(self.client.status.mode, 3)
        self.assertTrue(self.client.request(Action.TAKEOFF))
        self.until(lambda: self.client.status.mode == 2 and self.client.pending is None)
        self.until(lambda: self.client.status.roll == 200, axes=(120, 350, 200, -200))
        self.assertTrue(self.client.request(Action.LAND))
        self.until(lambda: self.client.status.mode == 5)
        self.assertFalse(self.client.request(Action.TAKEOFF))
        self.client.request(Action.RELEASE)
        self.until(lambda: self.client.sock is None)
        self.assertIn(Action.RELEASE, [r[1] for r in self.requests])

    def test_ack_loss_stops_stream_and_requires_explicit_reconnect(self):
        """Ohne Antworten muss der Client das Senden beenden und eine erneute Verbindung verlangen."""
        self.until(lambda: self.client.connected)
        self.silent = True
        self.until(lambda: self.client.sock is None, axes=(100, 350, 200, 200), timeout=2)
        self.assertFalse(self.client.connected)
        self.assertIn("Verbindung verloren", self.client.message)
        self.assertNotIn(Action.TAKEOFF, [r[1] for r in self.requests])

    def test_probe_holds_connection_without_takeoff(self):
        """Die Diagnose prüft mehrere Pakete und meldet erst danach Erfolg, ohne zu starten."""
        output = StringIO()
        with redirect_stdout(output):
            probe(*self.server.getsockname(), duration=0.1)
        self.assertIn("gehalten", output.getvalue())
        self.assertGreater(len(self.requests), 3)
        self.assertNotIn(Action.TAKEOFF, [r[1] for r in self.requests])

    def test_probe_detects_loss_after_initial_connection(self):
        """Ein erfolgreicher Anfang darf einen späteren Verbindungsabbruch nicht verdecken."""
        self.stop_answers_after = time.monotonic() + 0.1
        output = StringIO()
        with redirect_stdout(output), self.assertRaisesRegex(RuntimeError, "Verbindung verloren"):
            probe(*self.server.getsockname(), duration=1.5)
        self.assertNotIn("gehalten", output.getvalue())

    def test_flip_in_flight_only_and_landing_during_flip(self):
        """Flip nur im normalen Flug zulassen und eine Landung aus dem Flip-Zustand prüfen."""
        self.assertFalse(self.client.request(Action.FLIP))
        self.until(lambda: self.client.connected)
        self.assertFalse(self.client.request(Action.FLIP))  # Drohne ist geparkt.
        self.client.request(Action.TAKEOFF)
        self.assertFalse(self.client.request(Action.FLIP))  # Startanforderung wartet noch auf Bestätigung.
        self.until(lambda: self.client.status.mode == 2 and self.client.pending is None)
        self.assertTrue(self.client.request(Action.FLIP))
        self.assertFalse(self.client.request(Action.FLIP))  # Eine noch nicht bestätigte Flip-Anforderung darf nicht ersetzt werden.
        self.until(lambda: self.client.status.mode == 6 and self.client.pending is None)
        self.assertFalse(self.client.request(Action.FLIP))
        self.client.request(Action.LAND)
        self.until(lambda: self.client.status.mode == 5)
        self.assertFalse(self.client.request(Action.FLIP))
        self.assertIn(Action.FLIP, [r[1] for r in self.requests])

    def test_flip_retries_keep_sequence_and_stop_supersedes(self):
        """Wiederholte Flip-Anfragen behalten ihre Nummer; ein Motorstopp muss sie ersetzen können."""
        self.until(lambda: self.client.connected)
        self.client.request(Action.TAKEOFF)
        self.until(lambda: self.client.status.mode == 2 and self.client.pending is None)
        self.silent = True
        self.assertTrue(self.client.request(Action.FLIP))
        end = time.monotonic() + 0.09
        while time.monotonic() < end:
            self.client.tick()
            time.sleep(0.003)
        flips = [r for r in self.requests if r[1] == Action.FLIP]
        self.assertGreaterEqual(len(flips), 2)
        self.assertEqual(len({r[0] for r in flips}), 1)
        self.assertTrue(self.client.request(Action.STOP))
        self.silent = False
        self.until(lambda: self.client.pending is None and self.client.status.mode == 3)

    def test_action_retransmission_uses_same_sequence(self):
        """Befehlswiederholung und Ersetzen einer Startanforderung durch Landen prüfen."""
        self.until(lambda: self.client.connected)
        self.silent = True
        self.assertTrue(self.client.request(Action.TAKEOFF))
        end = time.monotonic() + 0.09
        while time.monotonic() < end:
            self.client.tick()
            time.sleep(0.003)
        starts = [r for r in self.requests if r[1] == Action.TAKEOFF]
        self.assertGreaterEqual(len(starts), 2)
        self.assertEqual(len({r[0] for r in starts}), 1)
        # Eine Landung ersetzt eine ausstehende Startanforderung; sie schaltet keinen Flugmodus um.
        self.client.request(Action.LAND)
        self.silent = False
        self.until(lambda: self.client.pending is None)


if __name__ == "__main__":
    unittest.main()
