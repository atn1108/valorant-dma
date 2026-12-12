# valorant-dma

Cheat Valorant dạng **external**. Đọc bộ nhớ game qua **DMA** trên bus PCIe
từ một PC thứ hai, vẽ overlay Direct2D, bắn chuột qua **KMBox**. Không có
driver, không inject, không handle nào trên PC chơi game.

> English: [README.md](README.md) · Hướng dẫn từng bước: [SETUP.md](SETUP.md)

---

## Kiến trúc

```
PC GAME                          PC PHỤ
┌──────────────────────┐         ┌──────────────────────────────┐
│ Valorant + Vanguard   │         │ val_dma.exe                  │
│        ▲              │         │   ├─ MemProcFS (vmm.dll)     │
│        │ HDMI         │         │   ├─ overlay Direct2D        │
│   card FPGA ────USB-C───────────┼──▶│   └─ KMBox (COM port)    │
│  (khe PCIe)           │         │                              │
└──────────────────────┘         └──────────────────────────────┘
        │                                      ▲
        └──────── chuột (KMBox passthrough) ───┘
```

Điểm mấu chốt: card FPGA là một thiết bị PCIe, đọc thẳng RAM vật lý của PC
game. Vanguard nằm trong kernel PC game — nó không thấy gì để quét, vì cheat
không chạy ở đó.

## Linh kiện

| Thứ | Vai trò |
|---|---|
| Card FPGA (Screamer / ZDMA / Enigma) | gắn khe PCIe của PC game, uplink USB-C sang PC phụ |
| PC phụ chạy Windows x64 | chạy `val_dma.exe`, OBS, KMBox |
| Capture card (Elgato HD60 X / Cam Link) | HDMI từ PC game sang PC phụ |
| KMBox B+ / Makcu | chuột HID phần cứng, nhận lệnh qua cổng COM |
| Dây HDMI + USB-C | nối hai máy |

Không cần enclosure nếu PC game có khe PCIe trống. Laptop thì cần enclosure
Thunderbolt — và phải tắt Kernel DMA Protection, xem `SETUP.md` bước 2.

## Yêu cầu phần mềm

