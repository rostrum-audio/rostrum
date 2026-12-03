#!/usr/bin/env python3
"""Sets the release version in CMakeLists.txt and the AppStream metainfo, as docs/releasing.md asks.

  set-version.py --version 0.2.0[-rc1] --notes "One or two sentences." [--date YYYY-MM-DD] [--root DIR]

The CMake version becomes the version without its suffix. The metainfo gets a <release> entry for
that version at the top of <releases>, described by the notes, unless it already has one; a final
release (no suffix) moves an existing entry's date to the release date.

A final release also turns the "## [Unreleased]" section of CHANGELOG.md into "## [x.y.z] - date"
under a new, empty Unreleased section, and adds the version's compare link. HTML comments in the
Unreleased section stay there. If it has no entries, the notes become the version's entry. A
CHANGELOG.md that already has the version only gets its date moved. Pre-releases leave
CHANGELOG.md alone.

Prints "changed" or "unchanged". Fails if the version would go backwards, or if CHANGELOG.md has no
Unreleased section or compare link, or still has a TODO comment under Unreleased.
"""

import argparse
import datetime
import html
import pathlib
import re
import sys

VERSION_RE = re.compile(r"^(\d+)\.(\d+)\.(\d+)(-[0-9A-Za-z.]+)?$")
CMAKE_RE = re.compile(r"^(project\(rostrum VERSION )(\d+\.\d+\.\d+)", re.MULTILINE)
METAINFO = "data/dev.getrostrum.Rostrum.metainfo.xml"
CHANGELOG = "CHANGELOG.md"
UNRELEASED_RE = re.compile(r"^## \[Unreleased\][ \t]*\n", re.MULTILINE)
NEXT_SECTION_RE = re.compile(r"^## \[", re.MULTILINE)
UNRELEASED_LINK_RE = re.compile(r"^\[Unreleased\]: (\S+)/compare/(\S+)\.\.\.HEAD[ \t]*$", re.MULTILINE)
COMMENT_RE = re.compile(r"<!--.*?-->", re.DOTALL)


def parts(version):
    return tuple(int(x) for x in version.split("."))


def update_changelog(text, version, date, notes):
    """CHANGELOG.md text with the Unreleased section released as `version`. Exits if it cannot."""
    existing = re.compile(r"^(## \[" + re.escape(version) + r"\] - )(\S+)", re.MULTILINE)
    if existing.search(text):
        return existing.sub(lambda e: e.group(1) + date, text, count=1)

    heading = UNRELEASED_RE.search(text)
    if not heading:
        sys.exit(f"{CHANGELOG} has no '## [Unreleased]' section.")
    following = NEXT_SECTION_RE.search(text, heading.end())
    body_end = following.start() if following else len(text)
    body = text[heading.end():body_end]
    comments = COMMENT_RE.findall(body)
    if any("TODO" in comment for comment in comments):
        sys.exit(f"{CHANGELOG} still has a TODO under Unreleased. Resolve it before releasing.")
    entries = COMMENT_RE.sub("", body).strip()
    if not entries:
        entries = notes

    unreleased = "## [Unreleased]\n\n"
    if comments:
        unreleased += "\n\n".join(comments) + "\n\n"
    released = f"## [{version}] - {date}\n\n{entries}\n\n"
    text = text[:heading.start()] + unreleased + released + text[body_end:]

    link = UNRELEASED_LINK_RE.search(text)
    if not link:
        sys.exit(f"{CHANGELOG} has no '[Unreleased]: <repository>/compare/<tag>...HEAD' link.")
    repo, previous = link.group(1), link.group(2)
    links = (f"[Unreleased]: {repo}/compare/v{version}...HEAD\n"
             f"[{version}]: {repo}/compare/{previous}...v{version}")
    return text[:link.start()] + links + text[link.end():]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--version", required=True)
    p.add_argument("--notes", required=True)
    p.add_argument("--date", default=datetime.date.today().isoformat())
    p.add_argument("--root", default=".")
    args = p.parse_args()

    m = VERSION_RE.match(args.version)
    if not m:
        sys.exit(f"'{args.version}' is not a version like 0.2.0 or 0.2.0-rc1.")
    base = args.version.split("-", 1)[0]
    final = m.group(4) is None
    notes = " ".join(args.notes.split())
    if not notes:
        sys.exit("The release notes are empty.")
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", args.date):
        sys.exit(f"'{args.date}' is not a date like 2026-10-03.")

    root = pathlib.Path(args.root)
    cmake_path = root / "CMakeLists.txt"
    cmake = cmake_path.read_text()
    found = CMAKE_RE.search(cmake)
    if not found:
        sys.exit("CMakeLists.txt has no 'project(rostrum VERSION x.y.z' line.")
    current = found.group(2)
    if parts(base) < parts(current):
        sys.exit(f"{base} is older than the current version {current}.")
    new_cmake = CMAKE_RE.sub(lambda c: c.group(1) + base, cmake, count=1)

    meta_path = root / METAINFO
    meta = meta_path.read_text()
    entry = re.compile(r'(<release version="' + re.escape(base) + r'" date=")([^"]*)(")')
    if entry.search(meta):
        new_meta = entry.sub(lambda e: e.group(1) + args.date + e.group(3), meta, count=1) if final else meta
    else:
        opening = re.search(r"^([ \t]*)<releases>\n", meta, re.MULTILINE)
        if not opening:
            sys.exit(f"{METAINFO} has no <releases> element.")
        indent = opening.group(1)
        step = "  "
        block = (
            f'{indent}{step}<release version="{base}" date="{args.date}">\n'
            f"{indent}{step * 2}<description>\n"
            f"{indent}{step * 3}<p>{html.escape(notes, quote=False)}</p>\n"
            f"{indent}{step * 2}</description>\n"
            f"{indent}{step}</release>\n"
        )
        new_meta = meta[: opening.end()] + block + meta[opening.end():]

    changelog_path = root / CHANGELOG
    if not changelog_path.exists():
        sys.exit(f"There is no {CHANGELOG}.")
    changelog = changelog_path.read_text()
    new_changelog = update_changelog(changelog, base, args.date, notes) if final else changelog

    changed = new_cmake != cmake or new_meta != meta or new_changelog != changelog
    if changed:
        cmake_path.write_text(new_cmake)
        meta_path.write_text(new_meta)
        changelog_path.write_text(new_changelog)
    print("changed" if changed else "unchanged")


if __name__ == "__main__":
    main()
