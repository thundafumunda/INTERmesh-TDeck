Import("env")
import os
import shutil

def export_launcher_bin(source, target, env):
    build_dir = env.subst("$BUILD_DIR")
    src_bin = os.path.join(build_dir, "firmware.bin")
    dist_dir = os.path.join(env.subst("$PROJECT_DIR"), "dist")
    os.makedirs(dist_dir, exist_ok=True)
    out_bin = os.path.join(dist_dir, "INTERmesh-TDeckPlus-Launcher.bin")

    if not os.path.exists(src_bin):
        print("[INTERmesh] WARNING: firmware.bin not found yet.")
        return

    shutil.copy2(src_bin, out_bin)
    size = os.path.getsize(out_bin)
    with open(out_bin, "rb") as f:
        magic = f.read(1)

    print("=" * 72)
    print(f"[INTERmesh] bmorcelli/Launcher App Binary Ready!")
    print(f"  File : {out_bin}")
    print(f"  Size : {size:,} bytes ({size / (1024 * 1024):.2f} MB)")
    valid = magic == bytes([0xE9])
    print(f"  Magic: 0x{magic.hex().upper()} ({'VALID ESP32-S3 App Image' if valid else 'CHECK IMAGE!'})")
    print("  Flash: Upload via Launcher WUI (IP login) or copy to SD card -> Install")
    print("=" * 72)

env.AddPostAction("$BUILD_DIR/${PROGNAME}.bin", export_launcher_bin)
