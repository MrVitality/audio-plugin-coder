"""Builds the documents that ship in the Mania installers.

    python make-docs.py <out folder>

Writes:
    Mania User Manual.html    Documentation/USER_MANUAL.md as a standalone page (needs: pip install markdown)
    Third-party notices.txt   licences of the fonts and libraries Mania includes
"""
import html
import pathlib
import sys

import markdown

HERE = pathlib.Path(__file__).resolve().parent
PLUGIN = HERE.parent

NOTICES = [
    ("Signalsmith Stretch (time-stretch and pitch-shift)", "Source/third_party/signalsmith/LICENSE-signalsmith-stretch.txt"),
    ("Signalsmith Linear", "Source/third_party/signalsmith/signalsmith-linear/LICENSE.txt"),
    ("Inter typeface", "WebUI/fonts/Inter-OFL.txt"),
    ("Space Grotesk typeface", "WebUI/fonts/SpaceGrotesk-OFL.txt"),
]

PAGE = """<!doctype html>
<html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Mania User Manual</title>
<style>
  :root {{ color-scheme: light dark; --fg:#1b1b1f; --bg:#fbfbfc; --muted:#5d5d66; --line:#dcdce3; --accent:#c2185b; --code:#f0f0f4; }}
  @media (prefers-color-scheme: dark) {{ :root {{ --fg:#e9e9ee; --bg:#121215; --muted:#a0a0ab; --line:#2c2c33; --accent:#ff4f8b; --code:#1d1d22; }} }}
  body {{ margin:0; background:var(--bg); color:var(--fg); font:16px/1.6 -apple-system, "Segoe UI", system-ui, sans-serif; }}
  main {{ max-width:860px; margin:0 auto; padding:32px 20px 64px; }}
  h1 {{ font-size:2rem; margin:0 0 4px; }}
  h2 {{ margin-top:2.2em; padding-top:.6em; border-top:1px solid var(--line); }}
  h3 {{ margin-top:1.6em; }}
  a {{ color:var(--accent); }}
  code {{ background:var(--code); padding:1px 5px; border-radius:4px; font-size:.92em; }}
  table {{ border-collapse:collapse; width:100%; margin:1em 0; font-size:.95em; display:block; overflow-x:auto; }}
  th, td {{ border:1px solid var(--line); padding:6px 10px; text-align:left; vertical-align:top; }}
  th {{ background:var(--code); }}
  hr {{ border:0; border-top:1px solid var(--line); }}
  blockquote {{ margin:1em 0; padding:.2em 1em; border-left:3px solid var(--accent); color:var(--muted); }}
</style></head>
<body><main>
{body}
</main></body></html>
"""


def main() -> None:
    out = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "mania-docs")
    out.mkdir(parents=True, exist_ok=True)

    md = (PLUGIN / "Documentation" / "USER_MANUAL.md").read_text(encoding="utf-8")
    body = markdown.markdown(md, extensions=["tables", "fenced_code", "sane_lists"])
    (out / "Mania User Manual.html").write_text(PAGE.format(body=body), encoding="utf-8")

    parts = ["Mania - third-party notices",
             "",
             "Mania includes the following software and fonts. Their licences require these notices.",
             ""]
    for title, rel in NOTICES:
        parts += ["=" * 78, title, "=" * 78, "",
                  (PLUGIN / rel).read_text(encoding="utf-8").strip(), "", ""]
    # CRLF so Notepad on older Windows shows it properly; fine on macOS too.
    text = "\n".join(parts).replace("\r\n", "\n").replace("\n", "\r\n")
    (out / "Third-party notices.txt").write_bytes(text.encode("utf-8"))

    print("Wrote", ", ".join(html.escape(p.name) for p in sorted(out.iterdir())))


if __name__ == "__main__":
    main()
