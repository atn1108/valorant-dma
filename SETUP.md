# SETUP — from cardboard to boxes

## 0. Kit check

- FPGA card (Screamer / ZDMA / Enigma) — PCIe, with the USB-C/SMA uplink port on the bracket
- USB3/USB-C cable, card → cheat PC
- Cheat PC (Windows 10/11 x64), with a free USB3 port and a free USB3 for the capture card
- Capture card (Elgato HD60 X / Cam Link) — game PC HDMI out → cheat PC
- KMBox B+ / Makcu + a spare USB mouse if you want pass-through
- Separation cable for the game PC's HDMI (game PC monitor stays on the game PC)

## 1. Game PC — card in, before anything else

1. Power off, unplug, hold power 5 s.
2. Card into a PCIe x1/x4 slot (or x16). Screw it down.
3. USB-C from the card's bracket → cheat PC.
4. HDMI from the game PC's GPU → capture card → cheat PC.
5. Boot. Device Manager should show an unknown PCI device (vendor-specific,
   no driver). **That is correct** — a card with a driver gets probed.
6. Reboot again. Confirm it is still enumerated and the slot is stable.

If the card is in a Thunderbolt enclosure: enclosure on the game PC,
approve the device in the BIOS/TB security prompt **before Windows loads**,
then the same uplink cable to the cheat PC.

## 2. Game PC — BIOS

| Setting | Value |
|---|---|
| VT-d / IOMMU | on or off, does not matter by itself |
| Kernel DMA Protection | **off** |
| Thunderbolt security | none / legacy (if TB enclosure) |
| Secure Boot | on (the game requires it) |
| Above 4G decoding | on |
| Resizable BAR | irrelevant |

After boot, on the game PC:

```
msinfo32
```

System Summary → **Kernel DMA Protection: Off**. If it says On, stop.
The card cannot read through an IOMMU domain. Move the card to an internal
slot and/or turn the BIOS toggle off. On most desktops it is off already;
on Thunderbolt laptops it is on and stays on.

## 3. Cheat PC — MemProcFS

`build.ps1` downloads this automatically on the first build. If you want it
now, run the build script once (step 6), or fetch it by hand:

```
https://github.com/ufrisk/MemProcFS/releases  ->  win_x64 zip
extract to valorant-dma\vendor\memprocfs\
```

