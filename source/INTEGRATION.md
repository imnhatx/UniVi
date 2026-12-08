# Hợp đồng tích hợp RemoteInputPolicy

## Trạng thái tích hợp 0.1.14

`main.cpp` sở hữu `RemoteInputBackend` sống cùng tiến trình. Backend chứa
`PolicyEngine`, nạp cấu hình một lần khi khởi động và cung cấp các API sau cho
tray UI của parent:

- `Reload(WindowsRegistry())`: nạp lại cấu hình; lỗi đọc/parse fallback về cấu
  hình rỗng để không giữ bypass cũ.
- `ToggleManualOverrideForCurrentForeground(...)`: bật/tắt override theo
  process name hoặc đường dẫn chính xác của foreground hiện tại.
- `QueryStatus()`: trả classification, bypass hiện tại và override đang áp dụng.
- `Gate(...)`: so sánh HWND cache, đọc thuộc tính của cửa sổ foreground và quyết định route trên keyboard hook.

`EVENT_SYSTEM_FOREGROUND` chỉ đánh thức message thread; `CaptureForeground`
được gọi ở startup, khi nhận sự kiện và từ timer khi HWND foreground khác cache.
Không có truy vấn process/UIA trong `WH_KEYBOARD_LL`.

## Phạm vi

Module chỉ quyết định một phím nên được UniVNI ghép hay đi qua nguyên bản. Module không gõ phím, không kết nối remote, không quét toàn bộ process, không dùng UIA/network và không sửa `main.cpp`, engine hay UI.

Tệp cần tích hợp sau khi được review:

- `RemoteInputPolicy.h`
- `RemoteInputPolicy.cpp`

Test và CMake là candidate độc lập. Phần UI/tray do parent sở hữu.

## Luồng foreground

1. Tạo một `PolicyEngine` sống cùng vòng đời ứng dụng và nạp `PolicyConfig` bằng `LoadPolicyConfig(WindowsRegistry(), config)` khi khởi động.
2. Gọi `CaptureForeground(GetForegroundWindow())` khi khởi động, từ hook `EVENT_SYSTEM_FOREGROUND` và từ timer dự phòng hiện có. Không gọi hàm này trong `WH_KEYBOARD_LL`.
3. Truyền `capture.identity` vào `ObserveForeground`. Nếu `reset_composition == true`, gọi `driver->resetContext()`. Giữ `current_identity().window` làm target đã cache.
4. Trong `onKey`, nếu `GetForegroundWindow()` khác target cache, trả phím cho engine theo hướng bảo thủ và đánh dấu cần refresh foreground ở message/timer thread. Không mở process, enumerate process hoặc UIA trên hook thread.

Mẫu tích hợp tối thiểu trên UI/message thread:

```cpp
static univni::remoteinput::PolicyEngine remotePolicy;
static univni::remoteinput::PolicyConfig remoteConfig;
static HWND remoteTarget = nullptr;

static void RefreshRemoteTarget() {
    const auto capture =
        univni::remoteinput::CaptureForeground(GetForegroundWindow());
    const auto decision = remotePolicy.ObserveForeground(capture.identity);
    remoteTarget = capture.identity.window;
    if (decision.reset_composition) {
        driver->resetContext();
    }
}
```

Nạp cấu hình một lần khi app sẵn sàng:

```cpp
const auto loaded = univni::remoteinput::LoadPolicyConfig(
    univni::remoteinput::WindowsRegistry(), remoteConfig);
if (loaded.ok()) {
    remotePolicy.Reconfigure(remoteConfig);
}
```

## Cổng phím trong onKey

Đặt đoạn dưới sau kiểm tra `HC_ACTION`/keydown và sau tag injection riêng của UniVNI. Áp dụng trước khi đưa phím vào `driver->press`.

```cpp
const HWND foreground = GetForegroundWindow();
if (remoteTarget && foreground != remoteTarget) {
    // Cache chưa được cập nhật. Không đoán raw/bypass trên hook thread.
    driver->resetContext();
    return CallNextHookEx(keyboard, n, wp, lp);
}

const auto input = remotePolicy.Gate(univni::remoteinput::KeyEvent{
    event.vkCode, event.scanCode, event.flags, event.dwExtraInfo});

if (input.reset_composition) {
    driver->resetContext();
}
if (input.route == univni::remoteinput::InputRoute::PassRaw ||
    input.route == univni::remoteinput::InputRoute::PassUnicode) {
    return CallNextHookEx(keyboard, n, wp, lp);
}

// Tiếp tục luồng UniVNI hiện có.
```

