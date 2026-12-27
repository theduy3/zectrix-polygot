# Agent notes

## Verification

Run host tests with:

```sh
cmake -S firmware/host -B firmware/build-host
cmake --build firmware/build-host
ctest --test-dir firmware/build-host --output-on-failure
```

On this Mac, ESP-IDF 6.1 is a self-contained copy under `/private/tmp/monica-slow-idf-i1SUdU`. `export.sh` does not succeed because some optional debug tools are absent, but builds work when the environment is set explicitly:

```sh
export IDF_PATH=/private/tmp/monica-slow-idf-i1SUdU/src
export IDF_TOOLS_PATH=/private/tmp/monica-slow-idf-i1SUdU/tools
export IDF_PYTHON_ENV_PATH="$IDF_TOOLS_PATH/python_env/idf6.1_py3.11_env"
export PYTHON="$IDF_PYTHON_ENV_PATH/bin/python"
export ESP_IDF_VERSION=6.1.0
export ESP_ROM_ELF_DIR="$IDF_TOOLS_PATH/tools/esp-rom-elfs/20241011"
export PATH="$IDF_PYTHON_ENV_PATH/bin:$IDF_TOOLS_PATH/tools/xtensa-esp-elf/esp-15.2.0_20251204/xtensa-esp-elf/bin:$PATH"
python "$IDF_PATH/tools/idf.py" -C firmware -B "$PWD/firmware/build-family" -DMONICA_FAMILY_DECK=ON build
```

`/private/tmp` may not survive a reboot. The family deck and generated update artifacts are private and ignored by Git; do not publish them.

After a USB migration flash, the Note 4 can remain in `DOWNLOAD(USB/UART0)` because a USB-Serial/JTAG hard reset does not re-sample the boot strapping pins. If the monitor shows `waiting for download`, run `python -m esptool --chip esp32s3 -p PORT --after watchdog-reset read-mac` once, then monitor normally.

## Firmware constraints

The OTA app slots are `0xF0000` bytes. Check the final `monica.bin binary size` line after every wireless/networking change. The family firmware currently has only about 10% flash headroom. The 14 MB deck has no second slot, so deck writes are not power-loss atomic.
