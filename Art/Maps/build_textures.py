# Draws the tileable surface textures and the leaf cards used by the maps.
# Run: python Art/Maps/build_textures.py (needs numpy and Pillow). Add names to draw only those: surfaces, bark, spruce, leaves

import math
import os
import random
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Textures")
SIZE = 1024
rng = np.random.default_rng(7)
random.seed(7)


def noise(scale_x, scale_y=None, octaves=5):
    """Tileable noise from 0 to 1. The scales are the largest feature size in pixels."""
    fy, fx = np.meshgrid(np.fft.fftfreq(SIZE), np.fft.fftfreq(SIZE), indexing="ij")
    total = np.zeros((SIZE, SIZE))
    for octave in range(octaves):
        sx, sy = scale_x / 2**octave, (scale_y or scale_x) / 2**octave
        band = np.fft.ifft2(np.fft.fft2(rng.standard_normal((SIZE, SIZE))) * np.exp(-((fx * sx) ** 2 + (fy * sy) ** 2) * 4)).real
        total += band / band.std() / 1.8**octave
    return np.clip(0.5 + total / total.std() / 5, 0, 1)


def mix(a, b, t):
    return np.asarray(a) * (1 - t[..., None]) + np.asarray(b) * t[..., None]


def smooth(low, high, x):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def save(name, colour, height=None, depth=4.0):
    """Colours are sRGB from 0 to 1. Normals are in Unreal's format, with green pointing down."""
    Image.fromarray((np.clip(colour, 0, 1) * 255).astype(np.uint8)).save(f"{OUT}/T_{name}_BC.png")
    if height is not None:
        dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * depth
        dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * depth
        normal = np.dstack([-dx, -dy, np.ones_like(dx)])
        normal /= np.linalg.norm(normal, axis=2, keepdims=True)
        Image.fromarray(((normal * 0.5 + 0.5) * 255).astype(np.uint8)).save(f"{OUT}/T_{name}_N.png")


def litter(count, lengths, widths, colours):
    """Scattered leaves or needles that wrap around the edges: colour, mask and height."""
    image = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    for _ in range(count):
        x, y, a = random.random() * SIZE, random.random() * SIZE, random.random() * math.tau
        length, width = random.uniform(*lengths), random.uniform(*widths)
        shade = random.uniform(0.65, 1.15)
        fill = tuple(int(min(1, c * shade) * 255) for c in random.choice(colours)) + (255,)
        points = [(t, math.sin(math.pi * t) * side) for side in (1, -1) for t in ((0, .25, .5, .75, 1) if side == 1 else (.75, .5, .25))]
        points = [((t - .5) * length, w * width / 2) for t, w in points]
        points = [(px * math.cos(a) - py * math.sin(a), px * math.sin(a) + py * math.cos(a)) for px, py in points]
        for ox in (-SIZE, 0, SIZE):
            for oy in (-SIZE, 0, SIZE):
                if -60 < x + ox < SIZE + 60 and -60 < y + oy < SIZE + 60:
                    draw.polygon([(px + x + ox, py + y + oy) for px, py in points], fill=fill)
    data = np.asarray(image) / 255
    return data[..., :3], data[..., 3], data[..., :3].mean(2)


