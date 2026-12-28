"""Bake Kiara Interior RGBE into GLES cubemaps and a split-sum GGX lookup table.

python3 tools/bake_ibl.py build/kiara_interior_1k.hdr assets/interior.ibl
The binary contains little-endian half floats in GL cube face order, level first.
"""
import sys
import numpy as np


def panorama(path):
    with open(path, 'rb') as f:
        while line := f.readline():
            if line.startswith(b'-Y '):
                _, h, _, w = line.split()
                break
        w, h = int(w), int(h)
        data = np.empty((h, 4, w), dtype=np.uint8)
        for row in data:
            assert f.read(4) == bytes([2, 2, w >> 8, w & 255])
            for plane in row:
                i = 0
                while i < w:
                    run = f.read(1)[0]
                    n = run - 128 if run > 128 else run
                    assert 0 < n <= w-i
                    plane[i:i+n] = np.frombuffer(f.read(1 if run > 128 else n), np.uint8)
                    i += n
    p = data.transpose(0, 2, 1).astype(float)
    return np.ldexp(p[:, :, :3], p[:, :, 3:].astype(int) - 136)


def unit(v):
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def samples(n, rough):
    i = np.arange(n)
    phi = 2*np.pi*np.array([int(f'{k:016b}'[::-1], 2)/65536 for k in i])
    u = (i+0.5)/n
    z = np.sqrt((1-u)/(1+(rough**4-1)*u)) if rough is not None else np.sqrt(1-u)
    r = np.sqrt(1-z*z)
    return np.stack([r*np.cos(phi), r*np.sin(phi), z], -1)


def cube(env, size, rough):
    v, u = np.mgrid[:size, :size]*2.0/size + 1/size - 1
    a = np.ones_like(v)
    faces = [(a,-v,-u), (-a,-v,u), (u,a,v), (u,-a,-v), (u,-v,a), (-u,-v,-a)]
    h = samples(1 if rough == 0 else 512, rough)
    if rough is not None:
        h = 2*h[:, 2:]*h - [0,0,1]
        h = h[h[:, 2] > 0]
    weight = h[:, 2] if rough is not None else np.ones(len(h))
    height, width = env.shape[:2]
    for face in faces:
        normals = unit(np.stack(face, -1).reshape(-1, 3))
        for start in range(0, len(normals), 256):
            z = normals[start:start+256]
            x = unit(np.cross(z, np.where(abs(z[:, 1:2]) > .98, [1,0,0], [0,1,0])))
            y = np.cross(z, x)
            d = h @ np.stack([x,y,z], axis=1)
            col = ((np.arctan2(d[:,:,2], d[:,:,0])/(2*np.pi)+.5)*width).astype(int) % width
            row = (np.arccos(np.clip(d[:,:,1], -1, 1))*height/np.pi).astype(int).clip(0,height-1)
            yield np.average(env[row, col], axis=1, weights=weight)


def brdf(size):
    nv = (np.arange(size)[:, None]+.5)/size
    for rough in (np.arange(size)+.5)/size:
        h = samples(1024, rough)
        vh = np.maximum(np.sqrt(1-nv*nv)*h[:,0] + nv*h[:,2], 0)
        nl = np.maximum(2*vh*h[:,2]-nv, 0)
        k = rough**2/2
        vis = (nl/(nl*(1-k)+k)) * vh / (h[:,2]*(nv*(1-k)+k))
        f = (1-vh)**5
        yield np.stack([(vis*(1-f)).mean(1), (vis*f).mean(1)], -1)


if __name__ == '__main__':
    env = panorama(sys.argv[1])
    print('RGB mean', env.mean((0, 1)), 'peak', env.max())
    with open(sys.argv[2], 'wb') as out:
        for level in range(9):
            diffuse = level == 8
            for rgb in cube(env, 32 if diffuse else 128 >> level, None if diffuse else level/7):
                out.write(rgb.astype('<f2').tobytes())
        for row in brdf(128):
            out.write(row.astype('<f2').tobytes())
