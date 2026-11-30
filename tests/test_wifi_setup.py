"""Tests for provisioning password handling."""

import importlib.util
import io
from pathlib import Path
import subprocess
import unittest
from unittest import mock


path = Path(__file__).resolve().parents[1] / "tools" / "lyfco_wifi_setup.py"
spec = importlib.util.spec_from_file_location("lyfco_wifi_setup", path)
wifi_setup = importlib.util.module_from_spec(spec)
spec.loader.exec_module(wifi_setup)


class KeychainPasswordTests(unittest.TestCase):
    @mock.patch.object(wifi_setup.platform, "system", return_value="Darwin")
    @mock.patch.object(wifi_setup.subprocess, "run")
    def test_reads_password_without_putting_it_in_arguments(self, run, system):
        run.return_value.stdout = "example-secret\n"

        self.assertEqual(wifi_setup.keychain_wifi_password("TEKE-S"), "example-secret")
        self.assertEqual(
            run.call_args.args[0],
            [
                "security",
                "find-generic-password",
                "-a",
                "TEKE-S",
                "-w",
            ],
        )
        self.assertTrue(run.call_args.kwargs["capture_output"])
        self.assertEqual(run.call_args.kwargs["timeout"], 5)

    @mock.patch.object(wifi_setup.platform, "system", return_value="Darwin")
    @mock.patch.object(wifi_setup.subprocess, "run")
    def test_surfaces_keychain_error(self, run, system):
        run.side_effect = subprocess.CalledProcessError(1, "security", stderr="denied")

        with self.assertRaisesRegex(wifi_setup.SetupError, "denied"):
            wifi_setup.keychain_wifi_password("TEKE-S")

    def test_acknowledgement_does_not_print_credentials(self):
        args = wifi_setup.make_parser().parse_args(
            [
                "configure",
                "--ssid",
                "TEKE-S",
                "--ap-ssid",
                "MiotLinkAp_TEST",
                "--password-from-keychain",
                "--yes",
            ]
        )
        udp = mock.Mock()
        udp.getsockname.return_value = ("0.0.0.0", 30000)
        fields = wifi_setup.parse_fields("Mac=AA:BB:CC:DD:EE:FF")
        output = io.StringIO()
        with (
            mock.patch.object(wifi_setup, "keychain_wifi_password", return_value="example-secret"),
            mock.patch.object(wifi_setup, "drain_socket"),
            mock.patch.object(wifi_setup, "send_request") as send,
            mock.patch.object(
                wifi_setup,
                "wait_for",
                return_value=("CodeName=SetWifiAck&StaPd=example-secret", ("192.168.4.1", 64536)),
            ),
            mock.patch("builtins.input", return_value="CONFIGURE") as confirm,
            mock.patch("sys.stdout", output),
        ):
            wifi_setup.configure(udp, fields, args)
        self.assertIn("StaPd=example-secret", send.call_args.args[1])
        self.assertNotIn("example-secret", output.getvalue())
        confirm.assert_not_called()


if __name__ == "__main__":
    unittest.main()
