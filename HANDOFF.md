# UniVi 0.1.14

## Gõ lại dấu sau Backspace ngày 2026-12-08

- Khi lặp phím Telex khiến UniVi giữ nguyên chữ, xóa một chữ trong từ bằng Backspace sẽ cho phép ghép dấu trở lại. Ví dụ `chaoff` hiện `chaof`, xóa chữ `f` rồi gõ lại `f` sẽ được `chào`. Nếu đã gõ dấu cách hoặc dấu câu, xóa qua dấu đó rồi xóa chữ cần sửa.
- Build Windows thành công, cả 7 bộ kiểm đạt, gồm 312/312 ca ghép dấu và 53 kiểm tra mã nguồn. Bản cài đạt 39/39 ca gõ qua hook Windows, bao gồm trường hợp gõ lố và xóa sau dấu cách hoặc dấu câu. Các ca kiểm thử trong phiên UniPC Remote thật vẫn chờ môi trường tương ứng.
- Bản mới đang chạy từ `%LOCALAPPDATA%\Programs\UniVNI\UniVNI.exe`, SHA-256 `754C2297F4B2EB6FDFB0FAB49CC7D98BB72B568987C3D9B685FC386FE0D85177`. Bản trước được lưu cùng checkpoint của đợt sửa để hoàn tác. Mốc này đồng bộ mã nguồn lên nhánh `main` của [UniVi](https://github.com/imnhatx/UniVi). Bộ cài cho bản sửa này chưa được đóng gói.

## Bản mã nguồn công khai ngày 2026-12-08

- [UniVi](https://github.com/imnhatx/UniVi) công khai bản mã nguồn đã kiểm tra, kèm các tài liệu dành cho người dùng và người build ứng dụng. Lịch sử làm việc ban đầu được lưu trong kho riêng tư.
- Mã ứng dụng giữ nguyên theo mốc kiểm thử bên dưới. Đợt này cập nhật nội dung giới thiệu và cách lưu lịch sử Git.

## Giới thiệu UniVi ngày 2026-12-08

- [README](README.md) giới thiệu cách gõ tiếng Việt cùng tiếng Anh, phím `z`, quyền riêng tư và các tùy chọn thường dùng. Quy trình build nằm trong [hướng dẫn cho máy Windows khác](SETUP_MAY_KHAC.md).
- Đợt này cập nhật tài liệu và phần About trên GitHub. Giữ mốc kiểm thử và cài đặt ở bên dưới.

## Mốc đồng bộ GitHub ngày 2026-12-08

- Repo [UniVi](https://github.com/imnhatx/UniVi), nhánh `main`. Mã nguồn và công cụ build nằm trong repo. Xem [hướng dẫn build trên máy khác](SETUP_MAY_KHAC.md).
- Đã build MinGW từ bản trích của tệp chuẩn bị commit. Cả 7 bộ kiểm đạt, gồm 307/307 ca engine và 53 kiểm tra mã nguồn. GCC báo cảnh báo hiện có về `std::wstring_convert`.
- Tệp chạy và log cục bộ được bỏ qua khi đồng bộ. Bản UniVi đang cài đã xác nhận chạy. Còn chờ thử với bản UniPC tương ứng trong phiên Remote thật.

## Cài bản hiện tại và dọn bản thử ngày 2026-12-08

- Đã cập nhật `%LOCALAPPDATA%\Programs\UniVNI\UniVNI.exe` lên bản nhường phím theo focus UniPC, SHA-256 `4F93F0D62ECB058A323E79E24110860CF27438452E5833900E97377A5D84B1FA`. Đã thoát bản chạy từ `build/Release` và xác minh chỉ một tiến trình chạy từ thư mục cài đặt, có cửa sổ tray và giữ đường dẫn khởi động cùng Windows.
- Đã xóa 20 tệp build thử UniVi với tổng 61.774.341 byte. Mã nguồn, log kiểm thử và bản sao tệp cài trước khi cập nhật được giữ để hoàn tác. Bản UniPC thử cách ly đang chờ kiểm trong phiên Remote thật.

## Nhường phím theo focus UniPC Remote ngày 2026-12-08

- UniVi đọc `UniPC.RemoteKeyboardActive` ngay trước khi ghép Telex. Tín hiệu chỉ áp dụng cho HWND foreground. Khi tín hiệu đổi, bộ đệm ghép được xóa dù vẫn ở cùng cửa sổ. Giữ ưu tiên của cấu hình thủ công và bộ lọc `VK_PACKET`.
- Hai bản Windows build thành công. Ca Win32 trên cửa sổ thật kiểm tra bật/tắt thuộc tính trên cùng HWND, chuyển giữa hai cửa sổ và cấu hình thủ công. Mốc engine đạt 307/307. Launcher đạt 10/10 kiểm thử JavaScript và 9/9 ca focus trong Edge với phiên mô phỏng.
- Bản thử UniVi đã được cài và dọn theo mốc trên. Chưa đóng gói hoặc thử với phiên Remote thật.

## Bản sửa Telex ngày 2026-12-08

- `dee` → `dê`, `deee` → `dee`, `deeepseek` → `deepseek`. Hoàn tác dấu giữ phần còn lại của từ nguyên văn, kể cả khi Backspace quay lại từ đó. Sang từ mới, Telex ghép lại. Giữ cách gõ `thooongf` → `thoòng`.
- `z` chỉ bỏ dấu thanh, giữ nguyên dạng nguyên âm, `đ/Đ` và chữ hoa. Ví dụ `tiếng` → `tiêng`, `đường` → `đương`. Đã sửa việc gửi thiếu phần chữ cần thay khi đổi dấu, mất ghép dấu sau `>` và dấu chấm ở đầu câu hoặc sau từ đã hoàn tác, và việc một thông báo chuyển ô nhập đã xử lý có thể xóa trạng thái ghép lần nữa.
- Build MinGW và 53 kiểm tra mã nguồn đạt. Cả 7 bộ kiểm đạt, gồm 307/307 ca engine. Các ca `z` đều đạt qua hook Windows ở cả hai lượt. Mỗi lượt đạt 35/36 toàn bộ vì ca `tones` nhận thêm ký tự ngoài chuỗi thử. Nhật ký lượt cuối ở `evidence/live-z-tone.txt`.
- Bản sửa `z` ở `build/Release/z-tone/UniVNI.exe`, SHA-256 `28432D018FE516D5A53A46952E97350DA55F1DE68E0C3061455162EF30007A8E`. Sau khi thử đã khôi phục bản trước ở `build/Release/UniVNI.exe`, là bản người dùng đang chạy khi bắt đầu sửa `z`.
- Bản sửa `z` chưa đóng gói hoặc cài vào thư mục ứng dụng. Khi phát hành theo yêu cầu, chạy lại toàn bộ kiểm tra hook Windows trong phiên thử riêng.

## Bản 0.1.14 gốc

- Đã giải nén 65 tệp từ gói nguồn 0.1.14 đã đối chiếu SHA-256. Mã C++ ở `source/`, lệnh build ở `scripts/` và phiên bản bộ cài ở `source/UniVNI.iss`.
- Đã lưu riêng bản sao thư mục ứng dụng và bộ cài 0.1.14, rồi đối chiếu SHA-256 từng tệp ứng dụng và ba tệp phát hành.
- Lượt này chỉ kiểm tra và sao chép bản cài gốc, chưa build lại hoặc thử gõ.
