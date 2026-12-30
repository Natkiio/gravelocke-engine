"""Makes data/font.png, the letters for the panels, from JetBrains Mono (Open Font License)."""
import sys
from PIL import Image, ImageDraw, ImageFont

font = ImageFont.truetype(sys.argv[1], 26)
sheet = Image.new("RGBA", (256, 34 * 8), (255, 255, 255, 0))
draw = ImageDraw.Draw(sheet)
# A few small pictures live where the control characters would be.
icons = {1: "▸", 2: "▾", 3: "●", 4: "×", 5: "✓", 6: "■", 7: "+"}
for code in range(1, 127):
    letter = icons.get(code) or (chr(code) if code >= 32 else None)
    if letter:
        draw.text((code % 16 * 16 + 8, code // 16 * 34 + 27), letter, font=font, fill=(255, 255, 255, 255), anchor="ms")
sheet.save("data/font.png")