The headers sit at the root of that folder, not in a `vmm\` subfolder.

Verify the card is visible:

```
cd vendor\memprocfs
.\vmmdll.exe -device FPGA -v
```

Expect: device found, FPGA firmware info, no errors. If it says "device not
found" — USB cable, port, or the card is not receiving power. Fix that
before touching the game.

Optional, useful for exploring memory:

```
.\memprocfs.exe -device FPGA -mount M
```

The game shows up as `M:\pid\<pid>-VALORANT-Win64-Shipping.exe\...`.

## 4. Capture path

1. OBS on the cheat PC, Video Capture Device = the capture card.
2. Resolution = game PC native. FPS = 60+.
3. Right-click preview → **Fullscreen Projector** → the primary monitor.
4. The overlay window will sit on top of that preview, same monitor.

If the preview is letterboxed or scaled, the ESP will float off the target.
Match resolutions exactly before calibrating anything.

## 5. KMBox

1. Physical mouse → KMBox input.
2. KMBox output → game PC USB (the game sees this HID).
3. KMBox control port → cheat PC USB (shows up as a COM port).
4. Note the COM number, put it in `src/main.cpp` → `cfg.kmboxPort`.

Test before Valorant: run the tool with a text editor open on the game PC?
No — test with the game PC's cursor:

```
km.move(100,0)
```

sent over the COM port moves the game PC's cursor 100 counts right.
If it doesn't, the port or the baud is wrong.

## 6. Build

PowerShell, from `valorant-dma\`:

```
.\build.ps1
```

That script finds VS 2022's CMake and MSVC, configures, and builds Release.
Manual equivalent, one line each — PowerShell does not use `^`, and a
MinGW CMake on PATH cannot build this:

```
$cmake = "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DMEMPROC_DIR="C:/path/to/MemProcFS"
& $cmake --build build --config Release
```

`vmm.dll` and `leechcore.dll` are copied next to the exe by the build.
Target: `/W4 /permissive-` clean.

Prereqs: VS 2022 with "Desktop development with C++". `build.ps1` pulls
MemProcFS into `vendor\memprocfs\` on its own; `-MemProc` and `-SkipDownload`
are the overrides.

## 7. First run — login screen only

1. Game PC: launch Valorant, stop at the login screen. Do not log in yet.
2. Cheat PC:

```
set VAL_DEVICE=FPGA
build\Release\val_dma.exe
```

3. Expect:

```
[dma] pid=12345 base=0x7ff6...
[kmbox] open \\.\COM4
```

4. Add a temporary debug print in `Reader::update` and read the camera while
   the login background moves:

```
printf("cam %.1f %.1f %.1f fov %.1f
", cam.loc.x, cam.loc.y, cam.loc.z, cam.fov);
```

Camera values moving + fov ≈ 103 = the chain is correct.

## 8. Offsets — the actual work

The chain in `offsets.h` is fixed in shape, only the displacements move:

```
GWorld
  -> OwningGameInstance
    -> LocalPlayers[0]
      -> PlayerController
        -> AcknowledgedPawn / PlayerCameraManager
           -> CameraCache.POV (loc, rot, fov)
  -> GameState
    -> PlayerArray[i] -> PawnPrivate / PlayerNamePrivate / TeamNum
      -> Pawn.Mesh -> BoneArray (stride 0x30, translation +0x10)
      -> Pawn.Health
```

Workflow per patch:

1. `vmmdll.exe -device FPGA -pid <pid> -memmap auto`
2. Dump the module, open in IDA/Ghidra.
3. Find the FName "PersistentLevel", cross-reference, walk to `UWorld`.
4. Verify each hop with a live read:
   `vmmdll.exe -device FPGA -pid <pid> -read <va>` → sane pointers or floats.
5. Fill the constant, rerun `val_dma`, watch the debug prints.
6. Fail closed is the design: a wrong hop returns empty, not garbage.

## 9. Calibration

```
# hold a fixed view in game, then send:
km.move(100,0)
```

Read the yaw delta from the camera debug print.

```
countsPerDeg = 100 / deltaYawDegrees
```

Put it in `cfg.countsPerDeg`. Re-measure if sensitivity changes.

Aim feel: `smooth` 0.30 snaps, 0.12 reads like a hand, `aimFovPx` 240 is a
wide net, 120 is subtle.

## 10. In-game — burner only

1. Burner account, Deathmatch or a custom game with one friend.
2. Overlay on top of the OBS preview, boxes on the enemies.
3. 30 seconds is enough. Confirm, then close.
4. Never test a fresh offset set or a fresh firmware on the main.

## Troubleshooting

| Symptom | Cause |
|---|---|
| `device not found` | USB cable/port, card power, card not seated |
| All reads return zero | Kernel DMA Protection on, or card in an IOMMU-isolated slot |
| `attach failed` | game not running, or wrong exe name |
| No overlay at all | window created but D2D failed — check console |
| Overlay black rectangle | color-key not applied — `SetLayeredWindowAttributes` failed |
| Boxes offset/drift | OBS preview scaled or not fullscreen on the overlay monitor |
| Boxes on teammates only | team offset wrong, `TeamNum` reads 0 |
| Aim pulls wrong direction | `countsPerDeg` wrong or inverted `aimKey` |
| FPS tanking | reads not batched — move the entity walk to `VMMDLL_Scatter_*` |
| Game closes on launch | not this build — it touches nothing on the game PC |
