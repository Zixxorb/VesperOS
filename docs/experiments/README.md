# Experiments kept for later

- `panel-dma.patch` (2026-12-04): the T-Deck's screen sent by DMA (GDMA, half duplex, within
  Arduino's SPI transaction). Applies to `src/tdeck/TDeckPanel.cpp` as of commit 0910065. The
  aurora ran at ~36 fps (31 without), but the microSD read wrong while the screen animated: see
  docs/TODO.md ("Screen sends by DMA"). Not in the firmware.
