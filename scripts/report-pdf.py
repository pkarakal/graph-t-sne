#!/usr/bin/env python3
"""Render report/report.md to report/report.pdf (A4) with headless Chrome.

    python3 scripts/report-pdf.py [report/report.md]

Needs python-markdown and a Chrome/Chromium binary (google-chrome,
chromium-browser or chromium on PATH, or $CHROME).
"""
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import markdown

CSS = """
@page { size: A4; margin: 16mm 15mm 16mm 15mm; }
body { font-family: "Liberation Serif", "Times New Roman", serif; font-size: 10.5pt;
       line-height: 1.32; color: #111; }
h1 { font-size: 16pt; margin: 6pt 0 6pt; }
h2 { font-size: 12.5pt; margin: 12pt 0 4pt; border-bottom: 1px solid #bbb; }
h3 { font-size: 11pt; margin: 8pt 0 3pt; }
p, ul, ol { margin: 3pt 0 5pt; }
li { margin: 1pt 0; }
table { border-collapse: collapse; margin: 4pt auto 6pt; font-size: 9pt; }
th, td { border: 1px solid #999; padding: 1.5pt 5pt; }
th { background: #eee; }
code { font-family: "Liberation Mono", monospace; font-size: 8.8pt; }
pre { background: #f4f4f4; padding: 4pt 6pt; font-size: 8.5pt; white-space: pre-wrap; }
img { display: block; margin: 4pt auto; }
"""


def find_chrome():
    if os.environ.get("CHROME"):
        return os.environ["CHROME"]
    for c in ("google-chrome", "chromium-browser", "chromium", "google-chrome-stable"):
        if shutil.which(c):
            return shutil.which(c)
    sys.exit("no Chrome/Chromium found; set $CHROME")


def main():
    src = Path(sys.argv[1] if len(sys.argv) > 1 else "report/report.md").resolve()
    out = src.with_suffix(".pdf")
    body = markdown.markdown(src.read_text(encoding="utf-8"),
                             extensions=["tables", "fenced_code", "sane_lists"])
    html = (f'<!doctype html><html><head><meta charset="utf-8"><style>{CSS}</style>'
            f"</head><body>{body}</body></html>")
    # Write the HTML next to the Markdown so relative image paths resolve.
    with tempfile.NamedTemporaryFile("w", suffix=".html", dir=src.parent, delete=False,
                                     encoding="utf-8") as f:
        f.write(html)
        tmp = Path(f.name)
    try:
        with tempfile.TemporaryDirectory() as profile:
            subprocess.run([find_chrome(), "--headless=new", "--disable-gpu",
                            f"--user-data-dir={profile}", "--no-pdf-header-footer",
                            "--allow-file-access-from-files",
                            f"--print-to-pdf={out}", tmp.as_uri()],
                           check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    finally:
        tmp.unlink(missing_ok=True)
    print("wrote", out)


if __name__ == "__main__":
    main()
