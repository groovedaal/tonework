"""Writes Web/finish.css and Web/halftone.js: colours, type, materials and printed dots of the interface, from the design system.

Usage: python3 build_finish.py <design-system folder> [name of the finish]
The structure lives in Web/index.html and only refers to the names defined here.
Needs fonttools. Materials for a finish are in Tools/finish-<name>.css.
"""
import base64, io, pathlib, re, sys
from fontTools.ttLib import TTFont

ds, name = pathlib.Path(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else "halftone"
here = pathlib.Path(__file__).parent
tokens = (ds / "tokens.css").read_text()


def b64(data): return base64.b64encode(data).decode()


def font(file, weight):
    """The face floats 0.2em above its baseline. Centring its metrics on the capitals keeps it in the middle of any line, in every browser."""
    f = TTFont(ds / "project/fonts" / file, recalcTimestamp=False)
    f["hhea"].ascent, f["hhea"].descent, f["hhea"].lineGap = 1000, 0, 0
    o = f["OS/2"]
    o.sTypoAscender, o.sTypoDescender, o.sTypoLineGap, o.usWinAscent, o.usWinDescent = 1000, 0, 0, 1000, 0
    out = io.BytesIO(); f.save(out)
    return f'@font-face{{font-family:"FifteenTwenty";font-weight:{weight};src:url(data:font/otf;base64,{b64(out.getvalue())})}}'


theme = re.search(r'\[data-theme="%s"\]\{([^}]*)\}' % name, tokens).group(1)
shared = re.search(r'^:root\{(--space[^}]*)\}', tokens, re.M).group(1)
fonts = "\n".join(font(*f) for f in [("FifteenTwenty.otf", 400), ("FifteenTwenty-Demi.otf", 600), ("FifteenTwenty-Bold.otf", 700)])
materials = (here / f"finish-{name}.css").read_text()
(here.parent / "Web/finish.css").write_text(f"""/* Finish "{name}", written by Tools/build_finish.py. Edit the design system or Tools/finish-{name}.css instead. */
:root{{{theme}}}
:root{{{shared}}}
:root{{--signal:var(--tonework);--lit:var(--tonework-lit)}}
{fonts}
{materials}""")

# The printer of dots, on its own: it needs none of the components of the design system
printer = (ds / "tools/halftone.js").read_text()
printer = printer[:printer.index("const halftones =")].rstrip()
(here.parent / "Web/halftone.js").write_text(f"""// Written by Tools/build_finish.py from the design system. Do not edit by hand.
window.Halftone = (() => {{
const el = html => {{ const t = document.createElement('template'); t.innerHTML = html.trim(); return t.content.firstElementChild; }};
const clamp = (v, a, b) => Math.min(b, Math.max(a, v)), still = matchMedia('(prefers-reduced-motion: reduce)');
{printer}
return Halftone;
}})();
""")
