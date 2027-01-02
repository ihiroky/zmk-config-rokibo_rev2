"""Run the tests and build every target in build.yaml.

Usage: python3 scripts/build-firmware.py [--local-module PATH ...]

--local-module builds with a local checkout of a module in config/west.yml
(for example ../zmk-module-runtime-input-processor) instead of the pinned revision.
The checkout must be visible inside the build container.
"""

from pathlib import Path
import argparse
import shutil
import subprocess
import tempfile

import yaml


repo = Path(__file__).resolve().parents[1]
workspace = repo / ".zmk/dya-studio"
output = repo / "build/dya-studio"
artifacts = output / "firmware"


def run(*args, cwd=workspace):
    subprocess.run(args, cwd=cwd, check=True)


def apply_patch(project, filename):
    patch = repo / "patches" / filename
    source = workspace / project
    applied = subprocess.run(
        ("git", "apply", "--reverse", "--check", patch),
        cwd=source,
        capture_output=True,
    )
    if applied.returncode != 0:
        run("git", "apply", patch, cwd=source)


def prepare_workspace(local_modules=()):
    config = workspace / "config"
    config.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(repo / "config/west.yml", config / "west.yml")
    if not (workspace / ".west").is_dir():
        run("west", "init", "-l", "config")
    # Deactivate the west projects replaced by local checkouts, so that west
    # neither fetches them nor passes them to Zephyr as modules.
    if local_modules:
        run("west", "config", "--", "manifest.project-filter",
            ",".join(f"-{path.name}" for path in local_modules))
    else:
        subprocess.run(("west", "config", "-d", "manifest.project-filter"),
                       cwd=workspace, capture_output=True)
    run("west", "update", "--fetch-opt=--filter=tree:0")

    apply_patch("zmk", "zmk-dya-split-reconnect.patch")
    apply_patch("zmk", "zmk-dya-studio-uart.patch")
    apply_patch("zmk", "zmk-keymap-reset.patch")


def run_test(name, modules):
    """Run a test from tests/ in a firmware for the build host."""
    build_dir = output / f"test-{name}"
    run("west", "build", "-p", "always", "-s", "zmk/app", "-d", str(build_dir),
        "-b", "native_sim//zmk_test_mock", "--",
        f"-DZephyr_DIR={workspace / 'zephyr/share/zephyr-package/cmake'}",
        f"-DZMK_CONFIG={repo / 'tests' / name}",
        f"-DZMK_EXTRA_MODULES={';'.join(map(str, [repo / 'tests' / name, *modules]))}")
    # The simulated flash is a file in the working directory. Start with an empty one.
    with tempfile.TemporaryDirectory() as directory:
        test = subprocess.run([build_dir / "zephyr/zmk.exe"], capture_output=True, text=True,
                              timeout=60, cwd=directory)
    if f"{name} test: ok" not in test.stdout:
        raise SystemExit(test.stdout[-4000:] + f"\nThe {name} test failed")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--local-module", action="append", default=[], type=Path,
                        metavar="PATH", help="use a local checkout of a west project")
    local_modules = [path.resolve() for path in parser.parse_args().local_module]
    for path in local_modules:
        if not (path / "zephyr/module.yml").is_file():
            parser.error(f"{path} is not a Zephyr module")
    prepare_workspace(local_modules)

    for name in ("display", "reset", "reset-ids"):
        run_test(name, local_modules)
    extra_modules = ";".join(str(path) for path in [repo, *local_modules])
    targets = yaml.safe_load((repo / "build.yaml").read_text())["include"]
    artifacts.mkdir(parents=True, exist_ok=True)
    for target in targets:
        name = target["artifact-name"]
        build_dir = output / name
        args = ["west", "build", "-p", "always", "-s", "zmk/app", "-d", str(build_dir),
                "-b", target["board"]]
        if snippet := target.get("snippet"):
            args.extend(("-S", snippet))
        run(
            *args,
            "--",
            f"-DZephyr_DIR={workspace / 'zephyr/share/zephyr-package/cmake'}",
            f"-DZMK_CONFIG={repo / 'config'}",
            f"-DZMK_EXTRA_MODULES={extra_modules}",
            f"-DSHIELD={target['shield']}",
        )
        shutil.copyfile(build_dir / "zephyr/zmk.uf2", artifacts / f"{name}.uf2")


if __name__ == "__main__":
    main()
