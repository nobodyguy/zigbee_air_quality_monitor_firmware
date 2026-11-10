# Zigbee air quality monitor firmware
Opensource HA compatible air quality monitor with CO2, temperature and humidity measurements.\
Based on **nRF Connect SDK v3.4.2** (LTS) with the
[Zigbee R23 add-on](https://github.com/nrfconnect/ncs-zigbee) v1.4.0.

![Board closed](./images/board1.jpg)
![Board open](./images/board2.jpg)

## Usage
Left button press - Triggers Zigbee network steering or LED indication (if connected to Zigbee network).\
Left button long press (>15 s) - Factory reset.

Right button press - Toggles RGB LED air quality indication.\
Right button long press (>3 s) - Triggers forced CO2 recalibration of SCD40 sensor, to 400 ppm.
Keep the device in fresh outdoor air for at least 3 minutes before.

The SCD40 settings (altitude, temperature offset, automatic self calibration, recalibration
reference) are Kconfig options in `src/Kconfig.scd4x`, e.g.
`./build.sh -- -DCONFIG_AIR_MONITOR_SCD4X_ALTITUDE=450`.

RGB LED colors (indication is off after boot, toggle it with the right button):\
Green - CO2 below 1000 ppm.\
Orange - CO2 between 1000 and 1600 ppm.\
Red - CO2 above 1600 ppm.\
Purple - Sensor fault, 3 consecutive CO2 readings failed. Clears with the next valid reading.

There are multiple USB UART commands available:
```bash
scd4x self_test # sensor self test
scd4x factory_reset # sensor factory reset, needs recalibration afterwards
led color purple # preview a status color: green, orange, red, purple (sensor fault), off
led rgb 20 0 32 # preview any color, components 0-255 (the status colors use up to 32)
led auto # end the preview, show air quality again
```
`help` lists all commands with a short description, `<command> -h` (e.g. `led -h`,
`led color -h`) describes its subcommands, and Tab completes command names.

Watchdog: if the Zigbee stack stops responding for 60 seconds, the device reboots
itself. After such a reboot, the boot log shows `Previous reset caused by watchdog`.

## Init west workspace (automatic)
Use nRF Connect for VS Code extension.

## Init west workspace (manual)
```bash
cd /workdir
ZEPHYR_BASE="" west init -l /workdir/project/
west update
```

## Building
```bash
./build.sh         # incremental build
./build.sh clean   # pristine build, from scratch
```
It works inside the devcontainer, natively with a local toolchain (see below), and
otherwise on the host it runs itself in the running devcontainer.
Arguments after `--` go to `west build`, e.g. `./build.sh -- -DCONFIG_X=y`.

### Building without Docker
`./setup_env.sh` sets up a local build environment, in Git Bash on Windows or on
Linux/macOS, without installing anything system wide:
```bash
./setup_env.sh                  # everything in C:/ncs (Windows) or ~/ncs
./setup_env.sh --ncs-dir D:/ncs # or elsewhere
./build.sh
```
It reads the NCS version from `west.yml` and puts into `<ncs-dir>`:
- `nrfutil/` - [nrfutil](https://www.nordicsemi.com/Products/Development-tools/nRF-Util),
  downloaded unless it's on PATH
- `toolchains/` - the NCS toolchain (shared with nRF Connect for VS Code, if installed)
- `workspaces/air-quality-monitor/` - the west workspace with this repo linked as
  `project/`, with only the modules from `west.yml` (about 1.3 GB for NCS v3.4.2,
  the toolchain another 3.2 GB)

and writes `ncs_env.local.sh` (not in git), which `ncs_env.sh` and so `build.sh` use.
Nothing is added to PATH or the registry. After changing the NCS version in `west.yml`,
run `./setup_env.sh` again (`ncs_env.sh` warns when they differ); `--workspace DIR`
sets up a separate workspace, e.g. to keep the old one.

To remove it all, delete the `project` link first, so the repo isn't deleted with it
(`cmd //c "rmdir C:\ncs\workspaces\air-quality-monitor\project"` on Windows),
then `<ncs-dir>` and `ncs_env.local.sh`.

`build.sh` applies the SDK patches in `patches/` first, with the `west apply-patches`
command from this repo (`scripts/apply_patches.py`). It can also be run on its own,
e.g. when building from nRF Connect for VS Code, which doesn't use `build.sh`: run it
before the first build and after `west update`. Applied patches are skipped, and when
a patch in this repo has changed, the older applied version is replaced by the current one.

The build is a sysbuild build of two images, MCUboot (`sysbuild/mcuboot.conf`) and the
application, and produces:
- `build/merged_zigbee_nrf52840.hex` - MCUboot bootloader + signed application, for flashing over SWD
- `build/<app>/zephyr/zephyr.signed.bin` - signed application, for firmware updates over USB.
  `<app>` is the name of this repo's directory, `project` in the devcontainer.
  `build.sh` prints the path.

The flash layout is in `boards/zigbee/zigbee.dts` (devicetree partitions, Partition Manager is
deprecated since NCS v3.3).

> Migrating from the NCS v2.2 firmware: run `./setup_env.sh` again, or set up the west
> workspace again in the new devcontainer (`ghcr.io/nrfconnect/sdk-nrf-toolchain:v3.4.2`).
> The flash layout, the bootloader and the signing key stay the same, so devices running the
> v2.2 firmware can be updated over USB DFU and keep their Zigbee network (ZBOSS migrates its
> NVRAM data on the first start).

## Tests
Unit tests (Zephyr ztest) live in `tests/` and run on `native_sim` with twister.
They cover the CO2 fault tracking and LED color thresholds, the Concentration
Measurement cluster value checks, the sensor to ZCL attribute conversion, the
RGB LED state machine and its `led` shell commands. ZBOSS, the SCD4x and the LED strip are replaced by fakes,
so no hardware is needed.

Inside the nRF Connect SDK container:
```bash
./tests/run_tests.sh
```
From the host, with the container running:
```bash
docker exec <container> /workdir/project/tests/run_tests.sh
```
Extra arguments go to twister, e.g. `--inline-logs` to print the log of a failing test.
Results are written to `/tmp/twister-out` inside the container. `native_sim` needs Linux, so
on Windows run them in the container.

> Twister derives test names by stripping every `test_` from the function name,
> so don't use `test_` anywhere but as the prefix (e.g. `test_self_test_x` breaks the report).

## Flashing
The first flash (which installs the MCUboot bootloader) has to be done over SWD:\
`west flash --runner blackmagicprobe --domain mcuboot --elf-file build/merged_zigbee_nrf52840.hex`
(the merged file has both images, so flashing it from one domain is enough)

Zigbee network data is kept, so a paired device stays paired.

`flash.sh` wraps both flashing methods (it only flashes, build first):\
`./flash.sh swd` - MCUboot + application over SWD using a J-Link (`JLinkExe`)\
`./flash.sh dfu` - application only over USB DFU, see below

## Firmware update over USB
Updates use the standard USB DFU protocol with [dfu-util](https://dfu-util.sourceforge.net/)
(`apt install dfu-util`, `brew install dfu-util`, or the Windows release).

With the device running and connected over USB:
```bash
./flash.sh dfu
```
or directly with dfu-util:
```bash
dfu-util -d '2fe3:*,2fe3:53a1' -a 1 -D build/<app>/zephyr/zephyr.signed.bin
```
dfu-util switches the device into DFU mode and downloads the image. The device then
reboots and the bootloader installs the new firmware, which takes about 40 seconds.
USB is disconnected meanwhile. `flash.sh` waits for the device to come back, and
before the download, for the device to show up.
The previous firmware is kept as a backup: if the new firmware fails to start the
Zigbee stack, the bootloader restores the previous one on the next reset.

**Recovery mode:** if the running firmware can't be updated (e.g. a broken USB),
unplug the device, hold the left (pairing) button and plug it back in. The pairing LED
lights up and the bootloader waits for the same `dfu-util` command as above.

Notes:
- The `Invalid DFU suffix signature` warning printed by dfu-util is harmless.
- The device enumerates as `2fe3:0100` while the firmware runs, `2fe3:53a2` in
  recovery mode and `2fe3:53a1` in DFU mode. The `-d` option limits dfu-util to these,
  so other DFU capable devices (e.g. a webcam) are ignored.
- On Linux, non-root access may need a udev rule, e.g. in `/etc/udev/rules.d/99-air-quality-monitor.rules`:
  `SUBSYSTEM=="usb", ATTR{idVendor}=="2fe3", MODE="0666"`
- Images are signed with MCUboot's default development key
  (`bootloader/mcuboot/root-ec-p256.pem`). To use your own, set
  `SB_CONFIG_BOOT_SIGNATURE_KEY_FILE` in `sysbuild.conf`.
  Devices must then be re-flashed over SWD once.
- The firmware uses Zephyr's legacy USB device stack, which is deprecated (the build prints
  deprecation warnings). It is still part of the NCS v3.4 LTS, and MCUboot's USB DFU mode
  depends on it.

## Debugging
Flash `merged_zigbee_nrf52840.hex` from the same build first (see Flashing). The bootloader
checks the application signature, and the plain `zephyr.elf` doesn't contain it.

GDB:\
`west debug --runner blackmagicprobe`

Or you can use this `./.vscode/launch.json` config for Cortex-Debug extension. Replace
`<zephyr-sdk>` with the Zephyr SDK of the toolchain (`echo $ZEPHYR_SDK_INSTALL_DIR` in a
shell that sourced `ncs_env.sh`) and `<app>` as in Building:
```json
{
    "version": "0.2.0",
    "configurations": [
        {
            "name": "Zephyr nRF52840",
            "cwd": "${workspaceFolder}",
            "request": "launch",
            "type": "cortex-debug",
            "servertype": "bmp",
            "BMPGDBSerialPort": "/dev/ttyACM0",
            "armToolchainPath": "<zephyr-sdk>/gnu/arm-zephyr-eabi/bin",
            "gdbPath": "<zephyr-sdk>/gnu/arm-zephyr-eabi/bin/arm-zephyr-eabi-gdb",
            "interface": "swd",
            "runToEntryPoint": "main",
            "showDevDebugOutput": "raw",
            "executable": "${workspaceFolder}/build/<app>/zephyr/zephyr.elf",
            "preLaunchCommands": [
                "add-symbol-file ${workspaceFolder}/build/<app>/zephyr/zephyr.elf"
              ]
        },
    ]
}
```
