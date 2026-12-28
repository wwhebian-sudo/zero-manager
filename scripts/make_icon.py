"""
Generates a polished, supersampled (512->128) anti-aliased PNG app icon for Zero Manager:
- Midnight-navy rounded-square tile with subtle diagonal sheen and crisp electric-blue rim
- Centered glowing cyan->emerald gradient shield (system guardian)
- Clean 2x2 rounded app-grid motif inside the shield + crisp white checkmark badge
"""
import math
import os
import struct
import sys
import zlib


def clamp(v, lo=0.0, hi=1.0):
    return lo if v < lo else (hi if v > hi else v)


def smoothstep(edge0, edge1, x):
    t = clamp((x - edge0) / (edge1 - edge0))
    return t * t * (3.0 - 2.0 * t)


def mix(a, b, t):
    return a + (b - a) * t


def mix_rgb(c1, c2, t):
    t = clamp(t)
    return (
        mix(c1[0], c2[0], t),
        mix(c1[1], c2[1], t),
        mix(c1[2], c2[2], t),
    )


def over(bg, fg, alpha):
    a = clamp(alpha)
    return (
        bg[0] * (1.0 - a) + fg[0] * a,
        bg[1] * (1.0 - a) + fg[1] * a,
        bg[2] * (1.0 - a) + fg[2] * a,
    )


def sd_rounded_box(px, py, cx, cy, hw, hh, r):
    dx = abs(px - cx) - hw + r
    dy = abs(py - cy) - hh + r
    return math.hypot(max(dx, 0.0), max(dy, 0.0)) + min(max(dx, dy), 0.0) - r


def sd_segment(px, py, ax, ay, bx, by):
    pax, pay = px - ax, py - ay
    bax, bay = bx - ax, by - ay
    h = clamp((pax * bax + pay * bay) / (bax * bax + bay * bay + 1e-12))
    return math.hypot(pax - bax * h, pay - bay * h)


def sd_shield(px, py):
    # Clean seamless shield via exact segment/curve distance (symmetric around x=0.5)
    x = abs(px - 0.5)
    y = py
    # Inside test + distance to smooth contour points
    pts = [
        (0.000, 0.175),
        (0.110, 0.190),
        (0.220, 0.215),
        (0.282, 0.232),
        (0.278, 0.360),
        (0.264, 0.475),
        (0.234, 0.580),
        (0.184, 0.676),
        (0.112, 0.758),
        (0.032, 0.816),
        (0.000, 0.832),
    ]
    min_d = 1e9
    for i in range(len(pts) - 1):
        ax, ay = pts[i]
        bx, by = pts[i + 1]
        d = sd_segment(x, y, ax, ay, bx, by)
        if d < min_d:
            min_d = d
    # Odd-even / vertical-edge inside test using polygon + mirror edge x=0
    inside = False
    if y >= 0.175 and y <= 0.832:
        for i in range(len(pts) - 1):
            ax, ay = pts[i]
            bx, by = pts[i + 1]
            if (ay > y) != (by > y):
                ix = ax + (bx - ax) * (y - ay) / (by - ay + 1e-12)
                if x < ix:
                    inside = not inside
    return -min_d if inside else min_d


