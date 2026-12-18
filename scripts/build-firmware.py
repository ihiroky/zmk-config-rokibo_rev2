from pathlib import Path
import shutil
import subprocess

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


def main():
    config = workspace / "config"
    config.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(repo / "config/west.yml", config / "west.yml")
    if not (workspace / ".west").is_dir():
        run("west", "init", "-l", "config")
    run("west", "update", "--fetch-opt=--filter=tree:0")

    apply_patch("zmk", "zmk-dya-split-reconnect.patch")
    apply_patch("zmk", "zmk-dya-studio-uart.patch")
    apply_patch("zmk-feature-custom-settings", "zmk-custom-settings-relay-payload.patch")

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
            f"-DZMK_EXTRA_MODULES={repo}",
            f"-DSHIELD={target['shield']}",
        )
        shutil.copyfile(build_dir / "zephyr/zmk.uf2", artifacts / f"{name}.uf2")


if __name__ == "__main__":
    main()
