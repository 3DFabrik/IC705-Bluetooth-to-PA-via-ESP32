# Fuegt Bootloader, Partitionstabelle, OTA-Daten und Anwendung zu einem
# einzigen Image zusammen, das ab Adresse 0x0 geflasht werden kann.

Import("env")

import os
import shutil
import subprocess

board = env.BoardConfig()
project_dir = env["PROJECT_DIR"]
build_dir = env.subst("$BUILD_DIR")
prog_name = env.subst("${PROGNAME}")
firmware_bin = os.path.join(build_dir, prog_name + ".bin")
dist_dir = os.path.join(project_dir, "dist")
merged_name = "IC705-XPA125B.bin"
merged_bin = os.path.join(dist_dir, merged_name)
update_bin = os.path.join(dist_dir, "firmware.bin")


def _flash_images():
    images = []
    for offset, image in env.get("FLASH_EXTRA_IMAGES", []):
        images.append((str(offset), env.subst(str(image))))

    app_offset = env.subst("$ESP32_APP_OFFSET")
    if not app_offset or app_offset == "$ESP32_APP_OFFSET":
        app_offset = board.get("upload.offset_address", "0x10000")
    images.append((str(app_offset), firmware_bin))

    if len(images) == 1:
        images = [
            ("0x1000", os.path.join(build_dir, "bootloader.bin")),
            ("0x8000", os.path.join(build_dir, "partitions.bin")),
            ("0x10000", firmware_bin),
        ]
    return images


def merge_bin_action(source, target, env):
    missing = [path for _, path in _flash_images() if not os.path.isfile(path)]
    if missing:
        raise Exception("Flash-Dateien fehlen: " + ", ".join(missing))

    os.makedirs(dist_dir, exist_ok=True)

    cmd = [
        env.subst("$PYTHONEXE"),
        env.subst("$UPLOADER"),
        "--chip",
        board.get("build.mcu", "esp32"),
        "merge_bin",
        "-o",
        merged_bin,
        "--flash_mode",
        "keep",
        "--flash_freq",
        "keep",
        "--flash_size",
        "keep",
    ]
    for offset, path in _flash_images():
        cmd.extend([offset, path])

    print("Merge flash image ->", merged_bin)
    subprocess.check_call(cmd)
    shutil.copy2(firmware_bin, update_bin)
    print("Update image ->", update_bin)


env.AddPostAction(firmware_bin, merge_bin_action)
env.AddCustomTarget(
    name="mergebin",
    dependencies=firmware_bin,
    actions=merge_bin_action,
    title="Merge binary",
    description="Build combined flash image",
    always_build=True,
)
