# valorant-dma

External Valorant cheat: DMA memory reads off the PCIe bus, Direct2D overlay
on the cheat PC, KMBox hardware mouse. Nothing loads on the game PC.

> Tiếng Việt: [README.vi.md](README.vi.md) · Setup: [SETUP.md](SETUP.md)

## Kit

| Part | What it does |
|---|---|
| FPGA card (Screamer / ZDMA / Enigma) | PCIe endpoint in the game PC, speaks over USB4/TB3 |
| Enclosure | JHL7440 Thunderbolt enclosure, or onboard M.2 |
| Cheat PC | Windows, MemProcFS, this binary |
| Capture card (Elgato / Cam Link) | game PC -> cheat PC, OBS fullscreen preview |
| KMBox B+ / Makcu | second HID mouse, driven over USB serial |

Vanguard sits in the game PC's kernel. It cannot see the FPGA's reads
unless the board leaks weakly (vendor ID, config space, BAR size, TLP
timing). Use a board/firmware with masked PCI IDs and a real BAR.

## Build

```
git clone https://github.com/ufrisk/MemProcFS
mkdir -p vendor && mv MemProcFS vendor/memprocfs
cmake -B build -DCMAKE_GENERATOR="Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Needs `vendor/memprocfs/vmm/vmmdll.h`, `vmm.dll`, `leechcore.dll`.

## Run

```
set VAL_DEVICE=FPGA
build/Release/val_dma.exe
```

`VAL_DEVICE`: `FPGA` (auto-detect), a MemProcFS device string, or a
`memmap` path for offline dumps. The overlay takes the whole primary
monitor; put the OBS fullscreen projector of the capture feed under it.
KMBox port in `src/main.cpp` -> `cfg.kmboxPort`.

## Offset acquisition

The offsets in `src/offsets.h` are FILL. Every patch moves them.

1. Attach MemProcFS to the live game from the cheat PC:
   `vmmdll.exe -device FPGA -pid <pid> -memmap auto`
2. Dump `VALORANT-Win64-Shipping.exe` module range, load the PE in IDA.
3. UE chain is fixed in shape, only the displacements move:
   `UWorld -> OwningGameInstance -> LocalPlayers[0] -> PlayerController
    -> AcknowledgedPawn / PlayerCameraManager -> CameraCache.POV`
4. `APlayerState::PawnPrivate` / `PlayerNamePrivate` / `TeamNum`, and
   `ACharacter::Mesh` / `Health` are the remaining offsets.
5. Bones: `USkeletalMeshComponent::BoneArray` is `TArray<FTransform>`,
   stride `0x30`, translation at `+0x10`. UE5-LWC builds use doubles,
   stride `0x40` - flip `BONE_STRIDE` and widen `Vec3`/`FTransform`.
6. Cross-check every pointer with a live read before trusting it.

`Reader::update` fails closed: any broken link in the chain returns
false and the frame is dropped. Nothing stale renders.

## Calibration

`cfg.countsPerDeg` is counts of mouse movement per degree of view turn.
Measure once: hold a fixed view, send `km.move(100,0)`, read the yaw
delta from the camera, `countsPerDeg = 100 / deltaYaw`. Re-measure on
sensitivity change. `smooth` is the fraction applied per 1 ms poll.

## Limits

- One round trip per read over USB4 is ~2-3 us. The entity walk is
  ~80 reads; move it to `VMMDLL_Scatter_*` when pushing past 240 Hz.
- Vanguard rotates offsets and probes DMA boards. Board firmware and
  offset freshness are the whole game.
- The overlay matches the capture feed only if OBS preview is at native
  resolution on the same display as the overlay.
