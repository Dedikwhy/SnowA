from PIL import Image

img = Image.open("photo.png").convert("RGBA").resize((160, 160))
w, h = img.size
with open("photo.h", "w") as f:
    f.write("#pragma once\n#include <stdint.h>\n\n")
    f.write(f"#define PHOTO_W {w}\n#define PHOTO_H {h}\n\n")
    f.write("static const uint32_t photo_pixels[PHOTO_W * PHOTO_H] = {\n")
    for i, (r, g, b, a) in enumerate(img.getdata()):
        val = (0xFF000000 if a > 127 else 0x00000000) | (r << 16) | (g << 8) | b
        sep = ",\n" if (i + 1) % 8 == 0 else ", "
        f.write(f"0x{val:08X}{sep}")
    f.write("\n};\n")