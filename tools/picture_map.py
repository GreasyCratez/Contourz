"""Makes the Greasy terrain's two source pictures from the owner's chrome Greasy.wtf artwork (run by hand, once; the
normal build only reads the results in tools/terrain_art/):

    python tools/picture_map.py "<chrome cutout, transparent>.png" "<the same over the lake>.png"

greasy.png         1008 x 1008: the lake with the lettering above the crate, so the wide artwork fills the square map
greasy_height.png  256 x 256: how high the ground is, 0..255: the chrome as rounded tubes standing on the lake scene
"""
import pathlib
import sys

import numpy as np
from PIL import Image, ImageFilter

OUT = pathlib.Path(__file__).resolve().parent / "terrain_art"
N = 1008
SPLIT = 973            # source x between the lettering and the crate


def blur(a, r):
    """Gaussian blur of a float array (Pillow's only takes 8 bits), edges mirrored"""
    m = int(3 * r) + 1
    p = np.pad(a.astype(np.float32), m, mode="symmetric")
    gy, gx = (np.exp(-2 * (np.pi * r * f) ** 2) for f in (np.fft.fftfreq(p.shape[0]), np.fft.rfftfreq(p.shape[1])))
    return np.fft.irfft2(np.fft.rfft2(p) * gy[:, None] * gx, s=p.shape)[m:-m, m:-m].astype(np.float32)


def fill(rgb, hole, never):
    """rgb with the hole (bool) filled in from around it, smoothly; never (bool): what must not bleed into it"""
    keep = (~(hole | never)).astype(np.float32)
    out = rgb.copy()
    done = keep.copy()
    for r in (2, 4, 8, 16, 32, 64):                       # nearest surroundings first
        w = blur(keep, r)
        ok = (done < 0.5) & (w > 0.02)
        for c in range(3):
            out[..., c][ok] = (blur(rgb[..., c] * keep, r) / np.maximum(w, 1e-6))[ok]
        done[ok] = 1
    for _ in range(25):                                    # and no seams between the passes
        for c in range(3):
            out[..., c][hole] = blur(out[..., c], 4)[hole]
    return out


def pieces(cut):
    """the lettering and the crate, each cropped to what is in it"""
    a = np.asarray(cut).copy()
    # the two overlap a little in x: the split runs through the gap, then leans with the crate
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    left = xx < SPLIT + 0.2 * np.clip(yy - 420, 0, None)
    out = []
    for side in (left, ~left):
        p = a.copy()
        p[..., 3] = np.where(side, p[..., 3], 0)
        im = Image.fromarray(p, "RGBA")
        out.append(im.crop(im.getchannel("A").point(lambda v: 255 if v > 40 else 0).getbbox()))
    return out


def main(cutout, scene):
    cut = Image.open(cutout).convert("RGBA")
    lake = Image.open(scene).convert("RGB")
    assert cut.size == lake.size == (1536, 1024)
    alpha = np.asarray(cut.getchannel("A"), np.float32) / 255
    hole = blur(np.asarray(cut.getchannel("A").filter(ImageFilter.MaxFilter(35)), np.float32) / 255, 3) > 0.1
    cliffs = np.zeros((512, 768), bool)
    cliffs[230:352, 690:] = True                           # the right-hand rocks: the sky behind the crate is sky
    half = fill(np.asarray(lake.resize((768, 512), Image.BOX), np.float32), hole[::2, ::2] | hole[1::2, 1::2], cliffs)   # smooth, so half size will do
    clean = np.asarray(lake, np.float32).copy()
    clean[hole] = np.asarray(Image.fromarray(np.clip(half, 0, 255).astype(np.uint8), "RGB").resize(lake.size, Image.BICUBIC), np.float32)[hole]
    rng = np.random.default_rng(5)
    clean[hole] += rng.normal(0, 2.0, (int(hole.sum()), 1))
    clean = Image.fromarray(np.clip(clean, 0, 255).astype(np.uint8), "RGB").crop((512, 0, 1536, 1024)).resize((N, N), Image.LANCZOS)
    letters, crate = pieces(cut)
    fit = lambda im, w: im.resize((w, round(im.height * w / im.width)), Image.LANCZOS)
    letters, crate = fit(letters, 910), fit(crate, 480)
    art = Image.new("RGBA", (N, N))
    art.alpha_composite(crate, (N // 2 - 240 + 12, N - 28 - crate.height))
    art.alpha_composite(letters, ((N - 910) // 2, 40))
    shadow = art.getchannel("A").filter(ImageFilter.GaussianBlur(12)).point(lambda v: v * 0.5)
    pic = clean.convert("RGBA")
    pic.paste(Image.new("RGB", (N, N), (4, 12, 48)), (6, 12), shadow)
    pic.alpha_composite(art)
    pic.convert("RGB").save(OUT / "greasy.png")
    # height: a rounded tube wherever there is chrome, on a low lake scene (its own light and dark, smoothed)
    a = np.asarray(art.getchannel("A"), np.float32) / 255
    tube = np.sqrt(np.clip(blur(a, 12) * a + 0.35 * blur(a, 9), 0, None))
    grey = np.asarray(clean.convert("L"), np.float32) / 255
    z = tube / tube.max() + 0.22 * blur(grey, 14)
    z = (z - z.min()) / (z.max() - z.min())
    Image.fromarray((z * 255).astype(np.uint8), "L").resize((256, 256), Image.LANCZOS).save(OUT / "greasy_height.png")


if __name__ == "__main__":
    main(*sys.argv[1:3])
