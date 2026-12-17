# Data

Put ITCH files here. This folder is git-ignored apart from this note.

1. Download one TotalView-ITCH 5.0 sample day from Nasdaq's public directory:
   `https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH/` (files are named like `MMDDYYYY.NASDAQ_ITCH50.gz`,
   several GB each).
2. Decompress it once, so it can be memory-mapped:
   - Linux/WSL: `gunzip -k 01302019.NASDAQ_ITCH50.gz`
   - Windows: 7-Zip (or right-click > Extract All on recent Windows 11 builds).
3. Check that the first phase works on it:
   `build/release/itch_stats data/01302019.NASDAQ_ITCH50`

Also download the spec PDF (Nasdaq TotalView-ITCH 5.0) and keep it next to the data. Section 4
lists every message layout.
