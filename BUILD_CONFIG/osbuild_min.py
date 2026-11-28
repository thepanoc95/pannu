"""PANU build engine.

A build recipe is a plist-json document (BUILD_CONFIG/System.<target>.plist.json)
describing the components of the kernel image, the bundles flattened into it,
and the toolchain each language needs.

This module is the engine; BUILD_CONFIG/panbuild.py is the CLI.
"""

from __future__ import annotations

import json
import plistlib
import shutil
import subprocess
import sys
from pathlib import Path

SUPPORTED_LANGUAGES = ("C", "C++", "Rust", "Wa", "Swift")
LANGUAGE_STEP = {"C": "cc", "C++": "cxx", "Rust": "rustc", "Wa": "wa", "Swift": "swiftc"}

# Language -> toolchain key that must exist on PATH to build it.
LANGUAGE_TOOL = {"C": "CC", "C++": "CXX", "Rust": "RUSTC", "Wa": "WA", "Swift": "SWIFTC"}

SOURCE_LANGUAGES = {
    ".c": "C",
    ".cc": "C++",
    ".cpp": "C++",
    ".cxx": "C++",
    ".rs": "Rust",
    ".wa": "Wa",
    ".swift": "Swift",
}


class BuildError(RuntimeError):
    """A build cannot proceed; the message is user facing."""


def language_for_source(path: Path) -> str:
    return SOURCE_LANGUAGES.get(path.suffix.lower(), "")


def _read_document(path: Path) -> dict:
    try:
        if path.suffix == ".plist":
            with path.open("rb") as handle:
                data = plistlib.load(handle)
        else:
            with path.open("r", encoding="utf-8") as handle:
                data = json.load(handle)
    except (OSError, ValueError) as error:
        raise BuildError(f"{path}: cannot read build recipe: {error}") from error

    if not isinstance(data, dict):
        raise BuildError(f"{path}: build recipe must be a dictionary")
    return data


def load_recipe(root: Path, target: str) -> dict:
    build_dir = root / "BUILD_CONFIG"
    candidates = (
        build_dir / f"System.{target}.plist.json",
        build_dir / f"System.{target}.json",
        build_dir / f"System.{target}.plist",
    )
    path = next((p for p in candidates if p.is_file()), None)
    if path is None:
        raise BuildError(
            f"no build recipe for target {target!r} in {build_dir} "
            f"(looked for {', '.join(p.name for p in candidates)})"
        )

    data = _read_document(path)

    # A legacy XML plist may only point at the canonical plist-json recipe.
    canonical = data.get("CanonicalConfig")
    if isinstance(canonical, str) and canonical:
        data = _read_document(path.parent / canonical)

    data["__path__"] = str(path)
    return data


def _norm_component(raw: dict) -> dict:
    sources = raw.get("Sources") or []
    depends = raw.get("Depends") or []
    if isinstance(sources, str):
        sources = [sources]
    if isinstance(depends, str):
        depends = [depends]
    return {
        "Name": raw.get("Name", ""),
        "Language": raw.get("Language", ""),
        "Sources": [str(s) for s in sources],
        "Depends": [str(d) for d in depends],
        "Optional": bool(raw.get("Optional", False)),
        "Flags": [str(f) for f in (raw.get("Flags") or [])],
    }


