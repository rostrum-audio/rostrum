#!/usr/bin/env python3
"""Print "true" if a release should become the repository's latest release on GitHub, else "false".

The update feed, releases/latest/download/latest.json, follows the release GitHub marks latest, and
GitHub marks each newly published release latest unless told otherwise. A 0.4.1 published after
0.5.0 would then take the feed. So only the highest final version may be latest.

Reads the tags of the published releases on stdin, separated by whitespace. A final release
(X.Y.Z, no suffix) is latest if its version is at least every published vX.Y.Z, compared number by
number: 0.10.0 is above 0.9.0. At least, not above: running the workflow again for the latest
version keeps it latest. A pre-release is never latest. Other tags (pre-releases, anything not
vX.Y.Z) are ignored.

Usage: is-latest.py --version 0.5.0 < published-tags.txt
"""

import argparse
import re
import sys

VERSION_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)(-[0-9A-Za-z.]+)?$")
FINAL_TAG_RE = re.compile(r"^v(\d+)\.(\d+)\.(\d+)$")


def is_latest(version, published_tags):
    match = VERSION_RE.match(version)
    if not match:
        raise ValueError(f"{version!r} is not a version like 0.5.0 or 0.5.0-rc1.")
    if match.group(4):
        return False
    mine = tuple(int(part) for part in match.groups()[:3])
    for tag in published_tags:
        published = FINAL_TAG_RE.match(tag)
        if published and tuple(int(part) for part in published.groups()) > mine:
            return False
    return True


def main():
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--version", required=True, help="the version being published, without the v")
    args = p.parse_args()
    try:
        latest = is_latest(args.version, sys.stdin.read().split())
    except ValueError as e:
        sys.exit(str(e))
    print("true" if latest else "false")


if __name__ == "__main__":
    main()
