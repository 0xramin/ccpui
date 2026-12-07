"""Generate original sbix PNG/JPEG/TIFF test data. Requires fontTools and Pillow.
The resulting font contains only original geometric test images; CC0-1.0.
"""
from io import BytesIO
from pathlib import Path
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen
from fontTools.ttLib import newTable
from fontTools.ttLib.tables.sbixStrike import Strike
from fontTools.ttLib.tables.sbixGlyph import Glyph
from PIL import Image, ImageDraw

root = Path(__file__).resolve().parent
builder = FontBuilder(1024, isTTF=True)
order = [".notdef", "space", "png", "jpeg", "tiff"]
builder.setupGlyphOrder(order)
builder.setupCharacterMap({32: "space", 0x1F600: "png", 0xE001: "jpeg", 0xE002: "tiff"})
glyphs = {}
for name in order:
    pen = TTGlyphPen(None)
    if name == ".notdef":
        pen.moveTo((64, 0)); pen.lineTo((64, 700)); pen.lineTo((650, 700)); pen.lineTo((650, 0)); pen.closePath()
    glyphs[name] = pen.glyph()
builder.setupGlyf(glyphs)
builder.setupHorizontalMetrics({name: (1024, 0) for name in order})
builder.setupHorizontalHeader(ascent=896, descent=-128)
builder.setupNameTable({"familyName": "CPUI Bitmap Fixture", "styleName": "Regular",
    "uniqueFontIdentifier": "CPUIBitmapFixture-1", "fullName": "CPUI Bitmap Fixture Regular",
    "psName": "CPUIBitmapFixture-Regular", "version": "Version 1.0",
    "copyright": "Original test data. CC0-1.0."})
builder.setupOS2(sTypoAscender=896, sTypoDescender=-128, usWinAscent=896, usWinDescent=128)
builder.setupPost(); builder.setupMaxp()
image = Image.new("RGBA", (64, 64), (0, 0, 0, 0)); draw = ImageDraw.Draw(image)
for rect, color in [((4,4,30,30),(255,0,0,255)), ((33,4,59,30),(0,255,0,255)),
                    ((4,33,30,59),(0,0,255,255)), ((33,33,59,59),(255,128,0,128))]:
    draw.rectangle(rect, fill=color)
table = newTable("sbix"); table.version = 1; table.flags = 1; table.strikes = {}
for ppem in (32, 64):
    strike = Strike(ppem=ppem, resolution=72)
    for name, fmt, typ in [("png", "PNG", "png "), ("jpeg", "JPEG", "jpeg"), ("tiff", "TIFF", "tiff")]:
        bitmap = image.resize((ppem, ppem), Image.Resampling.NEAREST); encoded = BytesIO()
        (bitmap.convert("RGB") if fmt == "JPEG" else bitmap).save(encoded, format=fmt)
        strike.glyphs[name] = Glyph(glyphName=name, originOffsetX=0, originOffsetY=-ppem//8,
            graphicType=typ, imageData=encoded.getvalue())
    table.strikes[ppem] = strike
builder.font["sbix"] = table
builder.save(root / "CPUI-Bitmap-Fixture.ttf")
