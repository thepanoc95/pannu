#!/usr/bin/env python3
"""Create and validate PANU .bundle directories.

    python3 tools/panbundle.py new bundles/net.bundle --kind driver \
        --provider PANNetworkDevice --entry pan_net_start
    python3 tools/panbundle.py validate bundles/*.bundle
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

MANIFEST_NAME = "Info.plist.json"
KINDS = ("driver", "service", "filesystem", "scheduler")


def default_identifier(directory: Path) -> str:
    stem = directory.name
    if stem.endswith(".bundle"):
        stem = stem[: -len(".bundle")]
    return "org.panu." + stem.replace("_", ".").replace("-", ".").lower()


def command_new(args) -> int:
    directory = Path(args.directory)
    if not directory.name.endswith(".bundle"):
        print("panbundle: directory name must end in .bundle", file=sys.stderr)
        return 1

    manifest_path = directory / MANIFEST_NAME
    if manifest_path.exists() and not args.force:
        print("panbundle: %s already exists (use --force)" % manifest_path,
              file=sys.stderr)
        return 1

    body = {
        "Schema": 1,
        "Identifier": args.identifier or default_identifier(directory),
        "Version": args.version,
        "BundleKind": args.kind,
        "ABI": 1,
    }
    if args.entry:
        body["Entry"] = args.entry
    if args.provider:
        body["ProviderClass"] = args.provider
    if args.depends:
        body["DependsOn"] = list(args.depends)

    directory.mkdir(parents=True, exist_ok=True)
    manifest_path.write_text(
        json.dumps({"PANU": body}, indent=2) + "\n", encoding="utf-8"
    )
    print("panbundle: wrote %s" % manifest_path)
    return 0


def validate_bundle(directory: Path) -> list[str]:
    problems = []
    if not directory.is_dir():
        return ["%s: not a directory" % directory]
    if not directory.name.endswith(".bundle"):
        problems.append("%s: name must end in .bundle" % directory)

    manifest_path = directory / MANIFEST_NAME
    if not manifest_path.is_file():
        return problems + ["%s: missing %s" % (directory, MANIFEST_NAME)]

    try:
        data = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError) as error:
        return problems + ["%s: invalid manifest: %s" % (directory, error)]

    if not isinstance(data, dict):
        return problems + ["%s: manifest must be a JSON object" % directory]

    body = data.get("PANU", data)
    if not isinstance(body, dict):
        return problems + ["%s: manifest 'PANU' key must be an object" % directory]

    for key in ("Identifier", "BundleKind", "ABI"):
        if key not in body:
            problems.append("%s: missing %s" % (directory, key))
    if body.get("BundleKind") not in KINDS:
        problems.append("%s: BundleKind must be one of %s"
                        % (directory, ", ".join(KINDS)))
    if body.get("ABI") != 1:
        problems.append("%s: ABI must be 1 for this kernel" % directory)
    if not str(body.get("Identifier", "")).startswith("org.panu."):
        problems.append("%s: identifier should be under org.panu.*" % directory)
    if body.get("BundleKind") == "driver" and not body.get("ProviderClass"):
        problems.append("%s: driver bundles should declare ProviderClass" % directory)
    return problems


def command_validate(args) -> int:
    failures = 0
    for name in args.directories:
        problems = validate_bundle(Path(name))
        if problems:
            failures += len(problems)
            for problem in problems:
                print("panbundle: " + problem, file=sys.stderr)
        else:
            print("panbundle: ok %s" % name)
    return 1 if failures else 0


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(prog="panbundle",
                                     description="PANU bundle tool")
    sub = parser.add_subparsers(dest="command", required=True)

    new = sub.add_parser("new", help="create a bundle manifest")
    new.add_argument("directory")
    new.add_argument("--kind", default="service", choices=KINDS)
    new.add_argument("--identifier", default=None)
    new.add_argument("--version", default="0.1.0")
    new.add_argument("--entry", default=None)
    new.add_argument("--provider", default=None)
    new.add_argument("--depends", nargs="*", default=None)
    new.add_argument("--force", action="store_true")
    new.set_defaults(func=command_new)

    validate = sub.add_parser("validate", help="validate bundle manifests")
    validate.add_argument("directories", nargs="+")
    validate.set_defaults(func=command_validate)

    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
