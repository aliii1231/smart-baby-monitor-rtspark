from __future__ import annotations

import http.client
import json
import threading
import unittest
from http.server import HTTPServer

from tools import network_event_receiver


class NetworkEventReceiverTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        network_event_receiver._seen_sequences.clear()
        cls.server = HTTPServer(("127.0.0.1", 0),
                                network_event_receiver.EventHandler)
        cls.thread = threading.Thread(target=cls.server.serve_forever,
                                      daemon=True)
        cls.thread.start()
        cls.port = cls.server.server_address[1]

    @classmethod
    def tearDownClass(cls) -> None:
        cls.server.shutdown()
        cls.server.server_close()
        cls.thread.join(timeout=2.0)

    def post(self, body: bytes, path: str = "/events") -> int:
        connection = http.client.HTTPConnection("127.0.0.1", self.port,
                                                timeout=2.0)
        connection.request("POST", path, body=body,
                           headers={"Content-Length": str(len(body))})
        response = connection.getresponse()
        status = response.status
        response.read()
        connection.close()
        return status

    def test_valid_event_and_duplicate_both_receive_success(self) -> None:
        body = json.dumps({
            "sequence": 23,
            "timestamp_ticks": 1000,
            "type": 6,
            "value": 4,
        }).encode()
        self.assertEqual(204, self.post(body))
        self.assertEqual(204, self.post(body))

    def test_receiver_rejects_bad_path_json_and_oversize_body(self) -> None:
        self.assertEqual(404, self.post(b"{}", "/wrong"))
        self.assertEqual(400, self.post(b"not-json"))
        self.assertEqual(413, self.post(b"x" * 257))


if __name__ == "__main__":
    unittest.main()