class OSBuild:
    """One configured PANU build."""

    def __init__(self, root=None, target="wasm32", verbose=False):
        self.root = Path(root).resolve() if root else Path(__file__).resolve().parent.parent
        self.target = target
        self.verbose = verbose
        self.recipe = load_recipe(self.root, target)

        self.name = str(self.recipe.get("Name", "PANU"))
        self.version = str(self.recipe.get("Version", "0.0.0"))
        self.arch = str(self.recipe.get("Arch", target))
        self.includes = [str(i) for i in (self.recipe.get("Includes") or [])]
        self.bundles = [str(b) for b in (self.recipe.get("Bundles") or [])]
        self.toolchain = dict(self.recipe.get("Toolchain") or {})
        self.flags = dict(self.recipe.get("Flags") or {})
        self.tests = dict(self.recipe.get("Tests") or {})
        self.components = [_norm_component(c) for c in (self.recipe.get("Components") or [])]
        self.output = self.root / str(self.recipe.get("Output", f"build/{self.name}.wasm"))
        self.bundle_output = self.root / str(self.recipe.get("BundleOutput", "build/bundles"))
        self.objdir = self.root / "build" / "obj" / target

    # -- helpers ---------------------------------------------------------

    def include_args(self):
        return ["-I" + str(self.root / inc) for inc in self.includes]

    def tools_for(self, languages):
        wanted = {}
        for language in languages:
            key = LANGUAGE_TOOL.get(language)
            if key and key not in wanted:
                wanted[key] = self.toolchain.get(key, key.lower())
        return wanted

    @staticmethod
    def missing_tools(tools):
        return [key + "=" + exe for key, exe in tools.items() if shutil.which(exe) is None]

    def component(self, name):
        return next((c for c in self.components if c["Name"] == name), None)

    def _object_path(self, component, source):
        safe = component["Name"].replace(".", "_").replace("/", "_")
        return self.objdir / safe / (source.stem + ".o")

    def _compile_command(self, component, source):
        language = component["Language"]
        if language == "C":
            compiler = self.toolchain.get("CC", "clang")
            flags = list(self.flags.get("CFlags") or [])
        elif language == "C++":
            compiler = self.toolchain.get("CXX", "clang++")
            flags = list(self.flags.get("CxxFlags") or [])
        else:
            raise BuildError(component["Name"] + ": " + language + " uses its own build step")
        return [
            compiler,
            *flags,
            *component["Flags"],
            *self.include_args(),
            "-c",
            str(source),
            "-o",
            str(self._object_path(component, source)),
        ]

    # -- validation ------------------------------------------------------

    def validate(self):
        problems = []

        declared_target = str(self.recipe.get("Target", self.target))
        if declared_target != self.target:
            problems.append(
                "recipe targets " + repr(declared_target)
                + " but " + repr(self.target) + " was requested"
            )

        for inc in self.includes:
            if not (self.root / inc).is_dir():
                problems.append("include directory missing: " + inc)

        seen = set()
        for component in self.components:
            name = component["Name"]
            if not name:
                problems.append("component without a Name")
                continue
            if name in seen:
                problems.append("duplicate component: " + name)
            seen.add(name)

            language = component["Language"]
            if language not in SUPPORTED_LANGUAGES:
                problems.append(name + ": unsupported language " + repr(language))
            if not component["Sources"]:
                problems.append(name + ": no Sources")
            for source in component["Sources"]:
                path = self.root / source
                if not path.exists():
                    problems.append(name + ": source missing: " + source)
                    continue
                detected = language_for_source(path)
                if detected and language in SUPPORTED_LANGUAGES and detected != language:
                    parts = (name, source, detected, language)
                    problems.append(
                        "%s: %s looks like %s, component says %s" % parts
                    )

        for component in self.components:
            for dependency in component["Depends"]:
                if dependency not in seen:
                    problems.append(
                        component["Name"] + ": unknown dependency " + repr(dependency)
                    )

        problems.extend(self._cycle_problems())

        for bundle in self.bundles:
            problems.extend(self._bundle_problems(bundle))

        tests = self.tests.get("Host")
        if isinstance(tests, dict):
            for source in tests.get("Sources") or []:
                if not (self.root / source).exists():
                    problems.append("host test source missing: " + str(source))

        return problems

    def _cycle_problems(self):
        graph = {}
        for component in self.components:
            graph[component["Name"]] = [
                d for d in component["Depends"] if self.component(d)
            ]
        state = {}
        problems = []

        def visit(name, path):
            status = state.get(name, 0)
            if status == 2:
                return
            if status == 1:
                cycle = path[path.index(name):] + [name]
                problems.append("component dependency cycle: " + " -> ".join(cycle))
                return
            state[name] = 1
            for dependency in graph.get(name, []):
                visit(dependency, path + [name])
            state[name] = 2

        for name in graph:
            visit(name, [])
        return problems

    def _bundle_problems(self, bundle):
        path = self.root / bundle
        if not path.is_dir():
            return ["bundle missing: " + bundle]
        manifest = path / "Info.plist.json"
        if not manifest.is_file():
            return [bundle + ": missing Info.plist.json"]
        try:
            with manifest.open("r", encoding="utf-8") as handle:
                data = json.load(handle)
        except (OSError, ValueError) as error:
            return [bundle + ": invalid manifest: " + str(error)]

        body = data.get("PANU", data) if isinstance(data, dict) else {}
        problems = []
        for key in ("Identifier", "BundleKind", "ABI"):
            if key not in body:
                problems.append(bundle + ": manifest missing " + key)
        if body.get("ABI") not in (None, 1):
            problems.append(bundle + ": unsupported ABI " + repr(body.get("ABI")))
        if body.get("BundleKind") not in (
            None, "driver", "service", "filesystem", "scheduler"
        ):
            problems.append(
                bundle + ": unknown BundleKind " + repr(body.get("BundleKind"))
            )
        if not bundle.endswith(".bundle"):
            problems.append(bundle + ": directory name must end in .bundle")
        return problems

    # -- planning --------------------------------------------------------

    def plan(self):
        lines = [
            "%s %s -> %s (%s, %s)" % (
                self.name, self.version,
                self.output.relative_to(self.root), self.target, self.arch,
            ),
        ]
        required = {c["Language"] for c in self.components if not c["Optional"]}
        tools = self.tools_for(required)
        lines.append("toolchain: " + (", ".join(tools.values()) or "none"))
        missing = self.missing_tools(tools)
        if missing:
            lines.append("missing tools: " + ", ".join(missing))

        for component in self.components:
            suffix = " [optional]" if component["Optional"] else ""
            lines.append(
                "  [%s] %s (%s)%s" % (
                    LANGUAGE_STEP.get(component["Language"], "?"),
                    component["Name"], component["Language"], suffix,
                )
            )
            for source in component["Sources"]:
                lines.append("      " + source)
            if component["Depends"]:
                lines.append("      needs: " + ", ".join(component["Depends"]))

        lines.append("  [ld] " + str(self.output.relative_to(self.root)))
        for bundle in self.bundles:
            target = self.bundle_output / Path(bundle).name
            lines.append(
                "  [bundle] " + bundle + " -> " + str(target.relative_to(self.root))
            )
        return lines

    # -- build -----------------------------------------------------------

    def _run(self, command):
        if self.verbose:
            print("  $ " + " ".join(command))
        result = subprocess.run(
            command, cwd=str(self.root), capture_output=True, text=True
        )
        if result.returncode != 0:
            detail = (result.stderr or result.stdout or "").strip()
            raise BuildError(
                "command failed (%d): %s\n%s"
                % (result.returncode, " ".join(command), detail)
            )

    def build(self):
        problems = self.validate()
        if problems:
            for problem in problems:
                print("panbuild: " + problem, file=sys.stderr)
            raise BuildError("%d validation problem(s)" % len(problems))

        required = {c["Language"] for c in self.components if not c["Optional"]}
        missing = self.missing_tools(self.tools_for(required))
        if missing:
            raise BuildError(
                "missing toolchain: " + ", ".join(missing)
                + "\n  wasm32 builds need clang/clang++ and wasm-ld "
                  "(LLVM with the wasm32 target)."
            )

        self.objdir.mkdir(parents=True, exist_ok=True)
        objects = []

        for component in self.components:
            language = component["Language"]
            if language in ("Rust", "Wa", "Swift"):
                # Side modules: built by their own toolchain, shipped as bundles.
                if component["Optional"]:
                    print(
                        "panbuild: skipping %s (%s component, built out of tree)"
                        % (component["Name"], language)
                    )
                    continue
                raise BuildError(
                    component["Name"] + ": " + language + " kernel components "
                    "must be declared Optional and shipped as bundles"
                )

            for source_name in component["Sources"]:
                source = self.root / source_name
                object_path = self._object_path(component, source)
                object_path.parent.mkdir(parents=True, exist_ok=True)
                print("  %4s  %s" % (LANGUAGE_STEP[language], source_name))
                self._run(self._compile_command(component, source))
                objects.append(object_path)

        if not objects:
            raise BuildError("no objects to link")

        self.output.parent.mkdir(parents=True, exist_ok=True)
        ld = self.toolchain.get("LD", "wasm-ld")
        link = [
            ld,
            *[str(o) for o in objects],
            *[str(f) for f in (self.flags.get("LdFlags") or [])],
            "-o",
            str(self.output),
        ]
        print("  %4s  %s" % ("ld", self.output.relative_to(self.root)))
        self._run(link)

        self.bundle_output.mkdir(parents=True, exist_ok=True)
        for bundle in self.bundles:
            destination = self.bundle_output / Path(bundle).name
            if destination.exists():
                shutil.rmtree(destination)
            shutil.copytree(self.root / bundle, destination)
            print("  bundle  %s -> %s" % (bundle, destination.relative_to(self.root)))

        print("panbuild: built " + str(self.output.relative_to(self.root)))
        return 0

    # Backwards-compatible name used by older scripts.
    def BuildRecipe(self):
        return self.build()

    # -- host tests ------------------------------------------------------

    def test(self):
        config = self.tests.get("Host")
        if not isinstance(config, dict):
            raise BuildError("no host test configuration in the recipe")

        cc = str(config.get("CC", "gcc"))
        cxx = str(config.get("CXX", "g++"))
        flags = [str(f) for f in (config.get("Flags") or ["-std=c++17", "-O1", "-g"])]
        output = self.root / str(config.get("Output", "build/tests/pan_core_test"))
        test_objdir = self.objdir / "tests"

        missing = [tool for tool in (cc, cxx) if shutil.which(tool) is None]
        if missing:
            raise BuildError("missing host compiler: " + ", ".join(missing))

        test_objdir.mkdir(parents=True, exist_ok=True)
        output.parent.mkdir(parents=True, exist_ok=True)
        objects = []

        for source_name in config.get("Sources") or []:
            source = self.root / source_name
            language = language_for_source(source)
            compiler = cc if language == "C" else cxx
            object_path = test_objdir / (source.stem + ".o")
            if language == "C":
                # -std=c++17 in the shared flag list would be ignored by gcc
                # with a warning; use the C standard instead.
                language_flags = ["-std=c11"] + [
                    f for f in flags if not str(f).startswith("-std=")
                ]
            else:
                language_flags = flags
            print("  test  " + str(source_name))
            self._run([
                compiler, *language_flags, *self.include_args(),
                "-c", str(source), "-o", str(object_path),
            ])
            objects.append(object_path)

        self._run([cxx, *[str(o) for o in objects], "-o", str(output)])

        print("panbuild: running " + str(output.relative_to(self.root)))
        result = subprocess.run([str(output)], cwd=str(self.root))
        return result.returncode

    # -- misc ------------------------------------------------------------

    def clean(self):
        build_dir = self.root / "build"
        if build_dir.is_dir():
            shutil.rmtree(build_dir)
            print("panbuild: removed " + str(build_dir.relative_to(self.root)))
        return 0
