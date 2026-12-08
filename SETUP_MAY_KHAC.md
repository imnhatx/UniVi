# Build UniVi trên Windows

Clone repo vào thư mục làm việc hoặc chạy `git pull --ff-only` trong checkout đã có. Build và kiểm thử cục bộ không cần API key hay biến môi trường chứa thông tin đăng nhập.

Với MinGW-w64 x64 có C++17 và Windows headers, thêm thư mục `bin` của toolchain vào `PATH` hoặc đặt `MINGW_BIN` rồi chạy từ gốc repo.

```powershell
.\scripts\build-all-mingw.cmd
.\scripts\run-tests.cmd
.\scripts\validate-source.ps1
```

Với Visual Studio C++ Build Tools, Windows SDK và CMake, dùng quy trình trong [README mã nguồn](source/README.md). Nếu dùng `scripts\build-release.cmd` hoặc `scripts\build-tests.cmd` trực tiếp, mở x64 Native Tools Command Prompt trước.

Dùng Inno Setup 6 để đóng gói từ `source\UniVNI.iss` sau khi build. Tệp chạy, log kiểm thử và bộ cài nằm ngoài Git.
