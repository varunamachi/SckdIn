"""Zero-dependency Python client for SckdIn's local automation RPC server.

Usage:
    from sckdin_driver import SckdInDriver

    app = SckdInDriver(port=9876)
    app.wait_for("navSettingsBtn")
    app.click("navSettingsBtn")
    app.click("settingsNav_debug")
    app.click("debugRunSelfTestBtn")
    app.screenshot("/tmp/sckdin_debug.png")
    app.quit()
"""

from __future__ import annotations

import json
import socket
import time
from typing import Any


class AutomationError(RuntimeError):
    """Raised when the SckdIn automation server returns an error."""


class SckdInDriver:
    """Playwright/Spix-style client talking JSON-lines over 127.0.0.1."""

    def __init__(self, host: str = "127.0.0.1", port: int = 9876, timeout: float = 5.0):
        self.host = host
        self.port = port
        self.timeout = timeout

    def _send(self, payload: dict[str, Any]) -> dict[str, Any]:
        raw = (json.dumps(payload) + "\n").encode("utf-8")
        with socket.create_connection((self.host, self.port), timeout=self.timeout) as sock:
            sock.settimeout(self.timeout)
            sock.sendall(raw)
            buf = b""
            while b"\n" not in buf:
                chunk = sock.recv(65536)
                if not chunk:
                    break
                buf += chunk
        if not buf:
            raise AutomationError("Empty response from automation server")
        line = buf.split(b"\n", 1)[0].decode("utf-8")
        resp = json.loads(line)
        if not resp.get("ok"):
            raise AutomationError(resp.get("error", "Unknown automation error"))
        return resp.get("result", {})

    def ping(self) -> dict[str, Any]:
        return self._send({"cmd": "ping"})

    def list_objects(self, prefix: str = "", only_visible: bool = False) -> list[dict[str, Any]]:
        res = self._send(
            {"cmd": "listObjects", "prefix": prefix, "onlyVisible": only_visible}
        )
        return res.get("objects", [])

    def exists(self, target: str) -> dict[str, Any]:
        return self._send({"cmd": "exists", "target": target})

    def wait_for(self, target: str, timeout: float = 10.0, visible: bool = False) -> dict[str, Any]:
        deadline = time.monotonic() + timeout
        last: dict[str, Any] = {}
        while time.monotonic() < deadline:
            try:
                last = self.exists(target)
                if last.get("exists") and (not visible or last.get("visible")):
                    return last
            except OSError:
                pass
            time.sleep(0.1)
        raise TimeoutError(f"Timed out waiting for objectName={target!r} (last={last})")

    def get_property(self, target: str, prop: str) -> Any:
        res = self._send({"cmd": "getProperty", "target": target, "property": prop})
        return res.get("value")

    def set_property(self, target: str, prop: str, value: Any) -> None:
        self._send({"cmd": "setProperty", "target": target, "property": prop, "value": value})

    def click(self, target: str) -> dict[str, Any]:
        return self._send({"cmd": "click", "target": target})

    def input_text(self, target: str, text: str) -> dict[str, Any]:
        return self._send({"cmd": "inputText", "target": target, "text": text})

    def invoke(self, target: str, method: str) -> dict[str, Any]:
        return self._send({"cmd": "invokeMethod", "target": target, "method": method})

    def screenshot(self, path: str = "") -> dict[str, Any]:
        payload: dict[str, Any] = {"cmd": "screenshot"}
        if path:
            payload["path"] = path
        return self._send(payload)

    def quit(self) -> None:
        self._send({"cmd": "quit"})
