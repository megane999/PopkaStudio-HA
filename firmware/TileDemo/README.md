# TileDemo — the Fluvy-style tile on the 4″ panel

A sketch of its own, not the watch firmware: one card with test data, to look at the design and the motion before it
becomes a layer of the editor. Fluvy's "Linen" tile: the warm card, the icon in a white circle, the pill switch, the
name, the state line and the precision ruler with its knob.

- Tap the card — the switch and the speed animate (70 % ↔ off);
- drag along the ruler — the speed follows the finger, the ticks light up behind it.

![The tile](docs/screenshots/tile-demo.png) — `docs/screenshots/tile-demo.png`

```bash
.venv/bin/python tools/halo_assets.py firmware/TileDemo
.tools/bin/arduino-cli compile --fqbn "esp32:esp32:esp32s3:FlashSize=16M,PSRAM=opi,FlashMode=qio,PartitionScheme=app3M_fat9M_16MB,UploadSpeed=460800" \
  --build-property compiler.cpp.extra_flags=-DHALO_BOARD_GUITION4848 --libraries lib --build-path build/TileDemo firmware/TileDemo
.tools/bin/arduino-cli upload -p /dev/cu.wchusbserial… --input-dir build/TileDemo firmware/TileDemo
```

Press **Load** in PopkaStudio afterwards to put the watch firmware back.
