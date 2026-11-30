"""Tests for the standalone mower status report."""

import asyncio
import importlib.util
from types import SimpleNamespace
from pathlib import Path
import unittest
from unittest import mock


path = Path(__file__).resolve().parents[1] / "tools" / "lyfco_report.py"
spec = importlib.util.spec_from_file_location("lyfco_report", path)
reporter = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reporter)


class MowerReportTests(unittest.TestCase):
    def test_udp_search_ack_has_no_credentials(self):
        datagram = reporter.build_vsp(
            "CodeName=SearchAck&DevName=M10_1.5.4&ByName=M10"
            "&Mac=00:0E:A3:58:19:46&Mip=2`192.168.1.176"
            "&StaId=TEKE-S&StaPd=secret"
        )
        udp = mock.Mock()
        udp.recvfrom.return_value = (datagram, ("192.168.1.176", 64536))
        udp.getsockname.return_value = ("0.0.0.0", 31108)

        with mock.patch.object(reporter.socket, "socket", return_value=udp):
            result = reporter.udp_search("192.168.1.176")

        self.assertEqual(result["model"], "M10")
        self.assertEqual(result["firmware"], "M10_1.5.4")
        self.assertEqual(result["mac"], "00:0E:A3:58:19:46")
        sent = udp.sendto.call_args.args[0]
        self.assertNotIn(b"secret", sent)

    def test_reports_status_only(self):
        status = SimpleNamespace(
            model="M10",
            firmware="M10_1.5.4",
            voltage=27.25,
            runtime_hours=123,
            charge_hours=45,
            alarm_flags=(False,) * 14,
        )
        protocol = SimpleNamespace(
            LyfcoError=Exception,
            LyfcoMowerClient=mock.Mock(),
            ALARM_KEYS=tuple(f"alarm_{index}" for index in range(14)),
        )
        client = mock.Mock()
        client.async_get_status = mock.AsyncMock(return_value=status)
        client.async_close = mock.AsyncMock()
        protocol.LyfcoMowerClient.return_value = client

        with (
            mock.patch.object(reporter, "load_protocol", return_value=protocol),
            mock.patch.object(reporter, "udp_search", return_value=None),
            mock.patch("sys.stdout", new_callable=__import__("io").StringIO) as output,
        ):
            result = asyncio.run(reporter.report("192.168.1.176", 9600))

        self.assertEqual(result, 0)
        text = output.getvalue()
        self.assertIn("model: M10", text)
        self.assertIn("firmware: M10_1.5.4", text)
        self.assertIn("voltage: 27.25 V", text)
        self.assertIn("alarms: none", text)

    def test_reports_connection_failure(self):
        protocol = mock.Mock()
        protocol.LyfcoError = RuntimeError
        client = mock.Mock()
        client.async_get_status = mock.AsyncMock(
            side_effect=RuntimeError("closed by mower")
        )
        client.async_close = mock.AsyncMock()
        protocol.LyfcoMowerClient.return_value = client

        with (
            mock.patch.object(reporter, "load_protocol", return_value=protocol),
            mock.patch.object(reporter, "udp_search", return_value=None),
            mock.patch("sys.stdout", new_callable=__import__("io").StringIO) as output,
        ):
            result = asyncio.run(reporter.report("192.168.1.176", 9600))

        self.assertEqual(result, 1)
        self.assertIn("tcp_status: no", output.getvalue())
        self.assertIn("closed by mower", output.getvalue())


if __name__ == "__main__":
    unittest.main()
