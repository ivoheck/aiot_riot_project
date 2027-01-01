import asyncio
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import aiocoap

from app.coap import GYRO_SAMPLE, GyroResource


class GyroResourceTests(unittest.TestCase):
    def setUp(self):
        self.resource = GyroResource()

    def _request(self, message_type):
        return SimpleNamespace(
            mtype=message_type,
            payload=GYRO_SAMPLE.pack(1, 0, 0, 0),
            remote=SimpleNamespace(hostinfo="[::1]:5683"),
        )

    def _render(self, message_type):
        with patch("app.coap.state.on_node_request"), patch(
            "app.coap.state.on_gyro_sample"
        ):
            return asyncio.run(self.resource.render_post(self._request(message_type)))

    def test_non_confirmable_gyro_does_not_send_success_response(self):
        response = self._render(aiocoap.NON)

        self.assertEqual(response.code, aiocoap.CHANGED)
        self.assertEqual(response.opt.no_response, 0x02)

    def test_confirmable_gyro_keeps_success_response(self):
        response = self._render(aiocoap.CON)

        self.assertEqual(response.code, aiocoap.CHANGED)
        self.assertIsNone(response.opt.no_response)


if __name__ == "__main__":
    unittest.main()
