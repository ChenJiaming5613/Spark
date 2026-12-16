"""Rebuild the original Spark wedge with explicit flat face normals."""
import json
import math
from pathlib import Path
import struct

points = [(-1, -1, 1), (1, -1, 1), (-0.4, 1, 1),
          (-1, -1, -1), (1, -1, -1), (-0.4, 1, -1)]
faces = [(0, 1, 2), (5, 4, 3), (0, 3, 4, 1), (1, 4, 5, 2), (2, 5, 3, 0)]
data = bytearray()
for face in faces:
    a, b, c = (points[i] for i in face[:3])
    u = [y-x for x, y in zip(a, b)]
    v = [y-x for x, y in zip(a, c)]
    cross = [u[i-2]*v[i-1] - u[i-1]*v[i-2] for i in range(3)]
    normal = [x/math.hypot(*cross) for x in cross]
    for i in range(1, len(face)-1):
        for j in (face[0], face[i], face[i+1]):
            data.extend(struct.pack("<6f", *points[j], *normal))

doc = {
    "asset": {"version": "2.0", "generator": "Spark S08"},
    "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0}],
    "meshes": [{"primitives": [{"attributes": {"POSITION": 0, "NORMAL": 1}}]}],
    "buffers": [{"byteLength": len(data)}],
    "bufferViews": [{"buffer": 0, "byteLength": len(data), "byteStride": 24}],
    "accessors": [{"bufferView": 0, "byteOffset": offset, "componentType": 5126,
                   "count": len(data)//24, "type": "VEC3"} for offset in (0, 12)]
}
doc["accessors"][0].update(min=[-1]*3, max=[1]*3)
header = json.dumps(doc, separators=(",", ":")).encode()
header += b" " * (-len(header) % 4)
blob = struct.pack("<4sIII4s", b"glTF", 2, 28 + len(header) + len(data), len(header), b"JSON")
blob += header + struct.pack("<I4s", len(data), b"BIN\0") + data
Path(__file__).with_name("wedge.glb").write_bytes(blob)
