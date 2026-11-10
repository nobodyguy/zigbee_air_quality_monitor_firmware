# Zigbee OTA updates via Zigbee2MQTT: implementation plan

Status: **planned, not implemented.** This document records the feasibility
analysis and the steps needed to update the firmware over the air from
Zigbee2MQTT (Z2M), including publishing images so other users can install them.

**Verdict:** feasible. The bootloader and partition work that OTA depends on is
already in place (MCUboot + USB DFU). What remains is the Zigbee OTA client in
the firmware, OTA support in the Z2M converter, and a way to host the images and
the OTA index.

---

## 1. Starting point

Already done as part of the MCUboot / USB DFU work:

| Piece | Where | Relevance to OTA |
|---|---|---|
| MCUboot bootloader, swap-using-move | `sysbuild.conf`, `sysbuild/mcuboot.conf` | Swaps a downloaded image in and rolls back if it isn't confirmed |
| Static partition layout | `boards/zigbee/zigbee.dts` | `slot1_partition` (460 KB) is the slot Zigbee OTA downloads into, the same slot USB DFU uses. USB DFU and Zigbee OTA can coexist |
| Image confirmation | `confirm_running_image()` in `src/main.c` | Required for a safe OTA. See the caveat in section 5.3 about when it's called |
| NCS v3.4.2 + Zigbee R23 add-on v1.4.0 | `west.yml` | The add-on ships the `zigbee_fota` library (ZCL OTA Upgrade client on top of `dfu_target` / MCUboot) |

Reference implementation: the add-on's `light_switch` sample with `prj_fota.conf`
(`ncs-zigbee/samples/light_switch`, built with `FILE_SUFFIX=fota`). On the
nRF52840 DK it puts the secondary slot in external flash, this board keeps it
in internal flash.

---

## 2. Firmware changes

### 2.1 Kconfig (`configuration/zigbee/prj.conf`)

```conf
CONFIG_ZIGBEE_FOTA=y
CONFIG_ZIGBEE_FOTA_MANUFACTURER_ID=0x....   # freeze forever, see 5.4
CONFIG_ZIGBEE_FOTA_IMAGE_TYPE=0x....        # freeze forever, see 5.4
CONFIG_ZIGBEE_FOTA_HW_VERSION=1
CONFIG_ZIGBEE_FOTA_COMMENT="AirQualityMonitor"
CONFIG_ZIGBEE_FOTA_ENDPOINT=2               # must not collide with endpoint 1

# OTA file version is derived from this. Bump it on EVERY release,
# because Z2M only offers images with a higher file version.
CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION="1.1.0+0"
```

Check the exact symbol names and defaults against the add-on
(`ncs-zigbee/subsys/lib/zigbee_fota/Kconfig`) during implementation.

### 2.2 Code (`src/main.c`)

1. **Second endpoint for the OTA client cluster.** Declare an OTA Upgrade
   client endpoint and switch the device context from
   `ZBOSS_DECLARE_DEVICE_CTX_1_EP` to `ZBOSS_DECLARE_DEVICE_CTX_2_EP`.
   Copy the endpoint declaration from the `light_switch` sample.
2. **Initialization:** call `zigbee_fota_init()` at startup. It takes a callback
   for FOTA events (progress, finished, error), and on "finished" the app
   reboots into the new image.
3. **Signal handler:** forward signals to `zigbee_fota_signal_handler()` from
   `zboss_signal_handler()`.
4. **ZCL callback:** register a device callback with `ZB_ZCL_REGISTER_DEVICE_CB`
   that forwards OTA events to `zigbee_fota_zcl_cb()`.

Estimated size: about 30 lines of glue plus the endpoint declaration.

### 2.3 Build output

With FOTA enabled, the build writes a `*.zigbee` file to `build/` (the add-on's
sysbuild step, `ncs-zigbee/sysbuild/CMakeLists.txt`). This is the signed
application (`zephyr.signed.bin`, with `CONFIG_ZIGBEE_FOTA_GENERATE_LEGACY_IMAGE_TYPE`)
wrapped in a Zigbee OTA header, and it's the file Z2M serves to the device.

### 2.4 Size check

The application (ZBOSS + USB + sensors + FOTA + `dfu_target`) must fit in the
primary/secondary slot, about **456 KB** max (see `boards/zigbee/zigbee.dts`).
Without FOTA, the NCS v3.4.2 build is about 358 KB. After the first FOTA build,
compare `build/<app>/zephyr/zephyr.signed.bin` against that limit.

---

## 3. Zigbee2MQTT side

### 3.1 Converter (`z2m/airQualityMonitor.js`)

Declare OTA support. Without it, Z2M answers every *Query Next Image Request*
with "no image available".

