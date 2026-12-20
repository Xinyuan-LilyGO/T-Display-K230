#!/usr/bin/env python3
"""Controlled host simulation for the nRF9151 update page contract.

This does not open UART, MTP, XDFU WRITE/APPLY, or a modem. It exercises the
UI state contract that the LVGL page uses around the XDFU worker.
"""

from __future__ import annotations

import json
import sys
from dataclasses import dataclass, field
from pathlib import Path


@dataclass
class Flow:
    state: str = "idle"
    running: bool = False
    nav_locked: bool = False
    controls: dict[str, bool] = field(
        default_factory=lambda: {"update": True, "other": True}
    )
    events: list[dict[str, object]] = field(default_factory=list)
    click_count: int = 0
    initialized: bool = False

    def event(self, state: str, detail: str = "") -> None:
        self.state = state
        self.events.append(
            {"state": state, "running": self.running, "nav_locked": self.nav_locked,
             "controls": dict(self.controls), "detail": detail}
        )

    def start(self) -> None:
        assert not self.running
        assert self.click_count == 0
        self.click_count += 1
        self.initialized = True
        self.running = True
        # The page remains interactive while the single update action is busy.
        self.nav_locked = False
        self.controls["update"] = False
        self.controls["other"] = True
        for stage in ("discovering", "checking", "transferring", "applying",
                      "restarting", "confirming"):
            self.event(stage)

    def finish(self, state: str, detail: str = "") -> None:
        assert self.running
        self.running = False
        self.nav_locked = False
        self.controls["update"] = True
        self.controls["other"] = True
        self.event(state, detail)

    def recover(self) -> None:
        assert not self.running
        self.event("discovering", "retry after terminal result")


def boxes(width: int, height: int) -> dict[str, list[int]]:
    margin = 44 if width > height else 24
    panel = width - margin * 2
    if width > height:
        y = 364
        return {"update": [margin, y, 373, 60]}
    y = 416
    return {"update": [margin, y, panel, 60]}


def discover_update(live_version: str, live_counter: int,
                    package_version: str, package_counter: int,
                    stale_counter: int) -> dict[str, object]:
    """Model the UI gate using the live XDFUSTATUS value only."""
    live_base = live_version.split("+", 1)[0]
    same = (package_version == live_base and package_counter == live_counter)
    return {
        "allowed": package_counter > live_counter,
        "detail": (
            f"Package {package_version}+{package_counter} matches the installed "
            f"nRF9151 version and counter {live_counter}. No upgrade was started."
            if same else "Ready for package checks"
        ),
        "stale_counter_ignored": stale_counter != live_counter,
    }


def run() -> list[dict[str, object]]:
    records: list[dict[str, object]] = []

    first_click = Flow()
    first_click.start()
    assert first_click.click_count == 1
    assert first_click.initialized
    assert first_click.events[0]["state"] == "discovering"
    first_click.finish("confirmed", "first click completed XDFU initialization")
    records.append({"flow": "first-click", "events": first_click.events})

    discovery = Flow()
    discovery.event("discovering", "MTP package scan")
    discovery.event("ready", "compatible signed package discovered")
    assert "compatible signed package" in discovery.events[-1]["detail"]
    records.append({"flow": "discovery", "events": discovery.events})

    success = Flow()
    success.start()
    success.finish(
        "confirmed",
        "stage=confirmed error=0 (ok): postboot version and health verified",
    )
    assert [item["state"] for item in success.events] == [
        "discovering", "checking", "transferring", "applying", "restarting",
        "confirming", "confirmed"
    ]
    assert all(not item["nav_locked"] for item in success.events[1:])
    assert all(not item["controls"]["update"] and item["controls"]["other"]
               for item in success.events[1:-1])
    assert "error=0" in str(success.events[-1]["detail"])
    records.append({"flow": "success", "events": success.events})

    failure = Flow()
    failure.start()
    failure.finish(
        "failed", "stage=apply error=21 (mcuboot-reject): image rejected"
    )
    assert not failure.nav_locked
    assert failure.controls["update"]
    assert failure.controls["other"]
    assert "error=21" in str(failure.events[-1]["detail"])
    failure.recover()
    assert not failure.nav_locked and failure.controls["update"]
    records.append({"flow": "failure", "events": failure.events})

    cancelled = Flow()
    cancelled.start()
    assert not cancelled.nav_locked and not cancelled.controls["update"]
    assert cancelled.controls["other"]
    cancelled.finish("cancelled", "stage=write error=19 (cancelled): user request")
    assert not cancelled.nav_locked
    records.append({"flow": "cancel", "events": cancelled.events})

    recovery = Flow()
    recovery.start()
    recovery.finish(
        "reverted", "stage=health error=22 (health-check-failed): MCUboot reverted"
    )
    assert not recovery.nav_locked
    assert recovery.controls["update"] and recovery.controls["other"]
    assert "error=22" in str(recovery.events[-1]["detail"])
    recovery.recover()
    assert not recovery.nav_locked
    records.append({"flow": "recovery", "events": recovery.events})

    same_version = discover_update("2.0.4+14", 14, "2.0.4", 14, 15)
    assert not same_version["allowed"]
    assert same_version["stale_counter_ignored"]
    assert "matches the installed nRF9151 version" in str(same_version["detail"])
    assert "counter 14" in str(same_version["detail"])
    records.append({"flow": "same-version-rejection", "result": same_version})

    for orientation, size in (("landscape", (1232, 568)), ("portrait", (568, 1232))):
        layout = boxes(*size)
        if orientation == "landscape":
            assert layout["update"][2] == 373
            assert layout["update"][0] + layout["update"][2] < size[0]
        else:
            assert layout["update"][2] == size[0] - 48
        records.append({"flow": "layout", "orientation": orientation,
                        "size": size, "button_bboxes": layout})
    return records


if __name__ == "__main__":
    output = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    records = run()
    text = "\n".join(json.dumps(record, ensure_ascii=False) for record in records) + "\n"
    if output:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_text(text)
    sys.stdout.write(text)
    print("PASS nRF9151 controlled UI flow simulation")
