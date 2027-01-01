#!/usr/bin/env python3
"""Comprehensive end-to-end test suite driving the compiled SckdIn binary.

Uses only the Python standard library (unittest) and SckdInDriver.
Example:
    python3 tests/e2e/test_app_flows.py --binary build/Desktop_Debug/SckdIn --offscreen
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time
import unittest

from sckdin_driver import AutomationError, SckdInDriver

BINARY = "build/Desktop_Debug/SckdIn"
PORT = 19880
OFFSCREEN = False


class SckdInE2ETests(unittest.TestCase):
    proc: subprocess.Popen[bytes]
    driver: SckdInDriver

    @classmethod
    def setUpClass(cls) -> None:
        env = os.environ.copy()
        if OFFSCREEN:
            env["QT_QPA_PLATFORM"] = "offscreen"

        cls.proc = subprocess.Popen(
            [
                BINARY,
                "--test-mode",
                "--enable-automation",
                "--automation-port",
                str(PORT),
            ],
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
        )
        cls.driver = SckdInDriver(port=PORT)
        cls.driver.wait_for("mainWindow", timeout=15.0)
        cls.driver.wait_for("navSettingsBtn", timeout=10.0)

    @classmethod
    def tearDownClass(cls) -> None:
        try:
            cls.driver.quit()
            cls.proc.wait(timeout=5)
        except Exception:
            cls.proc.terminate()
            try:
                cls.proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                cls.proc.kill()

    def test_01_startup_and_object_tree(self) -> None:
        info = self.driver.ping()
        self.assertEqual(info.get("app"), "SckdIn")
        self.assertGreater(info.get("objects", 0), 100)

        bar = self.driver.exists("globalPlayerBar")
        self.assertTrue(bar.get("exists"))

        objs = self.driver.list_objects(prefix="nav", only_visible=False)
        names = {o["objectName"] for o in objs}
        self.assertIn("navSettingsBtn", names)
        self.assertIn("navHistoryBtn", names)
        self.assertIn("navAboutBtn", names)

    def test_02_about_navigation(self) -> None:
        self.driver.click("navAboutBtn")
        self.driver.wait_for("aboutView", timeout=5.0, visible=True)
        self.assertEqual(self.driver.get_property("mainWindow", "activeService"), "about")

    def test_03_settings_sections(self) -> None:
        self.driver.click("navSettingsBtn")
        self.driver.wait_for("settingsView", timeout=5.0, visible=True)
        time.sleep(0.1)

        for section in ("general", "services", "youtube"):
            nav_id = f"settingsNav_{section}"
            self.driver.wait_for(nav_id, timeout=5.0, visible=True)
            self.driver.click(nav_id)
            time.sleep(0.05)
            self.assertEqual(
                self.driver.get_property("settingsView", "activeSection"),
                section,
            )

    def test_04_history_view_and_search(self) -> None:
        self.driver.click("navHistoryBtn")
        self.driver.wait_for("globalHistoryView", timeout=5.0, visible=True)
        self.driver.wait_for("historySearchField", timeout=5.0, visible=True)

        self.driver.input_text("historySearchField", "ambient")
        self.assertEqual(
            self.driver.get_property("historySearchField", "text"),
            "ambient",
        )
        self.driver.input_text("historySearchField", "")
        self.assertEqual(
            self.driver.get_property("historySearchField", "text"),
            "",
        )

    def test_05_local_audio_navigation(self) -> None:
        if not self.driver.exists("navServiceBtn_localaudio").get("exists"):
            self.skipTest("Local Audio service disabled")
        self.driver.click("navServiceBtn_localaudio")
        self.driver.wait_for("localAudioView", timeout=5.0, visible=True)
        self.assertEqual(
            self.driver.get_property("mainWindow", "activeService"),
            "localaudio",
        )

    def test_06_radio_navigation_and_filter(self) -> None:
        if not self.driver.exists("navServiceBtn_radio").get("exists"):
            self.skipTest("SomaFM radio service disabled")
        self.driver.click("navServiceBtn_radio")
        self.driver.wait_for("radioView", timeout=5.0, visible=True)
        self.driver.wait_for("radioFilterField", timeout=5.0, visible=True)

        self.driver.input_text("radioFilterField", "groovesalad")
        self.assertEqual(
            self.driver.get_property("radioView", "filterText"),
            "groovesalad",
        )
        self.driver.input_text("radioFilterField", "")

    def test_07_podcasts_discover_mode(self) -> None:
        if not self.driver.exists("navServiceBtn_podcasts").get("exists"):
            self.skipTest("Podcasts service disabled")
        self.driver.click("navServiceBtn_podcasts")
        self.driver.wait_for("podcastsView", timeout=5.0, visible=True)
        self.driver.wait_for("podcastsDiscoverBtn", timeout=5.0, visible=True)

        self.driver.click("podcastsDiscoverBtn")
        time.sleep(0.05)
        self.assertEqual(
            self.driver.get_property("podcastsView", "mode"),
            "discover",
        )
        self.driver.wait_for("podcastsSearchField", timeout=5.0, visible=True)
        self.driver.input_text("podcastsSearchField", "linux")
        self.assertEqual(
            self.driver.get_property("podcastsSearchField", "text"),
            "linux",
        )

    def test_08_error_handling_on_missing_targets(self) -> None:
        with self.assertRaises(AutomationError):
            self.driver.click("definitelyDoesNotExist")
        with self.assertRaises(AutomationError):
            self.driver.get_property("definitelyDoesNotExist", "text")
        self.assertFalse(self.driver.exists("definitelyDoesNotExist").get("exists"))


def main() -> int:
    global BINARY, PORT, OFFSCREEN
    parser = argparse.ArgumentParser(description="SckdIn E2E flow test suite")
    parser.add_argument("--binary", default=BINARY)
    parser.add_argument("--port", type=int, default=PORT)
    parser.add_argument("--offscreen", action="store_true")
    args, remaining = parser.parse_known_args()

    BINARY = args.binary
    PORT = args.port
    OFFSCREEN = args.offscreen

    suite = unittest.defaultTestLoader.loadTestsFromTestCase(SckdInE2ETests)
    runner = unittest.TextTestRunner(verbosity=2)
    result = runner.run(suite)
    return 0 if result.wasSuccessful() else 1


if __name__ == "__main__":
    raise SystemExit(main())