- **Z2M 1.x** (the current converter's style):
  ```js
  const ota = require("zigbee-herdsman-converters/lib/ota");
  // in definition:
  ota: ota.zigbeeOTA,
  ```
- **Z2M 2.x:** `ota: true`. Note that the external converter format changed in
  2.x, so the whole converter needs porting anyway.

**Open question:** which Z2M version(s) to support.

### 3.2 OTA index

Z2M's `configuration.yaml`:

```yaml
ota:
  zigbee_ota_override_index_location: <local path or URL to index.json>
```

Index entry:

```json
[
  {
    "fileVersion": 16842752,
    "fileSize": 123456,
    "manufacturerCode": 4660,
    "imageType": 1,
    "sha512": "<sha512 of the .zigbee file>",
    "url": "https://github.com/<owner>/<repo>/releases/download/v1.1.0/<file>.zigbee",
    "modelId": "AirQualityMonitor_v1.0"
  }
]
```

- Z2M matches on `manufacturerCode` + `imageType` and only offers a higher
  `fileVersion`.
- `modelId` limits the entry to this device. Always include it (see 5.4).
- Take `fileVersion` from the OTA header of the built `.zigbee` file, not by
  hand.

After that, "Check for update" / "Update" in Z2M's OTA tab works as it does for
commercial devices.

---

## 4. Publishing images publicly

### 4.1 Hosting

- **Images:** one GitHub Release per version, with the `.zigbee` file attached
  as a release asset. Release asset URLs never change, and an index entry must
  always point at the exact same bytes.
- **Index:** `ota/index.json` in this repo. Users point
  `zigbee_ota_override_index_location` at its raw URL:
  `https://raw.githubusercontent.com/<owner>/<repo>/main/ota/index.json`.

### 4.2 Release automation (GitHub Actions)

On a version tag:

1. Run `west build` (with the private signing key from a GitHub secret, see 4.3).
2. Read `fileVersion` from the OTA header, and compute `fileSize` and `sha512`.
3. Create the release and upload the `.zigbee` file (plus `zephyr.signed.bin`
   and `merged_zigbee_nrf52840.hex` for USB DFU / SWD users).
4. Add the new entry to `ota/index.json` and commit it.

This avoids hand edits where mistakes happen (wrong hash, version not bumped).

### 4.3 Signing key: must be fixed before the first public release

`sysbuild.conf` doesn't set `SB_CONFIG_BOOT_SIGNATURE_KEY_FILE`, so
images are signed with **MCUboot's default development key, whose private half
is public**. Anyone could build an image the bootloader accepts.

- Generate a project key: `imgtool keygen -k <key>.pem -t ecdsa-p256`.
- Set `SB_CONFIG_BOOT_SIGNATURE_KEY_FILE` in `sysbuild.conf`, without
  committing the private key. Add it to `.gitignore` and pass it to CI as a
  secret.
- Store a backup of the key somewhere safe. If it's lost, no further updates can
  be signed for devices in the field.
- **The public key is compiled into the bootloader, and MCUboot can't update
  itself.** Changing keys later means reflashing every device over SWD, so this
  has to be settled before anyone flashes the OTA-capable build.

### 4.4 Optional: zero-config for users

- **Upstream the device definition** to zigbee-herdsman-converters (DIY devices
  live in `src/devices/custom_devices_diy.ts`) with OTA enabled. Users then
  don't need the external converter.
- **Submit images to [Koenkk/zigbee-OTA](https://github.com/Koenkk/zigbee-OTA)**,
  the repo behind Z2M's default index. Users then don't need the override
  setting. Check the repo's contribution guidelines first. `modelId`
  filtering is essential in a shared index.
- Self-hosting (4.1) is the low-effort start. Upstreaming can come later without
  any firmware change.

### 4.5 Licensing

The binaries include ZBOSS and other NCS components under the Nordic 5-Clause
license. That allows binary redistribution for use on Nordic chips, which this
project is. Keep the license notices in the release.

---

## 5. Caveats and decisions

### 5.1 Transfer time

The device is a Zigbee end device, so OTA blocks (about 50–64 bytes each) arrive
through the parent's polling. A 300–400 KB image can take **tens of minutes to
over an hour**, depending on poll rate and network load. Consider fast polling
while a transfer is in progress.

### 5.2 First install is manual

OTA only works for devices that already run the MCUboot + FOTA build. Every
device has to be flashed once over USB DFU or SWD. Document this in the README.

### 5.3 When to confirm the image

`confirm_running_image()` currently runs on `ZB_ZDO_SIGNAL_SKIP_STARTUP`, which
fires **before** the device rejoins the network. An image that boots but can't
rejoin would confirm itself, leaving no OTA path back (only USB DFU). Move the
confirmation to a successful `ZB_BDB_SIGNAL_DEVICE_REBOOT` /
`ZB_BDB_SIGNAL_DEVICE_FIRST_START`.

### 5.4 Manufacturer code and image type

There's no manufacturer code assigned by the CSA, so the value will be a
placeholder or someone else's code. Consequences:

- Z2M matches on code + image type, so always include `modelId` in index
  entries to avoid offering this image to an unrelated device.
- Once devices are in the field, **never change these values**. Devices with
  old values would stop matching the index. Treat them like the partition
  layout.

### 5.5 Versioning

- Bump `CONFIG_MCUBOOT_IMGTOOL_SIGN_VERSION` on every release, or Z2M won't
  offer the update.
- Consider keeping the Basic cluster `sw_build_id` / `date_code` in step with
  it, so Z2M shows the running version.

---

## 6. Implementation checklist

- [ ] Decide which Z2M version(s) to support (1.x / 2.x)
- [ ] Choose and freeze the manufacturer code and image type
- [ ] Generate the MCUboot signing key, wire it up, keep it out of git and back it up
- [ ] Add FOTA Kconfig + OTA endpoint + glue code (section 2)
- [ ] Move image confirmation to after a successful network join (5.3)
- [ ] Build and check the image size against the ~456 KB limit
- [ ] Update the Z2M converter with OTA support (3.1)
- [ ] Test end to end with a local index: v1 → v2 update, plus a rollback test with a deliberately broken image
- [ ] Add `ota/index.json` and the release workflow (4.1, 4.2)
- [ ] README: first-time flashing, Z2M OTA configuration
- [ ] Optional: upstream to zigbee-herdsman-converters / Koenkk/zigbee-OTA
