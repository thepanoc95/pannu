#!/usr/bin/env python3
"""panbuild - the PANU build system.

Usage:
    python3 BUILD_CONFIG/panbuild.py validate
    python3 BUILD_CONFIG/panbuild.py plan
    python3 BUILD_CONFIG/panbuild.py build
    python3 BUILD_CONFIG/panbuild.py test
    python3 BUILD_CONFIG/panbuild.py clean

Recipes live in BUILD_CONFIG/System.<target>.plist.json (plist-json).
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

from osbuild_min import OSBuild, BuildError  # noqa: E402

COMMANDS = {
    "validate": "check recipes, sources, bundles and dependency graph",
    "plan": "print the resolved build plan without building",
    "build": "compile and link the kernel image, stage bundles",
    "test": "build and run the host test suite",
    "clean": "remove build/",
}


def main(argv=None) -> int:
    parser = argparse.ArgumentParser(prog="panbuild", description="PANU build system")
    parser.add_argument("-t", "--target", default="wasm32",
                        help="build target (default: wasm32)")
    parser.add_argument("--root", default=None, help="repository root")
    parser.add_argument("-v", "--verbose", action="store_true",
                        help="echo every command")
    sub = parser.add_subparsers(dest="command", required=True)
    for name, text in COMMANDS.items():
        sub.add_parser(name, help=text)

    args = parser.parse_args(argv)

    try:
        build = OSBuild(root=args.root, target=args.target, verbose=args.verbose)

        if args.command == "validate":
            problems = build.validate()
            if problems:
                for problem in problems:
                    print("panbuild: " + problem, file=sys.stderr)
                return 1
            print("panbuild: ok (%d components, %d bundles)"
                  % (len(build.components), len(build.bundles)))
            return 0

        if args.command == "plan":
            problems = build.validate()
            for line in build.plan():
                print(line)
            if problems:
                print("\nvalidation problems:", file=sys.stderr)
                for problem in problems:
                    print("  " + problem, file=sys.stderr)
                return 1
            return 0

        if args.command == "build":
            return build.build()

        if args.command == "test":
            return build.test()

        if args.command == "clean":
            return build.clean()

    except BuildError as error:
        print("panbuild: " + str(error), file=sys.stderr)
        return 1

    parser.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
