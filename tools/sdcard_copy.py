#!/usr/bin/env python3
"""Copy the .nex onto the SD-card image JNext boots NextZXOS from, so the Browser loads the
latest build.  The image: IMAGE, or (empty) jnext.conf's sd_card_path; "none" turns the copy off.
Not while a JNext has the image open: writing a mounted image can leave NextZXOS's view of the
card out of step with it (the Browser listing a file the loader then cannot open) - the copy is
skipped, with a warning, and the build goes on (with no STAMP, so the next build tries again).
Otherwise writes STAMP (what was done) for ninja.
Usage: sdcard_copy.py NEX IMAGE DEST JNEXT STAMP"""
import os
import subprocess
import sys

nex, image, dest, jnext, stamp = sys.argv[1:6]


def done(msg):
    print(f"sdcard: {msg}")
    open(stamp, "w").write(msg + "\n")
    sys.exit(0)


if image == "none":
    done("copy turned off (meson configure -Dsdcard=none)")
if not image:
    conf = os.path.expanduser("~/.jnext/jnext.conf")
    if os.path.exists(conf):
        for line in open(conf):
            if line.startswith("sd_card_path="):
                image = line.split("=", 1)[1].strip()
if not image or not os.path.exists(image):
    done(f"no SD-card image ({image or 'none in ~/.jnext/jnext.conf'}): not copied")
if not os.path.exists(jnext):
    done(f"no JNext at {jnext}: not copied")

# a JNext with the image open?
users = subprocess.run(["lsof", "-t", image], capture_output=True, text=True).stdout.split()
if users:
    print(f"sdcard: WARNING - {image} is open (process {', '.join(users)}): {nex} not copied; "
          f"close JNext and build again", file=sys.stderr)
    if os.path.exists(stamp):
        os.remove(stamp)  # (no stamp: the next build tries again)
    sys.exit(0)

r = subprocess.run([jnext, "--sdcard", image, "--sdcard-file-add", nex, "--sdcard-file-dest", dest,
                    "--sdcard-file-force"], capture_output=True, text=True)
if r.returncode:
    sys.stderr.write(r.stdout + r.stderr)
    sys.exit(r.returncode)
done(f"{os.path.basename(nex)} copied to {dest} in {image}")
