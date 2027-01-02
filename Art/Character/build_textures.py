# Makes the player model's textures: recolours the MakeHuman (CC0) ones and draws the vest fabric. Alpha holds roughness, or the cut-out for hair.
# Run: python Art/Character/build_textures.py <folder with the unpacked MakeHuman packs>

import os
import sys

import numpy as np
from PIL import Image

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Textures")
PACKS = sys.argv[1]
SYSTEM = f"{PACKS}/makehuman_system_assets"
CLOTHES = f"{SYSTEM}/clothes/male_casualsuit01/male_casualsuit01"
BOOTS = f"{PACKS}/shoes01/clothes/toigo_ankle_boots_male/BootsAnkle"
random = np.random.default_rng(7)


def load(path, size, mode="RGB"):
    return np.asarray(Image.open(path).convert(mode).resize((size, size), Image.LANCZOS), dtype=np.float32) / 255


def save(name, colour, alpha=None):
    data = colour if alpha is None else np.dstack([colour, np.broadcast_to(alpha, colour.shape[:2])])
    Image.fromarray((np.clip(data, 0, 1) * 255).round().astype(np.uint8)).save(f"{OUT}/T_{name}.png", optimize=True)


def grey(image):
    return image @ np.array([.3, .59, .11], dtype=np.float32)


def blur(image, radius):
    image = image.astype(np.float32)
    for axis in (0, 1):
        for _ in range(2):
            image = sum(np.roll(image, i, axis) for i in range(-radius, radius + 1)) / (2 * radius + 1)
    return image


def noise(size, cells):
    """Smooth random blotches, 0 to 1."""
    small = Image.fromarray(random.random((cells, cells)).astype(np.float32), "F")
    return np.asarray(small.resize((size, size), Image.BICUBIC))


def tint(image, colour, contrast=1.0):
    """Keeps the folds and seams, replaces the colour."""
    light = grey(image)
    shade = np.clip(1 + (light / max(float(np.median(light)), .01) - 1) * contrast, .25, 1.9)
    return shade[..., None] * np.array(colour, dtype=np.float32) / 255


def weave(size, step=4):
    y, x = np.mgrid[:size, :size]
    return 1 + .07 * np.sin(x * np.pi * 2 / step) * np.sin(y * np.pi * 2 / step)


def to_directx(normal):
    return np.dstack([normal[..., 0], 1 - normal[..., 1], normal[..., 2]])


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    S = 2048

    cloth, shadow = load(CLOTHES + "_diffuse.png", S), load(CLOTHES + "_ao.png", S)
    u = (np.arange(S) + .5) / S
    trousers = (u > .355) & (u < .715)
    belt = (grey(cloth) < .17) & trousers[None, :]
    shirt = tint(cloth, (106, 98, 76), .9)
    legs = tint(cloth, (74, 74, 55), .45)
    uniform = np.where(trousers[None, :, None], legs, shirt)
    uniform = np.where(blur(belt, 1)[..., None] > .5, np.array([.06, .055, .05], dtype=np.float32), uniform)
    uniform *= (.9 + .2 * noise(S, 40))[..., None] * weave(S)[..., None] * (.55 + .45 * grey(shadow))[..., None]
    save("Uniform_BC", uniform, .88)
    save("Uniform_N", to_directx(load(CLOTHES + "_normal.png", S)))

    save("Skin_BC", load(f"{SYSTEM}/skins/young_caucasian_male/young_lightskinned_male_diffuse.png", S) * np.array([.9, .85, .82], dtype=np.float32), .55)
    hair = np.concatenate([load(f"{SYSTEM}/{name}", 1024, "RGBA") for name in ("hair/short02/short02_diffuse.png", "eyebrows/eyebrow001/eyebrow001.png")], axis=1)
    save("Hair_BC", hair[..., :3] * np.array([.62, .55, .5], dtype=np.float32), hair[..., 3])

    # The gear texture: boots, gloves, then vest and eyes below (the picture's top is V = 1)
    H = S // 2
    gear, rough, bumps = np.zeros((S, S, 3), np.float32), np.full((S, S), .8, np.float32), np.full((S, S, 3), (.5, .5, 1), np.float32)
    boot = load(BOOTS + "M.png", H)
    sole = boot[..., 0] > .3
    gear[:H, :H] = np.where(sole[..., None], tint(boot, (30, 28, 25), .2), tint(boot, (72, 56, 40), .8))
    rough[:H, :H] = .7
    bumps[:H, :H] = to_directx(load(BOOTS + "-norm.png", H))
    glove = load(f"{PACKS}/gloves01/clothes/toigo_gloves_short/Gloves03UV.png", H)
    gear[:H, H:] = tint(glove, (58, 54, 44), 1) * weave(H)[..., None]
    rough[:H, H:] = .8

    y = (np.arange(H) + .5) / H
    webbing = ((y * 15) % 1 < .5)[:, None]  # rows of straps, with stitches across
    stitch = ((np.arange(H) % 64) < 3)[None, :] & webbing
    fabric = np.where(webbing, .88, 1.05) * np.where(stitch, .7, 1) * weave(H) * (.85 + .3 * noise(H, 24))
    gear[H:, :H] = fabric[..., None] * np.array([62, 64, 47], dtype=np.float32) / 255
    rough[H:, :H] = .9
    height = blur(np.broadcast_to(webbing, (H, H)).astype(np.float32), 2)
    slope = np.gradient(height, axis=0) * 4
    bumps[H:, :H] = np.dstack([np.full((H, H), .5), .5 - slope / 2, np.ones((H, H))])
    gear[H:, H:] = load(f"{SYSTEM}/eyes/materials/brownlight_eye.png", H)
    rough[H:, H:] = .12
    save("Gear_BC", gear, rough)
    save("Gear_N", bumps)

    # Ghillie suit: blotchy burlap, and bunches of strands in the colours of the forest's grass and floor
    G = 1024
    colours = np.array([(99, 110, 50), (70, 94, 36), (82, 100, 42), (78, 64, 40), (108, 104, 60)], dtype=np.float32) / 255
    pick = np.stack([noise(G, 26) + .35 * noise(G, 110) for _ in colours])
    burlap = colours[pick.argmax(0)] * (.75 + .5 * noise(G, 220))[..., None] * weave(G, 8)[..., None]
    save("Ghillie_BC", burlap, .95)
    strands = np.zeros((G, G, 4), np.float32)
    strands[..., :3] = colours.mean(0)
    down = np.arange(G) / G
    for bunch in range(4):
        for _ in range(70):
            start, end = random.uniform(.12, .88), random.uniform(.04, .96)
            reach, bend = random.uniform(.55, 1), random.uniform(-.07, .07)
            thick = random.uniform(4, 9)
            colour = colours[random.integers(len(colours))] * random.uniform(.8, 1.4)
            for row in range(int(G * reach)):
                t = down[row] / reach
                x = (bunch + np.clip(start + (end - start) * t * .6 + bend * np.sin(t * 5), .03, .97)) * G / 4
                half = max(.6, thick * (1 - t ** 3)) / 2
                strands[row, int(x - half):int(x + half) + 1] = [*(colour * (.7 + .3 * min(1, t * 2.5))), 1]
    save("Strands_BC", strands[..., :3], strands[..., 3])
    print("DONE", sorted(os.listdir(OUT)))
