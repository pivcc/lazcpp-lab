import pathlib, struct, zlib, sys

work = pathlib.Path(sys.argv[1])
img_dir = work / "corpus-img-seeded"
lfm_dir = work / "corpus-lfm-seeded"
img_dir.mkdir(parents=True, exist_ok=True)
lfm_dir.mkdir(parents=True, exist_ok=True)

def w_img(name, sel, payload):
    (img_dir / name).write_bytes(bytes([sel]) + payload)

def png_chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)

png = (
    b"\x89PNG\r\n\x1a\n"
    + png_chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 6, 0, 0, 0))
    + png_chunk(b"IDAT", zlib.compress(b"\x00\xff\x00\x00\xff"))
    + png_chunk(b"IEND", b"")
)
w_img("seed_png", 0, png)

bmp_pix = b"\xff\x00\x00\x00\xff\x00\x00\x00\x00\x00\xff\x00\xff\xff\xff\x00"
bmp = (
    b"BM"
    + struct.pack("<IHHI", 54 + len(bmp_pix), 0, 0, 54)
    + struct.pack("<IIIHHIIIIII", 40, 2, 2, 1, 24, 0, len(bmp_pix), 2835, 2835, 0, 0)
    + bmp_pix
)
w_img("seed_bmp", 2, bmp)

ico_dib = (
    struct.pack("<IIIHHIIIIII", 40, 1, 2, 1, 32, 0, 8, 0, 0, 0, 0)
    + b"\x00\x00\xff\xff"
    + b"\x00\x00\x00\x00"
)
ico = struct.pack("<HHH", 0, 1, 1) + struct.pack("<BBBBHHII", 1, 1, 0, 0, 1, 32, len(ico_dib), 22) + ico_dib
w_img("seed_ico", 3, ico)

gif = b"GIF89a\x01\x00\x01\x00\x80\x00\x00\xff\x00\x00\x00\x00\x00!\xf9\x04\x00\x00\x00\x00\x00,\x00\x00\x00\x00\x01\x00\x01\x00\x00\x02\x02D\x01\x00;"
w_img("seed_gif", 4, gif)

xpm = b"/* XPM */\nstatic char *x[] = {\n\"1 1 1 1\",\n\"  c #000000\",\n\" \"};\n"
w_img("seed_xpm", 5, xpm)

pnm = b"P6\n2 2\n255\n" + b"\xff\x00\x00\x00\xff\x00\x00\x00\xff\xff\xff\xff"
w_img("seed_pnm", 6, pnm)

tga = struct.pack("<BBBHHBHHHHBB", 0, 0, 2, 0, 0, 0, 0, 0, 2, 2, 24, 0) + b"\x00\x00\xff" * 4
w_img("seed_tga", 7, tga)

tif = (
    b"II*\x00" + struct.pack("<I", 8) + struct.pack("<H", 6)
    + struct.pack("<HHII", 256, 3, 1, 1)
    + struct.pack("<HHII", 257, 3, 1, 1)
    + struct.pack("<HHII", 258, 3, 3, 86)
    + struct.pack("<HHII", 262, 3, 1, 2)
    + struct.pack("<HHII", 273, 4, 1, 92)
    + struct.pack("<HHII", 277, 3, 1, 3)
    + struct.pack("<I", 0) + struct.pack("<HHH", 8, 8, 8) + b"\xff\x00\x00"
)
w_img("seed_tif", 8, tif)

# Tiny JPEG SOI/EOI + APP0 header seed
jpg = b"\xff\xd8\xff\xe0\x00\x10JFIF\x00\x01\x01\x00\x00\x01\x00\x01\x00\x00\xff\xdb\x00\x43\x00" + (b"\x01" * 64) + b"\xff\xc0\x00\x11\x08\x00\x01\x00\x01\x03\x01\x11\x00\x02\x11\x00\x03\x11\x00\xff\xd9"
w_img("seed_jpg", 1, jpg)

def ps(s):
    b = s.encode()
    return bytes([len(b)]) + b

tpf = b"TPF0" + ps("TForm") + ps("SF") + ps("Caption") + b"\x06" + ps("Hi") + b"\x00" + ps("TButton") + ps("B") + b"\x00\x00\x00"
(lfm_dir / "seed.tpf0").write_bytes(tpf)
print("Seeded images:", len(list(img_dir.iterdir())), "LFM:", len(list(lfm_dir.iterdir())))
