# colors and fonts for the window (dark, like a terminal)
import sys

BG       = "#15171c"   # window
PANEL    = "#1d2028"   # side panel / bars
FIELD    = "#0f1115"   # terminal area
LINE     = "#2b2f3a"
TEXT     = "#d8dce6"
MUTED    = "#7c8396"
ACCENT   = "#4fb3ff"   # commands you typed
GREEN    = "#4cd281"
RED      = "#ff6b6b"
YELLOW   = "#f5c451"
PURPLE   = "#b58cff"

if sys.platform == "darwin":
    MONO = ("Menlo", 13)
    UI   = ("Helvetica Neue", 13)
else:
    MONO = ("DejaVu Sans Mono", 11)
    UI   = ("DejaVu Sans", 10)

MONO_BOLD = (MONO[0], MONO[1], "bold")
TITLE     = (UI[0], 20, "bold")
SMALL     = (UI[0], UI[1] - 2)
