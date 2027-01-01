"""Entpackt die Hintergründe und bindet sie als Binärdaten ein, unter den Namen, die ESP-IDF vergibt."""
import os
import sys

import numpy as np
from PIL import Image

quelle = sys.argv[1]
os.makedirs("bau/bilder", exist_ok=True)
with open("bau/bilder.S", "w") as s:
    s.write(".section .rodata\n")
    for name in ("start", "bild", "gaming", "tools"):
        for art in ("scharf", "weich"):
            a = np.asarray(Image.open(f"{quelle}/{name}_{art}.jpg").convert("YCbCr")).astype(float)
            # Der Decoder des P4 rechnet mit eingeschränktem Umfang
            y, cb, cr = (a[..., 0] - 16) * 255 / 219, (a[..., 1] - 128) * 255 / 224, (a[..., 2] - 128) * 255 / 224
            rgb = np.stack([y + 1.402 * cr, y - 0.344136 * cb - 0.714136 * cr, y + 1.772 * cb], -1)
            datei = f"bau/bilder/{name}_{art}.rgb"
            np.clip(np.rint(rgb), 0, 255).astype(np.uint8).tofile(datei)
            k = f"_binary_{name}_{art}_jpg"
            s.write(f'.global {k}_start\n.global {k}_end\n{k}_start:\n.incbin "{datei}"\n{k}_end:\n')
    s.write('.section .note.GNU-stack,"",@progbits\n')
