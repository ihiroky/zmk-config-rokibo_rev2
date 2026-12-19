"""Generate licenses/THIRD_PARTY_LICENSES.txt from the DYA Studio west workspace.

Run scripts/build-firmware.py first so that .zmk/dya-studio holds the pinned
sources. The component list covers what the firmware builds link in.
"""

from pathlib import Path
import re
import subprocess


repo = Path(__file__).resolve().parents[1]
workspace = repo / ".zmk/dya-studio"
output = repo / "licenses/THIRD_PARTY_LICENSES.txt"

# (name, path in workspace, upstream, license, license source)
# license source: a file path, or ("header", path) to take a source header comment.
COMPONENTS = [
    ("ZMK Firmware (cormoran fork, main+dya)", "zmk",
     "https://github.com/cormoran/zmk", "MIT", "zmk/LICENSE"),
    ("ZMK Studio messages", "modules/msgs/zmk-studio-messages",
     "https://github.com/zmkfirmware/zmk-studio-messages", "MIT",
     "modules/msgs/zmk-studio-messages/LICENSE"),
    ("zmk-driver-pmw3610-with-custom-studio-rpc", "zmk-driver-pmw3610-with-custom-studio-rpc",
     "https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc", "MIT",
     "zmk-driver-pmw3610-with-custom-studio-rpc/LICENSE"),
    ("zmk-feature-custom-settings", "zmk-feature-custom-settings",
     "https://github.com/cormoran/zmk-feature-custom-settings", "MIT",
     "zmk-feature-custom-settings/LICENSE"),
    ("zmk-feature-runtime-macro", "zmk-feature-runtime-macro",
     "https://github.com/cormoran/zmk-feature-runtime-macro", "MIT",
     "zmk-feature-runtime-macro/LICENSE"),
    ("zmk-feature-runtime-combo", "zmk-feature-runtime-combo",
     "https://github.com/cormoran/zmk-feature-runtime-combo", "MIT",
     "zmk-feature-runtime-combo/LICENSE"),
    ("zmk-module-ble-management", "zmk-module-ble-management",
     "https://github.com/cormoran/zmk-module-ble-management", "MIT",
     "zmk-module-ble-management/LICENSE"),
    ("zmk-module-runtime-input-processor", "zmk-module-runtime-input-processor",
     "https://github.com/cormoran/zmk-module-runtime-input-processor", "MIT",
     "zmk-module-runtime-input-processor/LICENSE"),
    ("zmk-rgbled-widget", "zmk-rgbled-widget",
     "https://github.com/caksoylar/zmk-rgbled-widget", "MIT",
     "zmk-rgbled-widget/LICENSE"),
    ("Zephyr RTOS (cormoran fork)", "zephyr",
     "https://github.com/cormoran/zephyr", "Apache-2.0", "zephyr/LICENSE"),
    ("Mbed TLS", "modules/crypto/mbedtls",
     "https://github.com/Mbed-TLS/mbedtls", "Apache-2.0 (elected from Apache-2.0 OR GPL-2.0-or-later)",
     None),
    ("CMSIS", "modules/hal/cmsis",
     "https://github.com/zephyrproject-rtos/cmsis", "Apache-2.0", None),
    ("Nordic nrfx / MDK (hal_nordic)", "modules/hal/nordic",
     "https://github.com/zephyrproject-rtos/hal_nordic", "BSD-3-Clause (some MDK files Apache-2.0)",
     ("header", "modules/hal/nordic/nrfx/hal/nrf_gpio.h")),
    ("nanopb", "modules/lib/nanopb",
     "https://github.com/nanopb/nanopb", "Zlib", "modules/lib/nanopb/LICENSE.txt"),
    ("picolibc", "modules/lib/picolibc",
     "https://github.com/picolibc/picolibc", "BSD-3-Clause and other permissive licenses",
     "modules/lib/picolibc/COPYING.picolibc"),
]

APACHE_TEXT = "zephyr/LICENSE"
RULE = "=" * 78


def revision(path):
    result = subprocess.run(
        ("git", "-C", workspace / path, "rev-parse", "HEAD"),
        capture_output=True, text=True, check=True,
    )
    return result.stdout.strip()


def header_comment(path):
    text = (workspace / path).read_text()
    block = re.match(r"\s*/\*(.*?)\*/", text, re.S).group(1)
    lines = [re.sub(r"^\s*\* ?", "", line) for line in block.splitlines()]
    return "\n".join(lines).strip()


def license_text(source):
    if isinstance(source, tuple):
        return header_comment(source[1])
    return (workspace / source).read_text().strip()


def main():
    out = [
        "THIRD-PARTY SOFTWARE NOTICES AND LICENSES",
        "",
        "本製品のファームウェアには、以下のオープンソースソフトウェアが含まれています。",
        "各ソフトウェアの著作権は、それぞれの著作権者に帰属します。",
        "This product's firmware includes the open source software listed below.",
        "",
        "ZMK、zmk-feature-custom-settings、zmk-feature-runtime-combo には、本製品向けのパッチを適用しています。",
        "Patches for this product are applied to ZMK, zmk-feature-custom-settings, and zmk-feature-runtime-combo.",
        "",
        RULE,
        "COMPONENTS",
        RULE,
        "",
    ]
    for name, path, url, spdx, _ in COMPONENTS:
        out += [name, f"  License : {spdx}", f"  Source  : {url}",
                f"  Commit  : {revision(path)}", ""]

    for name, path, url, spdx, source in COMPONENTS:
        if source is None:
            continue
        out += [RULE, f"{name}  ({spdx})", RULE, "", license_text(source), ""]

    users = ", ".join(n for n, *_, spdx, _ in COMPONENTS if "Apache-2.0" in spdx)
    out += [RULE, f"Apache License 2.0  (applies to: {users})", RULE, "",
            license_text(APACHE_TEXT), ""]

    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(out))
    print(f"wrote {output.relative_to(repo)}")


if __name__ == "__main__":
    main()
