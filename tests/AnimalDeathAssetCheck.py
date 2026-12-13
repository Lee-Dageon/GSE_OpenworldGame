"""Validate corpse resources without building, launching, or capturing the game."""
import hashlib
import json
import re
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / "SimpleGame/Assets/PixelArt"
FOLDER = ASSETS / "Investigation"
manifest = json.loads((FOLDER / "animal-death-v1.json").read_text(encoding="utf-8"))
header = (ROOT / "SimpleGame/AnimalDeathSprites.h").read_text(encoding="utf-8-sig")
tables = header.split("constexpr Frame Monsters[2][4]=", 1)[1].split(";", 1)[0]
frames = [tuple(map(int, row)) for row in re.findall(r"\{(\d+),(\d+),(\d+),(\d+)\}", tables)]
assert len(frames) == 8
for index, asset in enumerate(manifest["assets"]):
    path = FOLDER / asset["file"]
    assert hashlib.sha256(path.read_bytes()).hexdigest() == asset["sha256"], path
    with Image.open(path) as image:
        assert image.mode == "RGBA" and list(image.size) == asset["dimensions"], path
        alpha = image.getchannel("A")
        assert alpha.getextrema() == (0, 255), path
        solid = alpha.point(lambda a: 255 if a >= manifest["alpha_threshold"] else 0)
        assert asset["directions"] == ["down", "left", "right", "up"]
        boxes = []
        for direction, frame in enumerate(asset["frames"]):
            x, y, w, h = frame
            assert tuple(frame) == frames[index * 4 + direction]
            assert 0 <= x < x + w <= image.width and 0 <= y < y + h <= image.height
            assert solid.crop((x, y, x + w, y + h)).getbbox() == (0, 0, w, h)
            boxes.append((x, y, x + w, y + h))
        # Every visible body belongs to one crop; unequal spacing must not clip a corpse.
        assert sum(solid.crop(box).histogram()[255] for box in boxes) == solid.histogram()[255]

# Existing dedicated death sheets remain available, including all desert directions.
existing = [
    "Animals/carcasses-v1.png", "Animals/boar-death-v1.png",
    "Animals/Desert/lizard-v1.png", "Animals/Desert/camel-v1.png",
    "Monsters/Chapter1/great-boar-death-v1.png",
    "Monsters/Chapter3/chatacabra-death-8dir-v1.png",
    "Monsters/Chapter3/chatacabra-death-hd-a-v1.png",
    "Monsters/Chapter3/chatacabra-death-hd-b-v1.png",
]
for name in existing:
    with Image.open(ASSETS / name) as image:
        assert image.mode == "RGBA", name
        low, high = image.getchannel("A").getextrema()
        assert low == 0 and high >= 128, name
        if "/Desert/" in name:
            for direction in range(4):
                assert image.crop((direction * 256, 1280, (direction + 1) * 256, 1536)).getchannel("A").getbbox()
print("AnimalDeathAssetCheck: 8 new directional corpses and 8 existing sheets passed")
