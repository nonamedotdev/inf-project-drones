"""Verzögerte Statusantworten ohne Drohne und ohne echte Wartezeiten nachstellen."""

from collections import deque
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from controller import ControlClient
from protocol import Action


class TestSocket:
    """UDP-Socket mit gezielt zurückgehaltenen Antworten für den Zeitablauftest."""
    def __init__(self):
        self.replies = deque()
        self.sent = []

    def connect(self, address):
        pass

    def setblocking(self, value):
        pass

    def send(self, packet):
        self.sent.append(packet)
        return len(packet)

    def recv(self, size):
        if not self.replies:
            raise BlockingIOError
        return self.replies.popleft()

    def close(self):
        pass


class ConnectionTimingTests(unittest.TestCase):
    def setUp(self):
        self.now = 100.0
        self.sock = TestSocket()
        self.clock_patch = patch("controller.time.monotonic", side_effect=lambda: self.now)
        self.socket_patch = patch("controller.socket.socket", return_value=self.sock)
        self.clock_patch.start()
        self.socket_patch.start()
        self.addCleanup(self.clock_patch.stop)
        self.addCleanup(self.socket_patch.stop)
        self.client = ControlClient()
        self.addCleanup(self.client.close)
        self.client.connect()
        self.client.tick()

    def reply(self, mode=3):
        text = f"OK {self.client.session} {self.client.sent_sequence} {mode} 0 0 0 0 3800 0"
        self.sock.replies.append(text.encode("ascii"))

    def establish(self, mode=3):
        self.now += 0.02
        self.reply(mode)
        self.client.tick()
        self.assertTrue(self.client.connected)

    def test_idle_300ms_reply_gap_keeps_connection_and_recovers(self):
        """Eine kurze Antwortpause im Parkmodus darf die Sitzung nicht sofort beenden."""
        self.establish()
        self.now += 0.3
        self.client.tick()
        self.assertTrue(self.client.connected, self.client.message)
        self.now += 0.02
        self.reply()
        self.client.tick()
        self.assertTrue(self.client.connected)

    def test_delayed_first_ack_can_establish_idle_connection(self):
        """Die erste HELLO-Bestätigung darf bei einer kurzen Funkpause verzögert eintreffen."""
        self.now += 0.3
        self.reply()
        self.client.tick()
        self.assertTrue(self.client.connected)
        self.assertIsNone(self.client.pending)

    def test_idle_heartbeat_continues_while_answers_are_delayed(self):
        """Während der Parktoleranz weiterhin neue neutrale Steuerpakete senden."""
        self.establish()
        previous = self.client.sent_sequence
        self.now += 0.3
        self.client.tick((0, 0, 200, 200))
        self.assertGreater(self.client.sent_sequence, previous)
        self.assertTrue(self.client.connected)
        expected = f"CTRL {self.client.session} {self.client.sent_sequence} 0 0 0 0"
        self.assertEqual(self.sock.sent[-1], expected.encode("ascii"))

    def test_flight_reply_gap_still_disconnects_at_250ms(self):
        """Die strengere Überwachung während des Flugs bleibt bestehen."""
        self.establish(mode=2)
        self.now += 0.251
        self.client.tick()
        self.assertFalse(self.client.connected)

    def test_pending_takeoff_has_no_idle_grace(self):
        """Nach einer Startanforderung darf die Parktoleranz nicht mehr gelten."""
        self.establish()
        self.assertTrue(self.client.request(Action.TAKEOFF))
        self.now += 0.251
        self.client.tick()
        self.assertFalse(self.client.connected)

    def test_stale_park_status_does_not_allow_takeoff(self):
        """Länger verbundener Parkmodus gibt keinen Start mit veralteter Rückmeldung frei."""
        self.establish()
        self.now += 0.3
        self.assertFalse(self.client.request(Action.TAKEOFF))

    def test_idle_disconnects_after_one_second_without_replies(self):
        """Auch der Parkmodus darf bei dauerhaft fehlenden Antworten nicht verbunden bleiben."""
        self.establish()
        self.now += 1.001
        self.client.tick()
        self.assertFalse(self.client.connected)
        self.assertIn("1000 ms", self.client.message)


if __name__ == "__main__":
    unittest.main()
