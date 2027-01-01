"""Macht aus den Rohbildern in aus/ PNG-Dateien. Mit Argumenten: Bogen.png Name Name ... legt mehrere nebeneinander."""
import glob
import sys

import numpy as np
from PIL import Image

for f in glob.glob("aus/*.raw"):
    p = np.fromfile(f, np.uint16).reshape(600, 1024)
    rgb = np.stack([(p >> 11) * 255 // 31, ((p >> 5) & 63) * 255 // 63, (p & 31) * 255 // 31], -1)
    Image.fromarray(rgb.astype(np.uint8)).save(f[:-3] + "png")
if len(sys.argv) > 2:
    namen = sys.argv[2:]
    bogen = Image.new("RGB", (2048, 600 * ((len(namen) + 1) // 2)))
    for i, n in enumerate(namen):
        bogen.paste(Image.open(f"aus/{n}.png"), (i % 2 * 1024, i // 2 * 600))
    bogen.save(sys.argv[1])