def sample_pixel(u, v):
    # Background: midnight navy with subtle diagonal sheen
    grad = clamp(u * 0.55 + v * 0.65 - 0.08)
    bg = mix_rgb((15, 23, 42), (8, 13, 26), grad)

    # Outer tile rounded square SDF
    tile_d = sd_rounded_box(u, v, 0.5, 0.5, 0.47, 0.47, 0.16)
    col = bg

    # Soft inner ambient glow behind shield
    glow_dist = math.hypot(u - 0.5, (v - 0.48) * 1.1)
    glow = math.exp(-glow_dist * glow_dist * 7.5)
    col = mix_rgb(col, (36, 132, 230), glow * 0.42)

    # Crisp diagonal highlight near top-left
    sheen = smoothstep(0.55, 0.0, u * 0.7 + v * 0.9)
    col = mix_rgb(col, (56, 130, 210), sheen * 0.16)

    # Thin electric-blue inner rim
    rim_d = sd_rounded_box(u, v, 0.5, 0.5, 0.445, 0.445, 0.14)
    rim_a = smoothstep(0.011, 0.002, abs(rim_d))
    rim_col = mix_rgb((56, 189, 248), (52, 211, 153), clamp(u * 0.8 + v * 0.5 - 0.15))
    col = over(col, rim_col, rim_a * 0.92)

    # Shield drop shadow
    sh_shadow_d = sd_shield(u, v - 0.025)
    sh_shadow_a = smoothstep(0.04, -0.02, sh_shadow_d) * 0.45
    col = over(col, (2, 6, 15), sh_shadow_a)

    # Shield body: cyan-blue -> emerald gradient
    sh_d = sd_shield(u, v)
    sh_a = smoothstep(0.006, -0.006, sh_d)
    if sh_a > 0.001:
        sh_t = clamp((v - 0.16) / 0.65 * 0.75 + (u - 0.25) * 0.45)
        sh_col = mix_rgb((37, 165, 255), (16, 185, 129), sh_t)
        # Inner dark bevel border inside shield
        inner_d = sd_shield(u, v) + 0.028
        inner_a = smoothstep(0.006, -0.006, inner_d)
        inner_col = mix_rgb((14, 29, 52), (10, 22, 38), clamp((v - 0.2) / 0.6))
        sh_col = over(sh_col, inner_col, inner_a)
        col = over(col, sh_col, sh_a)

    # Clean 2x2 rounded app-grid inside shield (above center)
    g_hw, g_hh, g_r = 0.056, 0.056, 0.022
    cells = [
        (0.432, 0.375, (56, 189, 248)),   # Cyan
        (0.568, 0.375, (52, 211, 153)),   # Emerald
        (0.432, 0.511, (251, 191, 36)),   # Amber
        (0.568, 0.511, (241, 245, 249)),  # Crisp white
    ]
    for cx, cy, ccol in cells:
        d = sd_rounded_box(u, v, cx, cy, g_hw, g_hh, g_r)
        a = smoothstep(0.006, -0.006, d)
        if a > 0.001:
            # Tiny top highlight sheen inside each square
            cell_tint = mix_rgb(ccol, (255, 255, 255), smoothstep(cy + 0.04, cy - 0.06, v) * 0.22)
            col = over(col, cell_tint, a)

    # Crisp checkmark badge at lower-right corner of shield
    bx, by, br = 0.675, 0.685, 0.112
    bd_shadow = math.hypot(u - bx, v - (by + 0.015)) - br
    col = over(col, (2, 6, 15), smoothstep(0.025, -0.01, bd_shadow) * 0.5)

    bd = math.hypot(u - bx, v - by) - br
    b_a = smoothstep(0.006, -0.006, bd)
    if b_a > 0.001:
        b_col = mix_rgb((16, 185, 129), (5, 150, 105), clamp((v - (by - br)) / (2 * br)))
        # Subtle white ring
        ring_a = smoothstep(0.010, 0.002, abs(bd + 0.012))
        b_col = over(b_col, (236, 253, 245), ring_a * 0.55)
        col = over(col, b_col, b_a)

    # White checkmark inside badge
    d1 = sd_segment(u, v, bx - 0.046, by + 0.004, bx - 0.012, by + 0.038)
    d2 = sd_segment(u, v, bx - 0.012, by + 0.038, bx + 0.048, by - 0.034)
    ck_d = min(d1, d2) - 0.016
    ck_a = smoothstep(0.006, -0.006, ck_d)
    col = over(col, (255, 255, 255), ck_a)

    # Apply rounded-square outer clip mask onto subtle dark backing (RGB PNG)
    mask_a = smoothstep(0.006, -0.006, tile_d)
    final_col = mix_rgb((10, 14, 22), col, mask_a)
    return (
        int(clamp(final_col[0] / 255.0) * 255.0 + 0.5),
        int(clamp(final_col[1] / 255.0) * 255.0 + 0.5),
        int(clamp(final_col[2] / 255.0) * 255.0 + 0.5),
    )


def make_icon(path, size=128, ss=2):
    os.makedirs(os.path.dirname(path) or '.', exist_ok=True)
    rows = []
    inv = 1.0 / (size * ss)
    inv_ss2 = 1.0 / (ss * ss)

    for y in range(size):
        row = bytearray([0])
        for x in range(size):
            ar = ag = ab = 0.0
            for sy in range(ss):
                v = (y * ss + sy + 0.5) * inv
                for sx in range(ss):
                    u = (x * ss + sx + 0.5) * inv
                    r, g, b = sample_pixel(u, v)
                    ar += r
                    ag += g
                    ab += b
            row.extend([
                int(ar * inv_ss2 + 0.5),
                int(ag * inv_ss2 + 0.5),
                int(ab * inv_ss2 + 0.5),
            ])
        rows.append(bytes(row))

    def chunk(tag, data):
        return (
            struct.pack('!I', len(data))
            + tag
            + data
            + struct.pack('!I', zlib.crc32(tag + data) & 0xFFFFFFFF)
        )

    raw = b''.join(rows)
    ihdr = struct.pack('!IIBBBBB', size, size, 8, 2, 0, 0, 0)
    png = (
        b'\x89PNG\r\n\x1a\n'
        + chunk(b'IHDR', ihdr)
        + chunk(b'IDAT', zlib.compress(raw, 9))
        + chunk(b'IEND', b'')
    )
    with open(path, 'wb') as f:
        f.write(png)


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'assets/images/zero-manager.png'
    make_icon(out, size=128, ss=2)
    print(f'Generated refined icon: {out}')