def surfaces():
    # Forest floor: soil under brown leaves and needles
    soil = noise(160)
    colour = mix((.15, .125, .095), (.26, .22, .165), soil)
    needles, needle_mask, needle_height = litter(9000, (18, 40), (1.5, 3), [(.31, .24, .16), (.24, .19, .13), (.38, .31, .21)])
    leaves, leaf_mask, leaf_height = litter(700, (26, 46), (12, 20), [(.34, .25, .14), (.28, .21, .13), (.40, .33, .19), (.25, .25, .13)])
    colour = mix(colour, needles, needle_mask * .8)
    colour = mix(colour, leaves, leaf_mask)
    save("ForestFloor", colour * (.8 + .4 * noise(300)[..., None]), soil * .5 + needle_height * .5 + leaf_height, 2.2)

    # Moss and short turf
    fine, broad = noise(14, octaves=3), noise(200)
    colour = mix((.10, .135, .045), (.25, .30, .10), fine)
    blades, blade_mask, blade_height = litter(16000, (14, 34), (2, 4), [(.22, .29, .09), (.3, .35, .13), (.17, .23, .07), (.36, .36, .17)])
    colour = mix(colour, blades, blade_mask * .75) * (.75 + .5 * broad[..., None])
    save("Moss", colour, fine * .6 + blade_height * .8, 2.5)

    # Rock: layered grey stone with cracks and lichen
    big, fine = noise(260), noise(24, octaves=4)
    cracks = smooth(0, .035, np.abs(noise(330) - .5)) * smooth(0, .02, np.abs(noise(190) - .5))
    colour = mix((.27, .265, .25), (.50, .485, .455), big * .6 + fine * .4)
    colour *= (.55 + .45 * cracks)[..., None]
    colour = mix(colour, (.44, .46, .33), smooth(.62, .75, noise(110)) * fine * .7)
    save("Rock", colour, big * 1.5 + fine * .8 + cracks * .35, 6)

    # Concrete with stains and pits
    big, fine = noise(400), noise(9, octaves=3)
    colour = mix((.40, .395, .38), (.56, .55, .525), big * .7 + fine * .3)
    pits = smooth(.80, .84, noise(10, octaves=2))
    colour *= (1 - .35 * pits)[..., None] * (.82 + .18 * smooth(0, .012, np.abs(noise(420) - .5)))[..., None]
    save("Concrete", colour, fine * .3 - pits, 2)

    # Asphalt
    grit = noise(5, octaves=2)
    colour = mix((.13, .13, .135), (.27, .27, .265), grit) * (.75 + .5 * noise(420)[..., None])
    save("Asphalt", colour, grit, 2.2)

    # Painted metal, nearly white so that a tint can colour it. Rust comes through where the paint is gone
    paint = .86 + .14 * noise(300) - .16 * smooth(.5, .9, noise(8, 500, 4))
    rust = smooth(.70, .78, noise(120) * .6 + noise(16, 90, 3) * .4)
    save("Paint", mix(np.repeat(paint[..., None], 3, 2), (.33, .17, .09), rust), -rust * .5 + noise(20) * .05, 2)

    # Planks, eight across
    column = np.arange(SIZE) // (SIZE // 8)
    edge = np.abs((np.arange(SIZE) % (SIZE // 8)) / (SIZE // 8) - .5) * 2
    gap = np.tile(smooth(.99, .95, edge), (SIZE, 1))
    grain = noise(14, 500, 4)
    colour = mix((.30, .20, .115), (.56, .42, .27), grain) * rng.uniform(.78, 1.1, 8)[column][None, :, None] * (.25 + .75 * gap)[..., None]
    save("Planks", colour, gap * 1.5 + grain * .5, 3)


def plates(across, along):
    """Long rounded plates that tile: how far each pixel is from the gap to the next plate, and a random shade for its plate."""
    y, x = np.mgrid[0:SIZE, 0:SIZE] / SIZE
    x, y = x + (noise(150) - .5) * .05 + (noise(30) - .5) * .012, y + (noise(120) - .5) * .06
    first, second, shade = np.full((SIZE, SIZE), 9.0), np.full((SIZE, SIZE), 9.0), np.zeros((SIZE, SIZE))
    for i in range(across):
        for j in range(along):
            px, py = (i + .5 * (j % 2) + rng.uniform(.15, .85)) / across, (j + rng.uniform(.1, .9)) / along
            dx, dy = (x - px + .5) % 1 - .5, (y - py + .5) % 1 - .5
            far = np.hypot(dx * across, dy * along)
            nearest = far < first
            second = np.where(nearest, first, np.minimum(second, far))
            first, shade = np.where(nearest, far, first), np.where(nearest, rng.random(), shade)
    return second - first, shade


def bark():
    # Spruce: long flaky plates with dark gaps between them
    gap, shade = plates(15, 3)
    plate, fine = smooth(.0, .2, gap), noise(10, 70, 4)
    colour = mix((.25, .19, .15), (.44, .36, .29), np.clip(shade * .55 + fine * .6 - .1, 0, 1)) * (.42 + .58 * plate)[..., None]
    save("Bark", colour, plate * 1.6 + fine * .6 + shade * .3, 5)

    # Birch: white paper with short dark lines across it and a few black scars
    fine, broad = noise(90, 10, 4), noise(260)
    colour = mix((.66, .63, .57), (.86, .84, .79), fine * .6 + broad * .4)
    image = Image.new("L", (SIZE, SIZE), 0)
    draw = ImageDraw.Draw(image)
    for count, long, tall in ((150, (30, 130), (3, 7)), (9, (50, 130), (16, 36))):
        for _ in range(count):
            px, py, half_x, half_y = rng.uniform(0, SIZE), rng.uniform(0, SIZE), rng.uniform(*long) / 2, rng.uniform(*tall) / 2
            for ox in (-SIZE, 0, SIZE):
                for oy in (-SIZE, 0, SIZE):
                    draw.ellipse((px + ox - half_x, py + oy - half_y, px + ox + half_x, py + oy + half_y), fill=255)
    marks = np.asarray(image) / 255
    near = sum(np.roll(marks, (dy, dx), (0, 1)) for dx in (-3, 0, 3) for dy in (-2, 0, 2)) / 9
    marks = smooth(.35, .8, near * (.55 + .9 * noise(26, 8, 3)))
    save("BirchBark", mix(colour, (.13, .115, .10), marks), fine * .25 - marks * .5, 3)


def card(name, paint):
    """A leaf card with alpha, drawn at double size. The colour is spread under the clear parts, so edges have no dark rim."""
    image = Image.new("RGBA", (2048, 2048), (0, 0, 0, 0))
    paint(ImageDraw.Draw(image))
    small = image.resize((SIZE, SIZE), Image.LANCZOS)
    alpha = np.asarray(small)[..., 3] / 255
    weight, colour = alpha[..., None], np.asarray(small)[..., :3] / 255 * alpha[..., None]
    filled = np.asarray(small)[..., :3] / 255 * (alpha > .5)[..., None]
    for radius in (2, 6, 20, 80):
        blur = lambda a: np.asarray(Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(radius))) / 255
        spread = blur(colour) / np.maximum(blur(np.repeat(weight, 3, 2)), 1 / 255)
        empty = (filled.sum(2) == 0) & (blur(alpha) > .06)  # with less than that the division is only noise
        filled[empty] = spread[empty]
    filled[filled.sum(2) == 0] = filled[alpha > .5].mean(0)
    save(name, np.dstack([filled, alpha]))


def green(base, spread=.25):
    shade = random.uniform(1 - spread, 1 + spread)
    return tuple(int(min(1, max(0, c * shade + random.uniform(-.015, .015))) * 255) for c in base) + (255,)


def spruce(draw):
    """One spruce branch from the bottom middle to the top, with needles on every twig and clear gaps between the twigs."""
    def twig(x, y, angle, length, width):
        steps = int(length / 5)
        for i in range(steps):
            t = i / steps
            cx, cy = x + math.cos(angle) * length * t, y - math.sin(angle) * length * t
            reach = 34 * (1 - .55 * t) * random.uniform(.8, 1.15)
            for side in (-1, 1):
                a = angle + side * random.uniform(.55, 1.0)
                draw.line((cx, cy, cx + math.cos(a) * reach, cy - math.sin(a) * reach), fill=green((.19, .265, .13)), width=5)
        draw.line((x, y, x + math.cos(angle) * length, y - math.sin(angle) * length), fill=(74, 56, 38, 255), width=width)

    for i in range(14):
        t = i / 14
        y = 2000 - 1750 * t
        for side in (-1, 1):
            length = (820 * (1 - t) ** .8 + 120) * random.uniform(.68, 1.08) * min(1, .45 + t * 3)
            angle = math.pi / 2 - side * random.uniform(.78, 1.08)
            twig(1024, y, angle, length, 9)
            for k in (.3, .62):
                if length > 380:
                    twig(1024 + math.cos(angle) * length * k, y - math.sin(angle) * length * k, angle + side * .6, length * .35, 6)
    twig(1024, 2040, math.pi / 2, 1900, 20)


def leaves(draw):
    """A twig of broad leaves from the bottom middle."""
    def leaf(x, y, a, length):
        outline = [(t, s * math.sin(math.pi * t ** .8) * .27) for s, ts in ((1, (0, .2, .4, .6, .8, 1)), (-1, (.8, .6, .4, .2))) for t in ts]
        put = lambda t, w: (x + length * (t * math.cos(a) - w * math.sin(a)), y - length * (t * math.sin(a) + w * math.cos(a)))
        draw.polygon([put(*p) for p in outline], fill=green((.25, .34, .11), .3))
        draw.line((*put(0, 0), *put(1, 0)), fill=green((.36, .42, .2), .1), width=4)

    for _ in range(9):
        angle, length = math.pi / 2 + random.uniform(-.95, .95), random.uniform(900, 1550)
        for i in range(15):
            t = .15 + .85 * i / 14
            x, y = 1024 + math.cos(angle) * length * t, 2030 - math.sin(angle) * length * t
            for side in (-1, 1):
                leaf(x, y, angle + side * random.uniform(.3, 1.3), random.uniform(170, 290))
        draw.line((1024, 2040, 1024 + math.cos(angle) * length, 2030 - math.sin(angle) * length), fill=(84, 66, 44, 255), width=10)


if __name__ == "__main__":
    steps = dict(surfaces=surfaces, bark=bark, spruce=lambda: card("SpruceBranch", spruce), leaves=lambda: card("Leaves", leaves))
    for step in sys.argv[1:] or steps:
        steps[step]()
