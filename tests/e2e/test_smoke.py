#!/usr/bin/env python3
"""End-to-end smoke test driving the compiled SckdIn binary via AutomationServer.

Example:
    python3 tests/e2e/test_smoke.py --binary build/Desktop_Debug/SckdIn --offscreen
"""

from __future__ import annotations

import argparse
import os
import subprocess
import sys
import time

from sckdin_driver import SckdInDriver


def main() -> int:
    parser = argparse.ArgumentParser(description="SckdIn E2E automation smoke test")
    parser.add_argument(
        "--binary",
        default="build/Desktop_Debug/SckdIn",
        help="Path to the SckdIn executable",
    )
    parser.add_argument("--port", type=int, default=9876, help="Automation RPC port")
    parser.add_argument(
        "--offscreen",
        action="store_true",
        help="Run with QT_QPA_PLATFORM=offscreen (headless CI mode)",
    )
    parser.add_argument(
        "--screenshot",
        default="",
        help="Optional PNG output path for the Debug view screenshot",
    )
    args = parser.parse_args()

    env = os.environ.copy()
    if args.offscreen:
        env["QT_QPA_PLATFORM"] = "offscreen"

    proc = subprocess.Popen(
        [
            args.binary,
            "--test-mode",
            "--enable-automation",
            "--automation-port",
            str(args.port),
        ],
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
    )

    driver = SckdInDriver(port=args.port)
    try:
        driver.wait_for("mainWindow", timeout=15.0)
        info = driver.ping()
        print(f"Connected to {info['app']} ({info['objects']} named objects)")

        driver.wait_for("navSettingsBtn", timeout=10.0)
        driver.click("navSettingsBtn")
        driver.wait_for("settingsView", timeout=5.0, visible=True)
        driver.wait_for("settingsNav_general", timeout=5.0, visible=True)
        driver.wait_for("settingsNav_services", timeout=5.0, visible=True)
        driver.click("settingsNav_services")
        time.sleep(0.1)

        if driver.exists("settingsNav_debug").get("exists"):
            driver.click("settingsNav_debug")
            driver.wait_for("debugRunSelfTestBtn", timeout=5.0, visible=True)
            driver.click("debugRunSelfTestBtn")
            time.sleep(0.2)
            print("Self-Test button clicked in Debug view")
        else:
            print("Debug section is disabled in default test config (expected)")

        driver.wait_for("navHistoryBtn", timeout=5.0)
        driver.click("navHistoryBtn")
        driver.wait_for("globalHistoryView", timeout=5.0, visible=True)

        if args.screenshot:
            shot = driver.screenshot(args.screenshot)
            print(f"Saved screenshot: {shot['path']} ({shot['width']}x{shot['height']})")

        print("Smoke test PASSED")
        driver.quit()
        proc.wait(timeout=5)
        return 0
    except Exception as exc:
        print(f"Smoke test FAILED: {exc}", file=sys.stderr)
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
