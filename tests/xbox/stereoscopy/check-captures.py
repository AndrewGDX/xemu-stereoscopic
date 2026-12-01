#!/usr/bin/env python3
"""Check stereo properties in actual QMP PNG captures (stdlib only).

All arms must start from the same state and advance the same frames, with
vignette strengths zero and other post effects disabled. Geometry checks use
the companion nxdk fixture with aspect ratio 16:9 and UI detection Off.
"""
import argparse
import math
import struct
import zlib


def read_png(path):
    with open(path, 'rb') as stream:
        assert stream.read(8) == b'\x89PNG\r\n\x1a\n', path
        data = bytearray()
        while True:
            length, kind = struct.unpack('>I4s', stream.read(8))
            chunk = stream.read(length)
            stream.read(4)
            if kind == b'IHDR':
                width, height, depth, color, compression, filtering, interlace = struct.unpack('>IIBBBBB', chunk)
                assert depth == 8 and color in (2, 6) and interlace == 0
                channels = 3 if color == 2 else 4
            elif kind == b'IDAT':
                data.extend(chunk)
            elif kind == b'IEND':
                break
    raw = zlib.decompress(data)
    stride = width * channels
    output = bytearray()
    previous = bytearray(stride)
    for y in range(height):
        offset = y * (stride + 1)
        mode = raw[offset]
        row = bytearray(raw[offset + 1:offset + 1 + stride])
        for x in range(stride):
            a = row[x - channels] if x >= channels else 0
            b = previous[x]
            c = previous[x - channels] if x >= channels else 0
            if mode == 1:
                predictor = a
            elif mode == 2:
                predictor = b
            elif mode == 3:
                predictor = (a + b) // 2
            elif mode == 4:
                p = a + b - c
                distances = [abs(p - a), abs(p - b), abs(p - c)]
                predictor = (a, b, c)[distances.index(min(distances))]
            else:
                assert mode == 0
                predictor = 0
            row[x] = (row[x] + predictor) & 255
        if channels == 3:
            output.extend(row)
        else:
            for x in range(0, stride, channels):
                output.extend(row[x:x + 3])
        previous = row
    return width, height, output


def eye(image, index, trim=0):
    width, height, pixels = image
    assert width % 2 == 0, 'SBS output must have an even width'
    slot = width // 2
    return bytearray().join(pixels[(y * width + index * slot + trim) * 3:
                                   (y * width + (index + 1) * slot - trim) * 3]
                            for y in range(height))


def close_pixels(a, b, label):
    assert len(a) == len(b)
    error = sum(abs(x - y) for x, y in zip(a, b)) / len(a)
    assert error <= 0.5, f'{label}: mean channel error {error:.3f} exceeds 0.5'
    print(f'{label}: mean channel error {error:.3f}')


def centers(image, slot=None):
    width, height, pixels = image
    x0, x1 = (0, width) if slot is None else (slot * width // 2, (slot + 1) * width // 2)
    groups = [[] for _ in range(4)]
    for y in range(height):
        for x in range(x0, x1):
            r, g, b = pixels[(y * width + x) * 3:(y * width + x) * 3 + 3]
            conditions = (r > 200 and g < 60 and b < 60,
                          g > 200 and r < 60 and b < 60,
                          b > 200 and r < 60 and g < 60,
                          r > 200 and g > 200 and b < 60)
            for i, condition in enumerate(conditions):
                if condition:
                    groups[i].append(x - x0 + 0.5)
    assert all(len(group) > 100 for group in groups), 'Fixture colored bars were not found'
    return [2 * sum(group) / len(group) / (x1 - x0) - 1 for group in groups]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--zero')
    parser.add_argument('--dominant-left')
    parser.add_argument('--normal')
    parser.add_argument('--swapped')
    parser.add_argument('--full-4x3')
    parser.add_argument('--geometry-mono')
    parser.add_argument('--geometry-stereo')
    parser.add_argument('--separation', type=float, default=20)
    parser.add_argument('--convergence', type=float, default=20)
    parser.add_argument('--dominant', choices=['none', 'left', 'right'], default='none')
    args = parser.parse_args()
    if args.zero:
        zero = read_png(args.zero)
        close_pixels(eye(zero, 0, 8), eye(zero, 1, 8), 'Zero separation: both eyes equal')
        if args.dominant_left:
            dominant = read_png(args.dominant_left)
            assert zero[:2] == dominant[:2]
            close_pixels(eye(zero, 0, 8), eye(dominant, 0, 8), 'Dominant left: left eye stays unshifted')
    if args.normal and args.swapped:
        normal, swapped = read_png(args.normal), read_png(args.swapped)
        assert normal[:2] == swapped[:2]
        close_pixels(eye(normal, 0, 8), eye(swapped, 1, 8), 'Swap: left to right')
        close_pixels(eye(normal, 1, 8), eye(swapped, 0, 8), 'Swap: right to left')
    if args.full_4x3:
        image = read_png(args.full_4x3)
        width, height, pixels = image
        assert abs(width / height - 32 / 9) < 0.01
        slot = width // 2
        bar = int(slot * 0.12)
        for index in (0, 1):
            for y in range(height):
                for x in (index * slot, (index + 1) * slot - bar):
                    assert not any(pixels[(y * width + x) * 3:(y * width + x + bar) * 3])
        print('Full SBS 4:3: double-wide aspect and symmetric eye pillar bars')
    if args.geometry_mono and args.geometry_stereo:
        reference = centers(read_png(args.geometry_mono))
        stereo = read_png(args.geometry_stereo)
        for index in (0, 1):
            observed = centers(stereo, index)
            sign = -1 if index == 0 else 1
            if args.dominant != 'none':
                sign = 0 if index == (0 if args.dominant == 'left' else 1) else sign * 2
            for i, w in enumerate((0.2, 1, 4, 0.01)):
                expected = sign * args.separation / 1000 * (1 - args.convergence / 100 / w)
                expected = max(-0.2, min(0.2, expected))
                delta = observed[i] - reference[i]
                assert math.isclose(delta, expected, abs_tol=0.012), (index, i, delta, expected)
                assert abs(delta) <= 0.212
        print('Geometry: convergence plane, eye signs, dominant eye and per-eye NDC clamp')


if __name__ == '__main__':
    main()
