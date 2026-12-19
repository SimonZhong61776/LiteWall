"""Create a small, seamless loop used for testing and bundled as a demo wallpaper."""

from pathlib import Path
import subprocess
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter


W, H, FPS, SECONDS = 1280, 720, 24, 8
N = FPS * SECONDS
OUT = Path(__file__).resolve().parent.parent / "samples" / "qingmu_aurora_demo.mp4"
OUT.parent.mkdir(parents=True, exist_ok=True)


def palette_colors():
    # Deep nocturne blue -> pine teal -> soft mint -> warm moon.
    return {
        "sky_top": np.array([5, 17, 36], dtype=np.float32),
        "sky_bottom": np.array([8, 50, 58], dtype=np.float32),
        "mint": np.array([96, 255, 199], dtype=np.float32),
        "teal": np.array([25, 173, 182], dtype=np.float32),
        "violet": np.array([126, 107, 255], dtype=np.float32),
        "warm": np.array([255, 209, 146], dtype=np.float32),
    }


def make_base():
    colors = palette_colors()
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    xn, yn = xx / W, yy / H
    bg = colors["sky_top"][None, None, :] * (1 - yn[..., None]) + colors["sky_bottom"][None, None, :] * yn[..., None]

    # Broadcast-style soft aurora glow bands, static part.
    glow = np.exp(-(((xn - 0.70) / 0.42) ** 2 + ((yn - 0.22) / 0.36) ** 2))
    bg += glow[..., None] * np.array([5.0, 21.0, 28.0], dtype=np.float32)
    glow2 = np.exp(-(((xn - 0.24) / 0.36) ** 2 + ((yn - 0.72) / 0.28) ** 2))
    bg += glow2[..., None] * np.array([8.0, 20.0, 23.0], dtype=np.float32)

    # Moon and its halo.
    moon_r = np.sqrt((xn - 0.79) ** 2 * (W / H) ** 2 + (yn - 0.22) ** 2)
    halo = np.exp(-(moon_r / 0.115) ** 2) * 0.55 + np.exp(-(moon_r / 0.060) ** 2) * 0.35
    bg += halo[..., None] * np.array([55.0, 47.0, 34.0], dtype=np.float32)
    disc = moon_r < 0.032
    bg[disc] = colors["warm"] * 0.96

    # Stars: deterministic small specks mostly in the upper sky.
    rng = np.random.default_rng(91827)
    star = Image.new("RGB", (W, H), (0, 0, 0))
    draw = ImageDraw.Draw(star)
    for _ in range(150):
        sx = int(rng.uniform(0, W))
        sy = int(rng.uniform(0, H * 0.62))
        if ((sx / W - 0.79) ** 2 * (W / H) ** 2 + (sy / H - 0.22) ** 2) < 0.05 ** 2:
            continue
        radius = rng.choice([1, 1, 1, 2])
        brightness = int(rng.uniform(70, 190))
        draw.ellipse((sx, sy, sx + radius, sy + radius), fill=(brightness, brightness, brightness))
    star_arr = np.asarray(star.filter(ImageFilter.GaussianBlur(0.55)), dtype=np.float32)
    bg += star_arr

    # Mountain silhouettes: three soft ridges with atmospheric depth.
    ridges = [
        (0.68, 0.055, 0.9, 0.35, np.array([8, 32, 43], dtype=np.float32)),
        (0.75, 0.045, 1.4, 1.10, np.array([6, 25, 34], dtype=np.float32)),
        (0.83, 0.050, 2.1, 2.40, np.array([4, 17, 25], dtype=np.float32)),
    ]
    for base, amp, freq, phase, color in ridges:
        ridge = base + amp * np.sin(xn * freq * 2 * np.pi + phase) + amp * 0.45 * np.sin(xn * freq * 2.7 * np.pi + phase * 1.7)
        mask = np.clip((yn - ridge) / 0.004, 0, 1)
        mask = mask * mask * (3 - 2 * mask)
        bg = bg * (1 - mask[..., None]) + color[None, None, :] * mask[..., None]
    # Thin mist line along the first ridge.
    first = ridges[0][0] + ridges[0][1] * np.sin(xn * ridges[0][2] * 2 * np.pi + ridges[0][3])
    mist = np.exp(-((yn - first - 0.018) / 0.018) ** 2) * 0.12
    bg += mist[..., None] * np.array([50.0, 97.0, 92.0], dtype=np.float32)
    return np.clip(bg, 0, 255).astype(np.float32), xx, yy, xn, yn


