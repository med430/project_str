import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "python"))

from dashboard import DashboardState
from rtbus import ev


class RecordingPublisher:
    def __init__(self):
        self.messages = []

    def publish(self, msg_type, payload):
        self.messages.append((msg_type, payload))
        return len(self.messages)


class DashboardStateTests(unittest.TestCase):
    def setUp(self):
        self.state = DashboardState()
        self.publisher = RecordingPublisher()
        self.state.publisher = self.publisher

    def test_received_updates_and_decisions_appear_in_snapshot(self):
        self.state.receive({
            "type": ev.FLIGHT_UPDATED,
            "payload": {"id": "TU701", "delay_min": 25, "status": "DELAYED"},
        })
        self.state.receive({
            "type": ev.GATE_UPDATED,
            "payload": {"id": "G12", "state": "DOWN", "flight": ""},
        })
        self.state.receive({
            "type": ev.GATES_STATE,
            "payload": {"G12": "DOWN", "G15": "FREE", "G18": "TU702"},
        })
        self.state.receive({
            "type": ev.QUEUE_UPDATE,
            "payload": {"zone": "security", "people": 150},
        })
        self.state.receive({
            "type": ev.DECISION,
            "origin": "decision",
            "payload": {"flight": "TU701", "action": "HOLD_CONNECTION", "e2e_ms": 82.5},
        })

        snapshot = self.state.snapshot()
        flights = {flight["id"]: flight for flight in snapshot["flights"]}
        gates = {gate["id"]: gate for gate in snapshot["gates"]}
        self.assertEqual(flights["TU701"]["status"], "DELAYED")
        self.assertEqual(gates["G12"]["state"], "DOWN")
        self.assertEqual(gates["G18"]["state"], "BUSY")
        self.assertEqual(gates["G18"]["flight"], "TU702")
        self.assertEqual(snapshot["queue_people"], 150)
        self.assertEqual(snapshot["average_e2e_ms"], 82.5)
        self.assertEqual(snapshot["decisions"][0]["payload"]["flight"], "TU701")
        self.assertTrue(snapshot["broker_connected"])

    def test_only_valid_demo_events_are_published(self):
        event_id = self.state.send_event(ev.DELAY_REPORTED, {"flight": "TU701", "delay_min": 25})
        self.assertEqual(event_id, 1)
        self.assertEqual(
            self.publisher.messages[-1],
            (ev.DELAY_REPORTED, {"flight": "TU701", "delay_min": 25}),
        )

        with self.assertRaises(ValueError):
            self.state.send_event(ev.DELAY_REPORTED, {"flight": "unknown", "delay_min": 25})
        with self.assertRaises(ValueError):
            self.state.send_event(ev.QUEUE_UPDATE, {"people": -1})
        with self.assertRaises(ValueError):
            self.state.send_event("ARBITRARY_EVENT", {})
        self.assertEqual(len(self.publisher.messages), 1)


if __name__ == "__main__":
    unittest.main()
