"""Sphinx configuration for SerialXML's Read the Docs website."""

import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent / "_ext"))

project = "SerialXML"
author = "SerialXML contributors"
html_show_copyright = False
version = "1.0"
release = "1.0.3"

extensions = ["myst_parser", "cpp26"]
source_suffix = {".rst": "restructuredtext", ".md": "markdown"}
root_doc = "index"
exclude_patterns = ["README.md", "_snippets"]
templates_path = ["_templates"]
myst_heading_anchors = 3
highlight_language = "cpp"
pygments_style = "friendly"
pygments_dark_style = "github-dark"
nitpicky = True
# The standard library is external, and marker backing types are intentionally opaque.
# Keep checks enabled for all actual SerialXML public symbols.
nitpick_ignore_regex = [("cpp:identifier", r"std::.*")]
nitpick_ignore = [
    ("cpp:identifier", marker + "_")
    for marker in (
        "attribute", "skip", "raw", "cdata", "unpack", "no_unpack", "no_iter",
        "exclude_on_empty", "optional", "setter",
    )
]

html_theme = "furo"
html_title = "SerialXML 1.0.3"
html_static_path = ["_static"]
html_css_files = ["custom.css"]
html_js_files = ["api-search.js"]
html_theme_options = {
    "light_css_variables": {
        "color-brand-primary": "#00695c",
        "color-brand-content": "#006457",
        "color-foreground-primary": "#142322",
        "color-foreground-secondary": "#495e59",
        "color-background-primary": "#fffefa",
        "color-background-secondary": "#f2f4ed",
        "color-background-border": "#d4ddd5",
        "color-sidebar-background": "#f2f4ed",
        "color-sidebar-link-text": "#495e59",
    },
    "dark_css_variables": {
        "color-brand-primary": "#72debc",
        "color-brand-content": "#85ead0",
        "color-foreground-primary": "#f5f6ec",
        "color-foreground-secondary": "#b1c8c1",
        "color-background-primary": "#142322",
        "color-background-secondary": "#1c322f",
        "color-background-border": "#35524b",
        "color-sidebar-background": "#112b27",
        "color-sidebar-link-text": "#b1c8c1",
    },
    "source_repository": "https://github.com/EJainDev/SerialXML/",
    "source_branch": "main",
    "source_directory": "docs/",
}

# Fill this in after importing the repository into Read the Docs.
# Read the Docs supplies its canonical URL automatically during hosted builds.
READTHEDOCS_URL = ""
html_baseurl = os.environ.get("READTHEDOCS_CANONICAL_URL", READTHEDOCS_URL)
if os.environ.get("READTHEDOCS") == "True":
    html_context = {
        "READTHEDOCS": True,
        "READTHEDOCS_PROJECT": os.environ.get("READTHEDOCS_PROJECT", ""),
        "READTHEDOCS_VERSION": os.environ.get("READTHEDOCS_VERSION", ""),
    }
