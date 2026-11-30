"""Crop the family captures around the kill anchor so the frames can be inspected."""
import json
from PIL import Image

PREFIX = "th-"

for family in ("kinetic", "energy", "plasma", "torpedo"):
    data = json.load(open(PREFIX + family + ".json"))
    kill = [s for s in data["fxFrames"][0]["systems"] if "Explosion" in s["system"]][0]
    x, y = int(kill["screenX"]), int(kill["screenY"])
    image = Image.open(PREFIX + family + ".png")
    image.crop((max(0, x - 320), max(0, y - 300), x + 320, y + 300)).save(PREFIX + family + "-v.png")
    print(family, x, y)

print("ok")
