#!/usr/bin/env python3
"""
docs_coverage.py — Doxygen documentation-coverage gate for the mantis project.

Runs doxygen with docs/Doxyfile.coverage (EXTRACT_ALL=NO, so genuinely
undocumented entities are flagged as warnings instead of being silently
extracted — see docs/documentation-plan.md Phase 3.5 and docs/known-issues.md
for why WARN_NO_PARAMDOC is deliberately off in that config) and fails if any
of the resulting warnings point at a file that was changed on this branch.

Diff-scoped like lint.py: doxygen always parses the whole repo (it needs full
context to resolve types and class hierarchies), but only warnings in files
that were actually touched cause a failure. A pre-existing undocumented file
nobody on this branch touched will not block the branch.

Usage:
  python3 docs_coverage.py --compare-with <base_ref> [--junit-output PATH]

  --compare-with   The git branch/commit to diff against (e.g. origin/dev).
                   Required: without a changed-file set there is nothing to
                   scope the gate against.
  --junit-output PATH
                   Write a JUnit XML report to PATH.

Environment:
  GIT_BIN        path to git binary      (default: git)
  DOXYGEN_BIN    path to doxygen binary  (default: doxygen)
"""

import argparse
import os
import re
import subprocess
import sys
import xml.etree.ElementTree as ET
from pathlib import Path
from typing import List, NamedTuple, Set

GIT_BIN = os.environ.get("GIT_BIN", "git")
DOXYGEN_BIN = os.environ.get("DOXYGEN_BIN", "doxygen")

COVERAGE_CONFIG = "docs/Doxyfile.coverage"
WARNING_LOG = "docs/doxygen-warnings.log"

# Matches doxygen's WARN_FORMAT default: "$file:$line: $text"
WARNING_RE = re.compile(r"^(?P<file>[^:]+):(?P<line>\d+): warning: (?P<message>.*)$")

if sys.stdout.isatty():
    RED, GREEN, RESET = "\033[0;31m", "\033[0;32m", "\033[0m"
else:
    RED = GREEN = RESET = ""


class Warning(NamedTuple):
    """One doxygen warning line, with `file` normalized to a repo-root-relative path."""

    file: str
    line: int
    message: str


def find_repo_root() -> Path:
    """Ask git for the repository root; fall back to cwd if not in a repo."""
    result = subprocess.run(
        [GIT_BIN, "rev-parse", "--show-toplevel"], capture_output=True, text=True
    )
    return Path(result.stdout.strip() if result.returncode == 0 else ".")


def get_changed_files(base_ref: str) -> Set[str]:
    """Paths (repo-root-relative) changed between base_ref and HEAD."""
    target_ref = subprocess.run(
        [GIT_BIN, "rev-parse", "HEAD"], capture_output=True, text=True
    ).stdout.strip()
    proc = subprocess.run(
        [GIT_BIN, "diff", "--name-only", base_ref, target_ref], capture_output=True, text=True
    )
    return {line for line in proc.stdout.splitlines() if line}


def run_doxygen(repo_root: Path) -> None:
    """Run the coverage config; doxygen writes WARNING_LOG as a side effect."""
    log_path = repo_root / WARNING_LOG
    log_path.unlink(missing_ok=True)
    proc = subprocess.run(
        [DOXYGEN_BIN, COVERAGE_CONFIG], cwd=repo_root, capture_output=True, text=True
    )
    if proc.returncode != 0:
        print(proc.stdout)
        print(proc.stderr, file=sys.stderr)
        sys.exit(f"doxygen exited with status {proc.returncode}")


def parse_warnings(repo_root: Path) -> List[Warning]:
    """Parse WARNING_LOG, normalizing each warning's file to a repo-relative path."""
    log_path = repo_root / WARNING_LOG
    if not log_path.exists():
        return []

    warnings = []
    for raw_line in log_path.read_text().splitlines():
        match = WARNING_RE.match(raw_line)
        if not match:
            continue
        file_path = Path(match.group("file"))
        try:
            rel = file_path.resolve().relative_to(repo_root)
        except ValueError:
            rel = file_path
        warnings.append(Warning(str(rel), int(match.group("line")), match.group("message")))
    return warnings


def write_junit(path: Path, changed_files: Set[str], blocking: List[Warning]) -> None:
    """One <testsuite> named after this gate; one <testcase> per changed file."""
    blocking_by_file = {}
    for w in blocking:
        blocking_by_file.setdefault(w.file, []).append(w)

    suite = ET.Element(
        "testsuite",
        {
            "name": "docs-coverage",
            "tests": str(len(changed_files)),
            "failures": str(len(blocking_by_file)),
        },
    )
    for f in sorted(changed_files):
        case = ET.SubElement(suite, "testcase", {"classname": "docs-coverage", "name": f})
        file_warnings = blocking_by_file.get(f)
        if file_warnings:
            failure = ET.SubElement(
                case, "failure", {"message": f"{len(file_warnings)} undocumented entit(y/ies)"}
            )
            failure.text = "\n".join(f"{w.file}:{w.line}: {w.message}" for w in file_warnings)

    path.write_bytes(ET.tostring(suite, encoding="utf-8", xml_declaration=True))


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument(
        "--compare-with",
        dest="base_ref",
        required=True,
        help="The git branch/commit to diff against (e.g. origin/dev)",
    )
    parser.add_argument(
        "--junit-output", dest="junit_output", type=Path, default=None, metavar="PATH"
    )
    args = parser.parse_args()

    repo_root = find_repo_root()
    changed_files = get_changed_files(args.base_ref)

    run_doxygen(repo_root)
    warnings = parse_warnings(repo_root)
    blocking = [w for w in warnings if w.file in changed_files]

    if args.junit_output:
        write_junit(args.junit_output, changed_files, blocking)

    if not blocking:
        print(f"{GREEN}docs coverage: no undocumented entities in changed files "
              f"({len(changed_files)} file(s) checked, {len(warnings)} pre-existing "
              f"warning(s) elsewhere ignored){RESET}")
        return 0

    print(f"{RED}docs coverage: {len(blocking)} undocumented entit(y/ies) in changed files:{RESET}")
    for w in blocking:
        print(f"  {w.file}:{w.line}: {w.message}")
    print(
        "\nSee CLAUDE.md 'Comment conventions' for the house doxygen style. "
        "docs/known-issues.md documents why this check ignores files outside your diff."
    )
    return 1


if __name__ == "__main__":
    sys.exit(main())
