"""Build small U8g2 fonts from the efont tables in the pinned M5GFX package."""

import codecs
from pathlib import Path
import re


# Dictionary file, M5GFX font, language menu key. Menu names use their own
# native font even when a different language is active.
FONTS = (("ja", "ja", "Japanese"), ("zh", "cn", "Chinese"), ("ko", "kr", "Korean"))


def characters(path, native_key):
    rows = re.findall(r't\[Text::(\w+)\]\s*=\s*"([^"]*)"', path.read_text(encoding="utf-8"))
    foreign = {key for _, _, key in FONTS if key != native_key}
    return {ord(c) for key, text in rows if key not in foreign for c in text if ord(c) > 255}


def font_bytes(source, name):
    # M5GFX 0.3.1 stores these as adjacent C string literals with octal escapes.
    start = source.index(name.encode() + b"[")
    end = source.index(b'";\n', start)
    declaration, *lines = source[start:end + 1].splitlines()
    length = int(declaration.split(b"[")[1].split(b"]")[0])
    data = codecs.escape_decode(b"".join(line.strip()[1:-1] for line in lines))[0] + b"\0"
    if len(data) != length:
        raise ValueError(f"Unexpected M5GFX font format: {name}")
    return data


def subset(data, required, name):
    # Keep the 23-byte U8g2 header and Latin glyphs (numbers, BLE addresses,
    # RSSI, etc.). Each Unicode entry contains a big-endian code and byte size.
    table = 23 + int.from_bytes(data[21:23], "big")
    pos = table + int.from_bytes(data[table:table + 2], "big")
    result = bytearray(data[:table])
    # One lookup block, four bytes ahead, covering the entire BMP.
    result.extend(b"\x00\x04\xff\xff")
    missing = required.copy()
    while pos < len(data) - 2:
        code = int.from_bytes(data[pos:pos + 2], "big")
        length = data[pos + 2]
        if length < 3 or pos + length > len(data) - 2:
            raise ValueError(f"Invalid glyph offset in {name}")
        if code in required:
            result.extend(data[pos:pos + length])
            missing.discard(code)
        else:
            result[0] = (result[0] - 1) % 256  # U8g2 stores the low byte of the glyph count.
        pos += length
    if missing:
        raise ValueError(f"{name} lacks glyphs for {''.join(map(chr, sorted(missing)))}")
    result.extend(b"\0\0")
    return result


def generate(lang_dir, font_dir, output):
    lines = ["// Generated from M5GFX efont. See licenses/efont.txt.",
             "#pragma once", "namespace stick::glyphs {"]
    for locale, font, key in FONTS:
        required = characters(lang_dir / f"{locale}.h", key)
        source = (font_dir / f"lgfx_efont_{font}.c").read_bytes().replace(b"\r\n", b"\n")
        for size in (12, 16):
            name = f"lgfx_efont_{font}_{size}"
            data = subset(font_bytes(source, name), required, name)
            lines.append(f"inline constexpr uint8_t {locale}{size}Data[] = {{")
            for i in range(0, len(data), 24):
                lines.append("    " + ",".join(map(str, data[i:i + 24])) + ",")
            lines.append("};")
            lines.append(f"inline const lgfx::U8g2font {locale}{size}({locale}{size}Data);")
    lines.append("}  // namespace stick::glyphs\n")
    content = "\n".join(lines).encode()
    if not output.exists() or output.read_bytes() != content:
        output.parent.mkdir(parents=True, exist_ok=True)
        output.write_bytes(content)


Import("env")
if not env.IsCleanTarget():
    generated = Path(env.subst("$BUILD_DIR")) / "generated"
    m5gfx = Path(env.subst("$PROJECT_LIBDEPS_DIR/$PIOENV")) / "M5GFX"
    generate(Path(env.subst("$PROJECT_SRC_DIR")) / "lang",
             m5gfx / "src/lgfx/Fonts/efont", generated / "StickFonts.h")
    env.Append(CPPPATH=[str(generated)])
