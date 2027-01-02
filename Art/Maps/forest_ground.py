# The height of the forest ground, used by both the mesh and the placing of things on it. All numbers are cm.

import math

HALF_X, HALF_Y = 2800, 2000  # the playable area


def _hills(x, y):
    return 45 * math.sin(x / 430 + 1.3) * math.cos(y / 390 + .4) + 30 * math.sin((x + y) / 260 + 2.1) + 9 * math.sin(x / 95) * math.sin(y / 110 + 1)


def height(x, y):
    # The same from both ends, so neither team has better ground. Steep banks close off the edge.
    outside = math.hypot(max(0, abs(x) - HALF_X + 150), max(0, abs(y) - HALF_Y + 150))
    rise = min(1, outside / 2600)
    return (_hills(x, y) + _hills(-x, -y)) / 2 + 750 * rise * rise * (3 - 2 * rise) + min(outside, 250) * .45
