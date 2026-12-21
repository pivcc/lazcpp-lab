import pathlib, struct, zlib, sys

work = pathlib.Path(sys.argv[1])
img_dir = work / "corpus-img-seeded"
lfm_dir = work / "corpus-lfm-seeded"
rtti_dir = work / "corpus-rtti-seeded"
img_dir.mkdir(parents=True, exist_ok=True)
lfm_dir.mkdir(parents=True, exist_ok=True)
rtti_dir.mkdir(parents=True, exist_ok=True)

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
(lfm_dir / "basic.lfm").write_text(
    "object F: TForm\n  Width = 300\n  Height = 200\n  object B: TButton\n    Caption = 'OK'\n  end\nend\n",
    encoding="utf-8",
)
(lfm_dir / "lab18.lfm").write_text(
    "object SeedF: TForm\n  Width = #00\n  Height = 200\n  object B1: TButton\n    Caption = ('hi'\n (end\nend\n",
    encoding="utf-8",
)
(lfm_dir / "named_end.lfm").write_text(
    "object end: TButton\n  Caption = 'ok'\nend\n",
    encoding="utf-8",
)

def w_rtti(name, data):
    (rtti_dir / name).write_bytes(data)

def rtti_op(w_idx, p_idx, op, arg, extra=b""):
    return bytes([w_idx, p_idx, op, arg]) + extra

# Cover op=0..12 across key widget indices (TForm=0, TLabel=4, TComboBox=7,
# TStringGrid=13, TTreeView=14, TListView=15, TPageControl=18, TSynEdit=22,
# TChart=23, TLazLedGauge=24) with benign length-matched payloads.
w_rtti("seed_int_float", (
    rtti_op(0, 4, 0, 1) +    # TForm Width set_int(1)
    rtti_op(0, 4, 1, 0) +    # TForm Width get_int
    rtti_op(4, 24, 2, 2) +   # TLabel Font.Size set_float(1.5)
    rtti_op(4, 24, 3, 0) +   # TLabel Font.Size get_float
    rtti_op(24, 41, 0, 5)    # TLazLedGauge Value set_int(kExtInts[5] == 32767)
))
w_rtti("seed_str_obj", (
    rtti_op(0, 0, 4, 8, b"HelloLab") +    # TForm Caption set_str (mode=0, len=8)
    rtti_op(0, 0, 5, 0) +                 # TForm Caption get_str
    rtti_op(7, 65, 6, 0) +                # TComboBox Font.NonExistent get_obj
    rtti_op(22, 0, 7, 0) +                # TSynEdit Caption prop_exists
    rtti_op(23, 62, 4, 0)                 # TChart Title set_str (mode=0, len=0)
))
w_rtti("seed_raw_prop", (
    rtti_op(1, 0, 0x80 | 7, 7, b"Caption") +            # raw prop_exists("Caption")
    rtti_op(2, 0, 0x80 | 5, 4, b"Text") +               # raw prop_get_str("Text")
    rtti_op(4, 0, 0x80 | 4, 4, b"Hint" + b"abcd")       # raw prop_set_str("Hint", mode=4 bidi Arabic; consumes 4B payload)
))
w_rtti("seed_bounds_methods", (
    rtti_op(1, 4, 8, 0) +    # TButton set_bounds (non-TForm)
    rtti_op(1, 0, 9, 5) +    # TButton call_method("Invalidate")
    rtti_op(2, 0, 9, 7)      # TEdit call_method("BeginUpdate"+"EndUpdate")
))
w_rtti("seed_containers", (
    rtti_op(13, 2, 10, 1) +  # TStringGrid set/get cell
    rtti_op(14, 0, 10, 0) +  # TTreeView add root
    rtti_op(15, 0, 10, 0) +  # TListView add item + sub
    rtti_op(7, 0, 11, 0) +   # TComboBox Items add
    rtti_op(18, 0, 12, 0)    # TPageControl add tab + set active
))

print(
    "Seeded images:", len(list(img_dir.iterdir())),
    "LFM:", len(list(lfm_dir.iterdir())),
    "RTTI:", len(list(rtti_dir.iterdir())),
)