- **Visual Studio 2022** với workload *Desktop development with C++* (MSVC)
- **CMake** — không bắt buộc cài riêng, `build.ps1` dùng CMake có sẵn trong VS
- **MemProcFS v5.x** — tải ở [releases](https://github.com/ufrisk/MemProcFS/releases)
- **OBS Studio** trên PC phụ (cho capture preview)
- **Driver USB serial** cho KMBox (Windows 10/11 tự nhận)

CMake của MinGW **không build được** project này — code dùng `__uuidof` và
`#pragma comment(lib)`, chỉ MSVC hiểu.

## Cài đặt

Chỉ cần **một lệnh**. Trong PowerShell, đứng ở `valorant-dma\`:

```powershell
.\build.ps1
```

Script tự làm hết:

1. Tìm CMake + MSVC của Visual Studio 2022
2. Tải MemProcFS v5.x mới nhất về `vendor\memprocfs\` (nếu chưa có)
3. Cấu hình CMake với generator `Visual Studio 17 2022`, build Release
4. Copy `vmm.dll`, `leechcore.dll`, `FTD3XX*.dll` ra cạnh exe

Kết quả:

```
[build] OK -> ...\valorant-dma\build\Release\val_dma.exe
```

### Yêu cầu duy nhất

**Visual Studio 2022** (Community là đủ) với workload
**"Desktop development with C++"**.

Trong Visual Studio Installer → Modify → tick workload đó → Install.
CMake và MSVC nằm sẵn trong VS, **không cần cài riêng**.

Lần build đầu cần internet để tải MemProcFS (~7 MB). Các lần sau chạy offline.

### Tuỳ chọn

```powershell
.\build.ps1 -MemProc "D:\MemProcFS"   # dùng bản MemProcFS có sẵn
.\build.ps1 -SkipDownload             # không tải, báo lỗi nếu thiếu
```

Nếu muốn làm tay (PowerShell **không** dùng `^`):

```powershell
$cmake = "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
& $cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DMEMPROC_DIR="C:/path/to/MemProcFS"
& $cmake --build build --config Release
```

Trên PC phụ:

```powershell
cd vendor\memprocfs
.\vmmdll.exe -device FPGA -v
```

Thấy thông tin firmware FPGA, không lỗi → card sống, bus đọc được.

`device not found` → dây USB-C, cổng, hoặc card không có điện. Sửa cái đó
trước, đừng đụng vào game.

## Chạy

PC game: mở Valorant, dừng ở màn hình đăng nhập.

PC phụ:

```powershell
cd valorant-dma
$env:VAL_DEVICE = "FPGA"
build\Release\val_dma.exe
```

Output mong đợi:

```
[dma] pid=12345 base=0x7ff6xxxxxxxx
[kmbox] open \\.\COM4
```

- `attach failed` → game chưa chạy, hoặc sai tên process
- `[kmbox] not open` → sai cổng COM trong `src/main.cpp` → `cfg.kmboxPort`
- Overlay không hiện → xem `SETUP.md`, mục Troubleshooting

## Điền offset

`src/offsets.h` toàn bộ là `0x0` với ghi chú `// FILL`. Mỗi patch của Riot
đều làm chúng xê dịch. Chuỗi thì cố định:

```
GWorld
 └─ OwningGameInstance
     └─ LocalPlayers[0]
         └─ PlayerController
             ├─ AcknowledgedPawn        (local pawn)
             └─ PlayerCameraManager
                 └─ CameraCache.POV     (Location, Rotation, FOV)

UWorld
 └─ GameState
     └─ PlayerArray[i]  (APlayerState*)
         ├─ PawnPrivate
         │   ├─ Mesh → BoneArray (stride 0x30, translation +0x10)
         │   └─ Health
         ├─ PlayerNamePrivate
         └─ TeamNum
```

Quy trình mỗi patch:

1. `vmmdll.exe -device FPGA -pid <pid> -memmap auto`
2. Dump module `VALORANT-Win64-Shipping.exe`, mở trong IDA/Ghidra
3. Tìm FName `PersistentLevel`, xref, đi ngược lên `UWorld`
4. Kiểm từng mắt xích bằng đọc live:
   `vmmdll.exe -device FPGA -pid <pid> -read <va>`
5. Điền hằng số, chạy lại `val_dma.exe`, xem debug print camera
6. `fov ≈ 103` và camera chạy theo nền màn hình login → chuỗi đúng

`Reader::update` **fail closed**: sai một mắt xích là trả về `false`, bỏ
frame đó. Không bao giờ vẽ dữ liệu cũ.

Build UE5-LWC dùng `double` cho `FVector` → đổi `BONE_STRIDE` thành `0x40`
và nới `Vec3`/`FTransform` trong `src/game.h`.

## Hiệu chỉnh aim

`cfg.countsPerDeg` = số count chuột cho mỗi độ xoay góc nhìn.

1. Vào game, giữ nguyên góc nhìn
2. Gửi `km.move(100,0)` qua KMBox
3. Đọc delta yaw từ camera debug print
4. `countsPerDeg = 100 / deltaYaw`

Đo lại mỗi lần đổi sensitivity trong game.

| Tham số | Ý nghĩa | Gợi ý |
|---|---|---|
| `smooth` | phần trăm bám mỗi lần poll 1 ms | `0.30` nhanh, `0.12` giống tay người |
| `aimFovPx` | bán kính bắt mục tiêu (pixel) | `240` rộng, `120` kín đáo |
| `aimKey` | phím kích hoạt | `VK_XBUTTON2` = chuột 5 |

## Cấu trúc project

```
valorant-dma/
├─ CMakeLists.txt
├─ build.ps1              # build Release, tự tìm VS 2022
├─ README.md              # bản tiếng Anh
├─ README.vi.md           # file này
├─ SETUP.md               # hướng dẫn từng bước + troubleshooting
└─ src/
   ├─ offsets.h           # toàn bộ offset (FILL mỗi patch)
   ├─ dma.h               # bọc MemProcFS: attach, read, TArray, FString
   ├─ game.h / game.cpp   # entity walk, bone, world-to-screen
   ├─ kmbox.h             # chuột phần cứng qua serial
   └─ main.cpp            # overlay D2D, vòng đọc, vòng aim
```

## Xử lý lỗi thường gặp

| Lỗi | Nguyên nhân |
|---|---|
| `Khong tim thay MSVC` | thiếu workload C++ trong Visual Studio Installer |
| `Khong tim thay MemProcFS` | chưa giải nén, hoặc thiếu `vmmdll.h` ở gốc |
| `device not found` | dây USB-C, cổng, điện của card |
| Mọi lần đọc trả về 0 | Kernel DMA Protection bật → `msinfo32` phải ghi **Off** |
| `attach failed` | game chưa chạy, sai tên exe |
| Overlay đen thui | `SetLayeredWindowAttributes` fail, hoặc D2D init lỗi |
| Box lệch khỏi người | OBS preview bị scale hoặc không fullscreen đúng màn hình |
| Aim kéo sai hướng | `countsPerDeg` sai |
| Tụt FPS | entity walk chưa batch, chuyển sang `VMMDLL_Scatter_*` |

## Giới hạn

- Mỗi lần đọc qua USB4 mất ~2-3 µs khứ hồi. Entity walk khoảng 80 lần đọc →
  ổn tới ~144 Hz. Vượt nữa thì dùng `VMMDLL_Scatter_PrepareEx` để gộp một
  lần chuyển.
- Overlay chỉ khớp khi preview OBS ở đúng độ phân giải gốc, cùng màn hình.
- Riot xoay offset và dò board DMA. Firmware của board và độ mới của offset
  là toàn bộ cuộc chơi.
- Không có gì đảm bảo không bị ban. Toàn bộ rủi ro nằm ở danh tính thiết bị
  PCIe và hành vi trong trận, không nằm ở code này.
