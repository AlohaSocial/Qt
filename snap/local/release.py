#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Compute release channel from trusted workflow context, never from PR input."""
import os
from version import version


def select(event, event_tag="", prerelease="", ref="", manual_channel=""):
    if event == "release":
        candidate = version(tag=event_tag)
        if not event_tag or prerelease not in {"true", "false"}:
            raise ValueError("Invalid release event")
        if prerelease == "true":
            if "-beta." in candidate:
                channel = "beta"
            elif "-rc." in candidate:
                channel = "candidate"
            else:
                raise ValueError("Prereleases require a beta or rc tag")
        else:
            if "-" in candidate:
                raise ValueError("Stable releases require a stable tag")
            channel = "stable"
        return channel, event_tag
    if event == "workflow_dispatch":
        if manual_channel in {"", "none"}:
            return "none", ""
        if manual_channel == "edge" and ref == "refs/heads/main":
            return "edge", ""
        # Beta/candidate/stable use the published-release event, not arbitrary
        # manual refs, which might point to unaudited code or unpublished tags.
        raise ValueError("Only main can be published manually to edge; publish a GitHub release for other channels")
    return "none", ""


if __name__ == "__main__":
    channel, tag = select(
        os.environ.get("EVENT", ""), os.environ.get("EVENT_TAG", ""),
        os.environ.get("PRERELEASE", ""), os.environ.get("REF", ""),
        os.environ.get("MANUAL_CHANNEL", ""),
    )
    print(f"channel={channel}\ntag={tag}")
