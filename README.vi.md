# valorant-dma

Cheat Valorant dạng external: đọc bộ nhớ qua DMA trên bus PCIe, overlay
Direct2D chạy trên PC phụ, chuột phần cứng KMBox. Không có gì được nạp
vào PC chơi game — không driver, không inject, không handle.

> Bản gốc tiếng Anh: [README.md](README.md) · Hướng dẫn cài đặt: [SETUP.md](SETUP.md)

## Linh kiện

| Linh kiện | Công dụng |
|---|---|
| Card FPGA (Screamer / ZDMA / Enigma) | Cắm vào khe PCIe của PC game, nói chuyện qua USB4/TB3 |
| Hộp enclosure | JHL7440 Thunderbolt enclosure, hoặc khe M.2 có sẵn |
| PC phụ | Windows, MemProcFS, chạy binary này |
| Capture card (Elgato / Cam Link) | PC game → PC phụ, OBS fullscreen preview |
| KMBox B+ / Makcu | chuột HID thứ hai, điều khiển qua USB serial |

Vanguard chạy trong kernel của PC game. Nó không thấy các lần đọc của FPGA
trừ khi board để lộ điểm yếu (vendor ID, config space, kích thước BAR, timing
TLP). Dùng board/firmware có PCI ID đã được che và BAR thật.

## Build

```
# 1. Tải MemProcFS: https://github.com/ufrisk/MemProcFS/releases (file MemProcFS.zip)
#    Giải nén vào: valorant-dma\vendor\memprocfs
#    Thư mục phải có: vmm\vmmdll.h, vmm.dll, leechcore.dll

# 2. Build (PowerShell, đứng trong valorant-dma\)
.\build.ps1
```

`build.ps1` tự tìm CMake + MSVC của VS 2022, cấu hình với generator
`Visual Studio 17 2022`, build Release. Nếu muốn làm tay:

```
& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" -S . -B build -G "Visual Studio 17 2022" -A x64 -DMEMPROC_DIR="C:/path/to/MemProcFS"
& "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" --build build --config Release
```

Cần workload MSVC: Visual Studio Installer → "Desktop development with C++".
CMake của MinGW trên PATH **không build được** project này — `__uuidof` và
`#pragma comment(lib)` là đặc thù MSVC.

## Chạy

```
set VAL_DEVICE=FPGA
build/Release/val_dma.exe
```

`VAL_DEVICE`: `FPGA` (tự dò), một device string của MemProcFS, hoặc đường dẫn
`memmap` để đọc dump offline. Overlay chiếm toàn bộ màn hình chính; đặt cửa sổ
fullscreen projector của OBS (nguồn capture) bên dưới nó. Cổng KMBox nằm trong
`src/main.cpp` → `cfg.kmboxPort`.

## Tìm offset

Các offset trong `src/offsets.h` là FILL. Mỗi patch đều làm chúng xê dịch.

1. Gắn MemProcFS vào game đang chạy từ PC phụ:
   `vmmdll.exe -device FPGA -pid <pid> -memmap auto`
2. Dump vùng module `VALORANT-Win64-Shipping.exe`, mở PE trong IDA.
3. Chuỗi UE cố định về hình dạng, chỉ displacement là đổi:
   `UWorld -> OwningGameInstance -> LocalPlayers[0] -> PlayerController
    -> AcknowledgedPawn / PlayerCameraManager -> CameraCache.POV`
4. `APlayerState::PawnPrivate` / `PlayerNamePrivate` / `TeamNum`, và
   `ACharacter::Mesh` / `Health` là những offset còn lại.
5. Bone: `USkeletalMeshComponent::BoneArray` là `TArray<FTransform>`,
   stride `0x30`, translation ở `+0x10`. Build UE5-LWC dùng double,
   stride `0x40` — đổi `BONE_STRIDE` và nới `Vec3`/`FTransform`.
6. Đối chiếu từng con trỏ bằng một lần đọc live trước khi tin nó.

`Reader::update` fail closed: bất kỳ mắt xích nào gãy thì trả về false và
bỏ frame đó. Không có dữ liệu cũ nào được vẽ ra.

## Hiệu chỉnh

`cfg.countsPerDeg` là số count chuột cho mỗi độ xoay góc nhìn. Đo một lần:
giữ nguyên góc nhìn, gửi `km.move(100,0)`, đọc delta yaw từ camera,
`countsPerDeg = 100 / deltaYaw`. Đo lại khi đổi sensitivity. `smooth` là
phần trăm áp dụng mỗi lần poll 1 ms.

## Giới hạn

- Mỗi lần đọc qua USB4 tốn ~2-3 us một lượt khứ hồi. Entity walk là khoảng
  80 lần đọc; chuyển sang `VMMDLL_Scatter_*` khi muốn vượt 240 Hz.
- Vanguard xoay offset và dò board DMA. Firmware của board và độ mới của
  offset là toàn bộ cuộc chơi.
- Overlay chỉ khớp với nguồn capture khi preview OBS ở đúng độ phân giải gốc
  và nằm trên cùng màn hình với overlay.
