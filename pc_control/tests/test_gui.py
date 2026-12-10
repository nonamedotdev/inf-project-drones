"""Echte Tk-Fensterelemente in einem unsichtbaren Fenster prüfen; ohne Drohne und Netzwerkzugriff."""

import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from controller import ControlClient, run_gui
from protocol import Action, REPLY, REQUEST, Result


def destroy_test_window(root):
    """Nach root.quit() verbliebene Tk-Zeitgeber vor dem nächsten Fenstertest löschen."""
    for callback in root.tk.call("after", "info"):
        root.after_cancel(callback)
    root.destroy()


class GuiTests(unittest.TestCase):
    """Aufbau des echten Fensters prüfen, ohne eine Drohne zu verbinden."""
    def test_window_builds_and_updates_without_connection(self):
        """Fenster unsichtbar aufbauen und auf fehlende Bedienelemente sowie Rückruffehler prüfen."""
        try:
            import tkinter as tk
        except ImportError:
            self.skipTest("Tkinter nicht installiert")
        try:
            root = tk.Tk()
        except tk.TclError as error:
            self.skipTest(f"Keine grafische Sitzung: {error}")
        root.withdraw()
        errors, labels = [], []
        root.report_callback_exception = lambda *error: errors.append(error)

        def inspect():
            """Nach einigen Fensterzyklen die Texte der Bedienelemente sammeln und die Ereignisschleife beenden."""
            def visit(widget):
                """Alle untergeordneten Fensterelemente nach Beschriftungen durchsuchen."""
                if "text" in widget.keys():
                    labels.append(widget.cget("text"))
                for child in widget.winfo_children():
                    visit(child)
            visit(root)
            root.quit()

        root.after(100, inspect)
        try:
            with patch("tkinter.Tk", return_value=root):
                run_gui("127.0.0.1", 3333)
            self.assertFalse(errors, errors)
            for label in ("Verbinden", "Starten", "Landen", "NOT-AUS"):
                self.assertIn(label, labels)
        finally:
            destroy_test_window(root)

    def test_connect_then_takeoff_keeps_session(self):
        """Die echten Schaltflächen Verbinden und Starten mit einer lokalen Socket-Nachbildung bedienen."""
        try:
            import tkinter as tk
            root = tk.Tk()
        except (ImportError, tk.TclError) as error:
            self.skipTest(f"Keine grafische Sitzung: {error}")
        root.withdraw()
        root.focus_displayof = lambda: root
        errors, clients = [], []
        root.report_callback_exception = lambda *error: errors.append(error)

        class Socket:
            """Antwortet ausschließlich im Test; es wird kein Netzwerk-Socket geöffnet."""
            def __init__(self):
                self.replies = []
                self.mode = 3

            def connect(self, address):
                pass

            def setblocking(self, value):
                pass

            def send(self, packet):
                _, session, sequence, *values = REQUEST.unpack(packet)
                if values[-1] == Action.TAKEOFF:
                    self.mode = 2
                self.replies.append(REPLY.pack(b"SFA1", session, sequence, Result.OK,
                                               self.mode, 0, 0, 0, 0, 3800, 0))
                return len(packet)

            def recv(self, size):
                if not self.replies:
                    raise BlockingIOError
                return self.replies.pop(0)

            def close(self):
                pass

        def create_client(*args):
            client = ControlClient(*args)
            clients.append(client)
            return client

        stage = 0
        def advance():
            nonlocal stage
            buttons = {widget.cget("text"): widget for widget in root.winfo_children()[0].winfo_children()
                       if widget.winfo_class() in ("TButton", "Button")}
            client = clients[0]
            if stage == 0:
                buttons["Verbinden"].invoke()
                stage = 1
            elif stage == 1 and str(buttons["Starten"].cget("state")) == "normal":
                self.assertEqual(str(buttons["Verbinden"].cget("state")), "disabled")
                buttons["Starten"].invoke()
                stage = 2
            elif stage == 2 and client.status and client.status.mode == 2 and client.pending is None:
                self.assertTrue(client.connected, client.message)
                self.assertEqual(str(buttons["Verbinden"].cget("state")), "disabled")
                stage = 3
                root.quit()
                return
            root.after(10, advance)

        root.after(20, advance)
        root.after(2000, root.quit)
        try:
            with patch("tkinter.Tk", return_value=root), patch("controller.ControlClient", side_effect=create_client), \
                    patch("controller.socket.socket", return_value=Socket()):
                run_gui("127.0.0.1", 3333)
            self.assertFalse(errors, errors)
            self.assertEqual(stage, 3, clients[0].message)
        finally:
            for client in clients:
                client.close()
            destroy_test_window(root)


if __name__ == "__main__":
    unittest.main()
