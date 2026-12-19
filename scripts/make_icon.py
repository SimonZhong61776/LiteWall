"""Generate the LiteWall application icon (multi-resolution .ico)."""

from pathlib import Path

from PIL import Image, ImageDraw, ImageFilter


def lerp(a, b, t):
    return tuple(round(a[i] + (b[i] - a[i]) * t) for i in range(3))


def make_master(size=1024):
    # Vertical/diagonal gradient inside a rounded square.
    top = (19, 132, 122)
    bottom = (6, 43, 40)
    grad = Image.new("RGB", (size, size))
    px = grad.load()
    for y in range(size):
        for x in range(size):
            t = min(1.0, max(0.0, (0.62 * y + 0.38 * x) / size))
            px[x, y] = lerp(top, bottom, t)

    mask = Image.new("L", (size, size), 0)
    md = ImageDraw.Draw(mask)
    margin = round(size * 0.045)
    md.rounded_rectangle(
        (margin, margin, size - margin, size - margin),
        radius=round(size * 0.22),
        fill=255,
    )

    image = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    image.paste(grad, (0, 0), mask)

    # Soft aqua halo that reads as moving light.
    halo = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    hd = ImageDraw.Draw(halo)
    for radius, alpha in ((360, 20), (285, 26), (215, 30)):
        rr = round(size * radius / 1024)
        cx, cy = round(size * 0.50), round(size * 0.51)
        hd.ellipse((cx - rr, cy - rr, cx + rr, cy + rr), outline=(125, 235, 211, alpha), width=max(2, round(size * 0.035)))
    image = Image.alpha_composite(image, halo)

    # Rounded play triangle in warm white.
    tri = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    td = ImageDraw.Draw(tri)
    pts = [
        (round(size * 0.405), round(size * 0.305)),
        (round(size * 0.735), round(size * 0.500)),
        (round(size * 0.405), round(size * 0.695)),
    ]
    td.polygon(pts, fill=(249, 246, 236, 255))
    r = round(size * 0.040)
    for x, y in pts:
        td.ellipse((x - r, y - r, x + r, y + r), fill=(249, 246, 236, 255))
    # Close tiny seams between the rounded joints and the polygon.
    td.line(pts + [pts[0]], fill=(249, 246, 236, 255), width=round(size * 0.06), joint="curve")
    td.polygon(pts, fill=(249, 246, 236, 255))

    shadow = tri.filter(ImageFilter.GaussianBlur(round(size * 0.012)))
    shadow_alpha = shadow.getchannel("A").point(lambda v: round(v * 0.25))
    shadow.putalpha(shadow_alpha)
    dark = Image.new("RGBA", (size, size), (0, 22, 20, 255))
    shifted = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    shifted.paste(dark, (0, round(size * 0.018)), shadow.getchannel("A"))
    shifted.putalpha(shadow_alpha)
    image = Image.alpha_composite(image, shifted)
    image = Image.alpha_composite(image, tri)

    # Top-left soft highlight.
    highlight = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    hd = ImageDraw.Draw(highlight)
    hd.ellipse((round(size * -0.12), round(size * -0.22), round(size * 0.62), round(size * 0.46)), fill=(255, 255, 255, 20))
    highlight.putalpha(Image.composite(highlight.getchannel("A"), Image.new("L", (size, size), 0), mask))
    image = Image.alpha_composite(image, highlight)
    image.putalpha(mask)
    return image


def main():
    root = Path(__file__).resolve().parent.parent
    master = make_master(512)
    sizes = [16, 20, 24, 32, 40, 48, 64, 128, 256]
    out = root / "src" / "app.ico"
    master.resize((256, 256), Image.Resampling.LANCZOS).save(
        out, format="ICO", sizes=[(s, s) for s in sizes]
    )
    print(f"wrote {out} ({out.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