Các quy tắc bắt buộc:

- Không bỏ qua toàn bộ sự kiện chỉ vì `LLKHF_INJECTED` có bật.
- `VK_PACKET` (Unicode đã dựng sẵn) phải đi qua và reset context, không đưa vào engine.
- Khi target là viewer hợp lệ/override bật, physical key đi raw; viewer nhận phím gốc và IME ở máy đích ghép.
- Khi target là app thường hoặc host/service nhận remote, UniVNI ghép như hiện tại.
- `PassRaw` và `PassUnicode` không thay đổi engine compositor.
- Reset khi vào/ra viewer và khi metadata target đổi, kể cả cùng HWND/PID.

## API cấu hình thủ công

Backend trừu tượng cho phép test bằng `FakeRegistry`; test không mở hoặc ghi HKCU thật. Adapter production dùng:

- Key: `HKCU\Software\UniVNI\RemoteInputPolicy`
- Value: `ManualOverrides`
- Kiểu: `REG_MULTI_SZ`
- Token: `name:<exact-basename>=0|1` hoặc `path:<normalized-full-path>=0|1`

`1` bật "Nhường phím cho ứng dụng này"; `0` buộc UniVNI ghép, kể cả với rule auto có sẵn. Path thắng process-name nếu cả hai cùng khớp. So khớp không phân biệt hoa/thường sau khi chuẩn hóa.

UI đề xuất cho tray:

```cpp
const auto key_scope = univni::remoteinput::ManualKeyScope::ProcessName;
univni::remoteinput::PolicyConfig updated = remoteConfig;
const auto status = univni::remoteinput::SetManualOverride(
    univni::remoteinput::WindowsRegistry(), current_identity, key_scope,
    give_keys_to_this_app, updated);
if (status.ok()) {
    remoteConfig = std::move(updated);
    const auto decision = remotePolicy.Reconfigure(remoteConfig);
    if (decision.reset_composition) {
        driver->resetContext();
    }
}
```

Dùng process-name cho lựa chọn đơn giản. Cung cấp tùy chọn path nếu hai ứng dụng trùng basename. Không đọc registry trong `onKey`.

## Rule auto và coverage

Các tín hiệu tự động đã tích hợp:

- `mstsc.exe` + window class chính xác `TscShellContainerClass`.
- `UniPC.RemoteKeyboardActive` trên HWND foreground. Launcher UniPC bật thuộc tính khi phiên cho phép bàn phím và vùng hình đang nhận focus, gỡ khi chuyển sang điều khiển cục bộ hoặc rời phiên. UniVi kiểm tra trên từng phím và reset ghép khi tín hiệu đổi dù HWND giữ nguyên. Override thủ công tiếp tục được ưu tiên.

Các cửa sổ khác của cùng process, ví dụ hộp thoại `#32770`, chỉ là client hint và không bypass. Các client khác mặc định compose và cần override thủ công:

- SkyPC: đã biết `skypc.exe`, chưa có window class phiên viewer đáng tin.
- Windows App / `msrdc.exe`, AnyDesk, RustDesk, TeamViewer: process có public evidence, chưa có discriminator cửa sổ phiên ổn định để auto-bypass an toàn.
- Chrome Remote Desktop: phiên nằm trong browser/tab; không có process/window-class riêng đáng tin để auto-bypass toàn máy.

`skypc-host.exe` luôn compose và override thủ công không thắng host-service guard.

## Điều không được suy rộng

- Không dùng `SM_REMOTESESSION` toàn cục: máy đang nhận RDP vẫn phải ghép bằng IME cục bộ.
- Không tắt host hoặc server toàn máy.
- Không coi mọi process có chữ "remote" là viewer.
- Không hứa mọi remote client được auto-detect. Generic support là override theo đúng foreground app.
- Không tuyên bố live coverage khi chưa thử với phiên remote thật. Candidate này chỉ có unit/pure harness và MSVC compile.