BASE, XX, YY, XN, YN = make_base()
COLORS = palette_colors()

# Aurora ribbons: (height at left, slope, amplitude, wavelength, vertical thickness, color, phase, temporal harmonics)
RIBBONS = [
    (0.275, 0.012, 0.055, 1.15, 0.070, COLORS["mint"], 0.2, 1),
    (0.405, -0.010, 0.050, 1.45, 0.052, COLORS["teal"], 1.9, 1),
    (0.545, 0.018, 0.042, 1.75, 0.040, COLORS["violet"], 3.4, 2),
]


def render_frame(i):
    t = 2 * np.pi * i / N
    img = BASE.copy()
    for idx, (base, slope, amp, wavelength, thick, color, phase, harm) in enumerate(RIBBONS):
        drift = 1.0 if idx % 2 == 0 else -1.0
        center = (base + slope * XN + amp * np.sin(XN * wavelength * 2 * np.pi + phase + drift * t)
                  + amp * 0.45 * np.sin(XN * wavelength * 2.6 * np.pi - drift * t * harm + phase * 2.2)
                  + 0.020 * np.sin(t + idx))
        # Valleys deepen toward the mountains; the image stays brighter at the top of each curtain.
        curtain = np.exp(-((YN - center) / (thick * (1 + 0.20 * np.sin(XN * 4.0 + phase + t * harm)))) ** 2)
        # Vertical rays move slowly across each ribbon.
        rays = 0.62 + 0.38 * np.sin(XN * (18 + idx * 5) * 2 * np.pi + phase * 3 + drift * t * (1 + idx % 2))
        rays *= 0.72 + 0.28 * np.sin(XN * 41.0 * 2 * np.pi - t * 2.0 + phase)
        alpha = curtain * np.clip(rays, 0, 1) * (0.31 - idx * 0.035)
        # Blend additively, biased toward the upper edge for a natural curtain fade.
        fade = np.clip(1.0 - (YN - center) * 1.8, 0.25, 1.0)
        alpha = alpha * fade
        img += alpha[..., None] * color[None, None, :]
        # Bright crest line.
        crest = np.exp(-((YN - center - 0.008) / (thick * 0.16)) ** 2) * 6.0
        img += crest[..., None] * np.array([190.0, 255.0, 229.0], dtype=np.float32)

    # Subtle twinkles in the lower sky.
    twinkle = (np.sin(t * 2 + XN[::2, ::2] * 19.0 + YN[::2, ::2] * 11.0) * 0.5 + 0.5) * 0.020
    img[::2, ::2] += twinkle[..., None] * np.array([90.0, 145.0, 140.0], dtype=np.float32)

    # Gentle vignette and film grain.
    r2 = ((XN - 0.5) * 1.05) ** 2 + ((YN - 0.48) * 0.85) ** 2
    img *= (1.0 - 0.24 * np.clip(r2 * 1.45, 0, 1))[..., None]
    rng = np.random.default_rng(1000 + i)
    grain = rng.normal(0, 0.85, (H, W, 1)).astype(np.float32)
    img += grain
    return np.clip(img, 0, 255).astype(np.uint8)


def main():
    ffmpeg = "ffmpeg"
    cmd = [
        ffmpeg, "-y", "-loglevel", "error",
        "-f", "rawvideo", "-vcodec", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{W}x{H}", "-r", str(FPS), "-i", "-",
        "-an", "-c:v", "libx264", "-preset", "slow", "-crf", "24", "-pix_fmt", "yuv420p",
        "-profile:v", "high", "-level", "4.0", "-movflags", "+faststart", "-g", str(FPS * 2),
        str(OUT),
    ]
    proc = subprocess.Popen(cmd, stdin=subprocess.PIPE)
    for i in range(N):
        proc.stdin.write(render_frame(i).tobytes())
        if i % 24 == 0:
            print(f"frame {i}/{N}", flush=True)
    proc.stdin.close()
    raise SystemExit(proc.wait())


if __name__ == "__main__":
    main()
