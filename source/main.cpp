// UniVNI native Windows front end. GPL-3.0; engine attribution in NOTICE.md.
#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <ole2.h>
#include <memory>
#include <vector>
#include <cwchar>
#include <atomic>
#include <mutex>
#include "BoundaryKeys.h"
#include "Vni.h"
#include "RemoteInputBackend.h"
#include "StartupPolicy.h"
#include "FocusReadiness.h"
#include "UiaSupport.h"
namespace us=univni::startup;
static HWND tray;static HHOOK keyboard,mouse;static HWINEVENTHOOK focusHook,foregroundHook;
static std::unique_ptr<VikeyDriver> driver;static NOTIFYICONDATAW icon{};
static HICON iconV;static univni::readiness::FocusGate focusGate;
static univni::remoteinput::RemoteInputBackend remoteInputBackend;
static HWND contextFocus=nullptr,contextWindow=nullptr;
static std::atomic<bool> stopping{false};static HANDLE passwordWake,passwordThread;
static us::TrayRegistration trayRegistration;
static std::atomic<std::uint64_t> focusEventSequence{0};
static std::atomic<bool> focusMessageQueued{false};
static std::atomic<bool> remoteRefreshQueued{false};
static HWND lastExternalForeground=nullptr,menuTargetWindow=nullptr;
static std::uint64_t handledFocusSequence=0;
struct PasswordRequest{HWND foreground,focus;std::uint64_t generation;};
struct PasswordState{HWND foreground,focus;std::uint64_t generation;bool secret;};
static std::mutex passwordRequestMutex;static PasswordRequest passwordRequest{};
static const ULONG_PTR INJECT_TAG=0x554e49564e49ULL;
static const UINT TRAY_MSG=WM_APP+1,RESET_CONTEXT=WM_APP+4,REFRESH_REMOTE=WM_APP+10;
static UINT taskbarCreated;
enum{MENU_GUIDE=101,MENU_STARTUP,MENU_QUIT,MENU_REMOTE_OVERRIDE=104};
static const wchar_t* prefs=L"Software\\UniVNI";
univni::remoteinput::RemoteInputBackend& univni::remoteinput::AppRemoteInputBackend(){
 return remoteInputBackend;
}
static bool isSelfOrShellWindow(HWND h){
 if(!h)return true;
 wchar_t cls[64]{};GetClassNameW(h,cls,64);
 if(!_wcsicmp(cls,L"Shell_TrayWnd")||!_wcsicmp(cls,L"NotifyIconOverflowWindow")||
    !_wcsicmp(cls,L"UniVNITray")||!_wcsicmp(cls,L"#32770"))return true;
 DWORD pid=0;GetWindowThreadProcessId(h,&pid);
 return pid==GetCurrentProcessId();
}
static void rememberExternalForeground(HWND h){
 if(!isSelfOrShellWindow(h))lastExternalForeground=h;
}
static void reportFailure(const wchar_t* action,const us::Failure& failure){
 us::LogFailure(L"Univi",failure);std::wstring text=action;text+=L"\n\n";text+=us::DescribeFailure(failure);
 const std::wstring logPath=us::StartupLogPath();if(!logPath.empty()){text+=L"\n\nChi tiết kỹ thuật: ";text+=logPath;}
 MessageBoxW(nullptr,text.c_str(),L"Univi",MB_OK|MB_ICONERROR);
}
static bool isSystemDarkTheme(){
 DWORD val=1,size=sizeof(val);
 if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"SystemUsesLightTheme",RRF_RT_REG_DWORD,nullptr,&val,&size)==ERROR_SUCCESS)return val==0;
 return false;
}
static HICON makeIcon(){
 int id=isSystemDarkTheme()?102:101;
 HICON result=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(id),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR));
 if(!result&&id!=101)result=static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR));
 return result?result:CopyIcon(LoadIconW(nullptr,IDI_APPLICATION));
}
static void updateIcon(){icon.hIcon=iconV;wcscpy_s(icon.szTip,L"Univi — Bộ gõ Telex");Shell_NotifyIconW(NIM_MODIFY,&icon);}
static us::TrayRegistrationOutcome addTrayIcon(){
 SetLastError(ERROR_SUCCESS);BOOL added=Shell_NotifyIconW(NIM_ADD,&icon);DWORD code=added?ERROR_SUCCESS:GetLastError();
 if(!added&&code==ERROR_SUCCESS)code=ERROR_GEN_FAILURE;
 us::TrayRegistrationOutcome outcome=us::RecordTrayAttempt(trayRegistration,added!=FALSE,code);
 if(outcome==us::TrayRegistrationOutcome::Registered){updateIcon();return outcome;}
 us::Failure failure{us::Stage::TrayAdd,code};
 if(trayRegistration.attempts==1||outcome==us::TrayRegistrationOutcome::Exhausted)us::LogFailure(L"tray",failure);
 if(outcome==us::TrayRegistrationOutcome::Exhausted&&tray)PostMessageW(tray,WM_APP+9,0,0);
 return outcome;
}
static bool startupChecked(){
 us::Failure pathFailure;std::wstring path=us::CurrentExecutablePath(pathFailure);
 if(!pathFailure.ok()){us::LogFailure(L"startup-menu",pathFailure);return false;}
 us::State state=us::QueryStartupState(path,us::WindowsRegistry());
 if(!state.failure.ok()){us::LogFailure(L"startup-menu",state.failure);return false;}
 return state.enabled;
}
static void toggleStartup(){
 us::Failure pathFailure;std::wstring path=us::CurrentExecutablePath(pathFailure);
 if(!pathFailure.ok()){reportFailure(L"Không thể xác định đường dẫn Univi để đổi khởi động cùng Windows.",pathFailure);return;}
 us::State state=us::QueryStartupState(path,us::WindowsRegistry());
 if(!state.failure.ok()){reportFailure(L"Không thể đọc trạng thái khởi động cùng Windows.",state.failure);return;}
 const us::Failure result=us::SetStartupEnabled(!state.enabled,path,us::WindowsRegistry());
 if(!result.ok())reportFailure(L"Không thể thay đổi khởi động cùng Windows.",result);
}
static void guide(){MessageBoxW(nullptr,
 L"Univi 0.1.14\n\nTelex: s sắc · f huyền · r hỏi · x ngã · j nặng\nAa: â · Ee: ê · Oo: ô · Aw: ă · Ow: ơ · Uw: ư · Dd: đ\nZ: chỉ bỏ dấu thanh của từ đang ghép, giữ nguyên dạng nguyên âm, đ/Đ và chữ hoa. Nếu từ không có dấu thanh, z được nhập nguyên văn.\n\nVí dụ: tieengs vieetj → tiếng việt; tieengsz → tiêng; dduwowngfz → đương\naw → ă; dduwowngf → đường\n\nLặp phím vừa ghép dấu để hoàn tác và gõ nguyên văn phần còn lại của từ.\nVí dụ: dee → dê, deee → dee, deeepseek → deepseek. Sang từ mới, Telex tự ghép lại.\nChuột phải biểu tượng V để mở menu.\n\nKhi gõ trong cửa sổ điều khiển từ xa, Univi nhường phím để bộ gõ ở máy đích ghép dấu. Với ứng dụng chưa nhận diện, chuột phải biểu tượng V và chọn Nhường phím cho ứng dụng này.\n\nChỉ ghép khi đang có từ nền hợp lệ. s S f r x j w W đứng riêng\nhoặc sau từ không hợp lệ được nhập nguyên văn; phím số luôn nhập số.\nBackspace sửa được một phần hoặc cả từ đang ghép.\n\nKhông lưu nội dung gõ. Dựa trên engine OpenKey/Vikey (GPL-3.0).",
 L"Univi — Hướng dẫn Telex",MB_OK|MB_ICONINFORMATION);}
// Cross-process accessibility calls stay off the hook/message thread. UIA is
// configured with bounded official timeouts and fetches IsPassword in the same
// build-cache call that obtains the focused element.
static void logUiaFailure(HRESULT result,us::Stage stage){
 static HRESULT previous=S_OK;static us::Stage previousStage=us::Stage::None;
 if(SUCCEEDED(result)){previous=S_OK;return;}
 if(result!=previous||stage!=previousStage)us::LogFailure(L"uia",{stage,static_cast<DWORD>(result)});
 previous=result;previousStage=stage;
}
static bool passwordRequestStillCurrent(const PasswordRequest& request){
 if(stopping||request.foreground!=GetForegroundWindow())return false;
 GUITHREADINFO current{};current.cbSize=sizeof(current);
 GetGUIThreadInfo(GetWindowThreadProcessId(request.foreground,nullptr),&current);
 return current.hwndFocus==request.focus;
}
static DWORD WINAPI checkPasswords(void*){
 const HRESULT com=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
 if(FAILED(com)){logUiaFailure(com,us::Stage::PasswordFactory);return 0;}
 univni::uia::Client client;
 while(!stopping){
  if(!client.Ready()){const HRESULT setup=client.Initialize();logUiaFailure(setup,us::Stage::PasswordFactory);if(FAILED(setup)){if(WaitForSingleObject(passwordWake,200)==WAIT_FAILED)break;continue;}}
  PasswordRequest request;{std::lock_guard<std::mutex> lock(passwordRequestMutex);request=passwordRequest;}
  if(request.focus){
   bool secret=false;const HRESULT result=client.ProbeFocusedPassword(secret);logUiaFailure(result,us::Stage::PasswordQuery);
   if(SUCCEEDED(result)&&passwordRequestStillCurrent(request)){
    auto state=new PasswordState{request.foreground,request.focus,request.generation,secret};
    if(!PostMessageW(tray,WM_APP+8,0,reinterpret_cast<LPARAM>(state)))delete state;
   }
  }
  if(WaitForSingleObject(passwordWake,200)==WAIT_FAILED)break;
 }
 CoUninitialize();return 0;
}
static void pollFocus(bool logicalFocusEvent){
 GUITHREADINFO g{};g.cbSize=sizeof(g);HWND fg=GetForegroundWindow();rememberExternalForeground(fg);DWORD tid=GetWindowThreadProcessId(fg,nullptr);GetGUIThreadInfo(tid,&g);
 wchar_t cls[64]{};GetClassNameW(g.hwndFocus,cls,64);bool nativeEdit=!_wcsicmp(cls,L"Edit")||wcsstr(cls,L"RichEdit")||wcsstr(cls,L"RICHEDIT");bool nativePassword=nativeEdit&&(GetWindowLongPtrW(g.hwndFocus,GWL_STYLE)&ES_PASSWORD)!=0;const univni::readiness::FocusUpdate update=focusGate.Observe({fg,g.hwndFocus,nativeEdit,nativePassword},logicalFocusEvent);
 if(update.invalidated){driver->resetContext();contextWindow=fg;contextFocus=g.hwndFocus;{std::lock_guard<std::mutex> lock(passwordRequestMutex);passwordRequest=update.requestAccessibility?PasswordRequest{fg,g.hwndFocus,update.generation}:PasswordRequest{};}if(update.requestAccessibility&&passwordWake)SetEvent(passwordWake);}
}
static void processPendingLogicalFocus(){
 const std::uint64_t next=focusEventSequence.load(std::memory_order_acquire);
 if(next==handledFocusSequence)return;
 handledFocusSequence=next;
 pollFocus(true);
}
static bool sendEdit(const VKEdit& edit){
 std::vector<INPUT> inputs;inputs.reserve(size_t(edit.deleteCount)*2+edit.text.size()*2);
 auto add=[&](WORD vk,WORD scan,DWORD flags){INPUT in{};in.type=INPUT_KEYBOARD;in.ki.wVk=vk;in.ki.wScan=scan;in.ki.dwFlags=flags;in.ki.dwExtraInfo=INJECT_TAG;inputs.push_back(in);};
 for(int n=0;n<edit.deleteCount;n++){add(VK_BACK,0,0);add(VK_BACK,0,KEYEVENTF_KEYUP);}
 for(char16_t ch:edit.text){add(0,WORD(ch),KEYEVENTF_UNICODE);add(0,WORD(ch),KEYEVENTF_UNICODE|KEYEVENTF_KEYUP);}
 return inputs.empty()||SendInput(UINT(inputs.size()),inputs.data(),sizeof(INPUT))==inputs.size();
}
static bool down(int vk){return (GetAsyncKeyState(vk)&0x8000)!=0;}
// Printable punctuation and whitespace that end a composing word. The driver decides whether
// the word needs restoring; unchanged boundary keys still go to Windows for native layout behavior.
static char vniBoundaryChar(DWORD vk,bool shift){
 return univni::boundary::MapBoundaryKey(vk,shift).character;
}
static void logRemotePolicyFailure(const univni::remoteinput::ConfigResult& result){
 if(!result.ok())us::LogFailure(L"remote-policy",{us::Stage::RemotePolicy,result.code});
}
static void refreshRemotePolicy(bool force){
 HWND foreground=GetForegroundWindow();
 rememberExternalForeground(foreground);
 if(!force&&remoteInputBackend.target_matches(foreground))return;
 const auto decision=remoteInputBackend.RefreshForeground(foreground);
 if(decision.reset_composition)driver->resetContext();
}
static void requestRemoteRefresh(){
 if(tray&&!remoteRefreshQueued.exchange(true)&&!PostMessageW(tray,REFRESH_REMOTE,0,0))remoteRefreshQueued.store(false);
}
static LRESULT CALLBACK onKey(int n,WPARAM wp,LPARAM lp){
 if(n!=HC_ACTION||(wp!=WM_KEYDOWN&&wp!=WM_SYSKEYDOWN))return CallNextHookEx(keyboard,n,wp,lp);
 auto& event=*reinterpret_cast<KBDLLHOOKSTRUCT*>(lp);if(event.dwExtraInfo==INJECT_TAG)return CallNextHookEx(keyboard,n,wp,lp);
 if(event.vkCode==VK_SHIFT||event.vkCode==VK_LSHIFT||event.vkCode==VK_RSHIFT)return CallNextHookEx(keyboard,n,wp,lp);
 processPendingLogicalFocus();
 bool shift=down(VK_SHIFT),ctrl=down(VK_CONTROL),alt=down(VK_MENU),win=down(VK_LWIN)||down(VK_RWIN);
 if(ctrl||alt||win){driver->resetContext();return CallNextHookEx(keyboard,n,wp,lp);}
 HWND fg=GetForegroundWindow();
 const auto remote=remoteInputBackend.Gate(fg,{event.vkCode,event.scanCode,event.flags,event.dwExtraInfo});
 if(remote.needs_foreground_refresh){driver->resetContext();requestRemoteRefresh();return CallNextHookEx(keyboard,n,wp,lp);}
 if(remote.decision.reset_composition)driver->resetContext();
 if(remote.decision.route!=univni::remoteinput::InputRoute::Compose)return CallNextHookEx(keyboard,n,wp,lp);
 GUITHREADINFO g{};g.cbSize=sizeof(g);GetGUIThreadInfo(GetWindowThreadProcessId(fg,nullptr),&g);
 if(fg!=contextWindow||g.hwndFocus!=contextFocus)pollFocus(false);
 if(!focusGate.TextInputAllowed())return CallNextHookEx(keyboard,n,wp,lp);
 // Recheck native password style synchronously; UIA is queried off the hook.
 if(g.hwndFocus&&(GetWindowLongPtrW(g.hwndFocus,GWL_STYLE)&ES_PASSWORD)){wchar_t cls[32]{};GetClassNameW(g.hwndFocus,cls,32);if(!_wcsicmp(cls,L"Edit")||wcsstr(cls,L"RichEdit")||wcsstr(cls,L"RICHEDIT")){driver->resetContext();return CallNextHookEx(keyboard,n,wp,lp);}}
 char ascii=0;bool upper=false;DWORD vk=event.vkCode;
 if(vk>='A'&&vk<='Z'){ascii=char(vk+32);upper=shift!=((GetKeyState(VK_CAPITAL)&1)!=0);}
 else if(vk>='0'&&vk<='9'&&!shift)ascii=char(vk);
 else if(vk==VK_BACK&&!shift)ascii='\b';
 else if(vk==VK_SPACE&&!shift)ascii=' ';
 else if((ascii=vniBoundaryChar(vk,shift))!=0)upper=shift;
 else{driver->resetContext();return CallNextHookEx(keyboard,n,wp,lp);}
 VKEdit edit=driver->press(vniKey(ascii),upper);
 // The engine represents Enter as LF; Windows sends VK_RETURN/CR. Treat them
 // as the same unchanged boundary so the physical Enter key reaches the app.
 char16_t original=vk==VK_RETURN?u'\n':((ascii>='a'&&ascii<='z'&&upper)?char16_t(ascii-32):char16_t(ascii));
 // Tab and Enter keep their native keyboard action after a replacement; only the restored word is injected.
 if((vk==VK_TAB||vk==VK_RETURN)&&edit.deleteCount>0){
  if(!edit.text.empty())edit.text.pop_back();
  if(!sendEdit(edit)){driver->resetContext();PostMessageW(tray,WM_APP+7,0,0);}
  return CallNextHookEx(keyboard,n,wp,lp);
 }
 // An unchanged key (including plain Enter/Tab) must reach Windows even when
 // the engine returns no replacement edit. Otherwise the hook swallows it.
 if(edit.deleteCount==0&&edit.text.empty())return CallNextHookEx(keyboard,n,wp,lp);
 // Plain keystrokes retain Windows layout behavior, repeats and normal app events.
 if((ascii=='\b'&&edit.deleteCount==1&&edit.text.empty())||(ascii!='\b'&&edit.deleteCount==0&&edit.text.size()==1&&edit.text[0]==original))return CallNextHookEx(keyboard,n,wp,lp);
 if(!sendEdit(edit)){driver->resetContext();PostMessageW(tray,WM_APP+7,0,0);}
 return 1;
}
static LRESULT CALLBACK onMouse(int n,WPARAM wp,LPARAM lp){if(n==HC_ACTION&&(wp==WM_LBUTTONDOWN||wp==WM_RBUTTONDOWN))driver->resetContext();return CallNextHookEx(mouse,n,wp,lp);}
static void CALLBACK onForeground(HWINEVENTHOOK,DWORD,HWND,LONG,LONG,DWORD,DWORD){rememberExternalForeground(GetForegroundWindow());requestRemoteRefresh();}
static void CALLBACK onFocus(HWINEVENTHOOK,DWORD,HWND eventWindow,LONG idObject,LONG,DWORD,DWORD){
 HWND foreground=GetForegroundWindow();HWND eventRoot=eventWindow?GetAncestor(eventWindow,GA_ROOT):nullptr;
 if(!univni::readiness::IsRelevantFocusObject(idObject)||!univni::readiness::IsRelevantFocusWindow(eventWindow,foreground,eventRoot))return;
 focusEventSequence.fetch_add(1,std::memory_order_release);
 if(tray&&!focusMessageQueued.exchange(true)&&!PostMessageW(tray,RESET_CONTEXT,1,0))focusMessageQueued.store(false);
}
static void toggleRemoteOverride(){
 using namespace univni::remoteinput;
 auto& backend=AppRemoteInputBackend();
 HWND fg=menuTargetWindow;menuTargetWindow=nullptr;
 if(!fg)fg=GetForegroundWindow();
 if(!fg||isSelfOrShellWindow(fg)){
  MessageBoxW(nullptr,L"Hãy mở cửa sổ remote trước, rồi chuột phải biểu tượng V và chọn mục này.",L"Univi",MB_OK|MB_ICONINFORMATION);
  return;
 }
 const auto capture=CaptureForeground(fg);
 if(!capture.ok()){
  us::LogFailure(L"remote-policy",{us::Stage::RemotePolicy,capture.error});
  MessageBoxW(nullptr,L"Không đọc được ứng dụng đang dùng để đổi chế độ nhường phím.",L"Univi",MB_OK|MB_ICONERROR);
  return;
 }
 const auto current=backend.RefreshForeground(fg);
 if(current.classification==ForegroundClass::HostService){
  MessageBoxW(nullptr,L"Đây là tiến trình nhận điều khiển từ xa. Hãy chọn cửa sổ ứng dụng điều khiển máy khác.",L"Univi",MB_OK|MB_ICONINFORMATION);
  return;
 }
 const bool enable=!current.bypass;
 const ManualKeyScope scope=capture.identity.process_known?ManualKeyScope::ProcessName:ManualKeyScope::ExecutablePath;
 PolicyConfig updated;
 const ConfigResult result=SetManualOverride(WindowsRegistry(),capture.identity,scope,enable,updated);
 if(!result.ok()){
  us::LogFailure(L"remote-policy",{us::Stage::RemotePolicy,result.code});
  MessageBoxW(nullptr,L"Không lưu được lựa chọn nhường phím cho ứng dụng này.",L"Univi",MB_OK|MB_ICONERROR);
  return;
 }
 const ConfigResult reload=backend.Reload(WindowsRegistry());
 if(!reload.ok()){
  us::LogFailure(L"remote-policy",{us::Stage::RemotePolicy,reload.code});
  MessageBoxW(nullptr,L"Không nạp lại được lựa chọn nhường phím.",L"Univi",MB_OK|MB_ICONERROR);
  return;
 }
 if(backend.RefreshForeground(fg).reset_composition)driver->resetContext();
 std::wstring msg=enable?L"Đã nhường phím cho ":L"Đã trả phím về Univi cho ";
 msg+=capture.identity.process_name;
 msg+=enable?L".\n\nMáy đích cần có bộ gõ Telex đang bật.":L".\n\nUnivi sẽ ghép Telex tại máy này.";
 MessageBoxW(nullptr,msg.c_str(),L"Univi",MB_OK|MB_ICONINFORMATION);
}
static void menu(){HWND target=GetForegroundWindow();wchar_t cls[64]{};DWORD targetPid=0;if(target){GetClassNameW(target,cls,64);GetWindowThreadProcessId(target,&targetPid);}if(!target||targetPid==GetCurrentProcessId()||!_wcsicmp(cls,L"Shell_TrayWnd")||!_wcsicmp(cls,L"NotifyIconOverflowWindow"))target=lastExternalForeground;if(target&&!IsWindow(target))target=nullptr;menuTargetWindow=target;HMENU m=CreatePopupMenu();const auto remote=univni::remoteinput::AppRemoteInputBackend().QueryStatus();AppendMenuW(m,MF_STRING,MENU_GUIDE,L"Hướng dẫn Telex");AppendMenuW(m,MF_STRING|(startupChecked()?MF_CHECKED:0),MENU_STARTUP,L"Khởi động cùng Windows");AppendMenuW(m,MF_STRING|(remote.bypass?MF_CHECKED:0),MENU_REMOTE_OVERRIDE,L"Nhường phím cho ứng dụng này");AppendMenuW(m,MF_SEPARATOR,0,nullptr);AppendMenuW(m,MF_STRING,MENU_QUIT,L"Thoát Univi");POINT p;GetCursorPos(&p);SetForegroundWindow(tray);int id=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,tray,nullptr);DestroyMenu(m);PostMessageW(tray,WM_COMMAND,id,0);PostMessageW(tray,WM_NULL,0,0);}
static LRESULT CALLBACK windowProc(HWND h,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==taskbarCreated){us::ResetTrayRegistration(trayRegistration);addTrayIcon();return 0;}
 switch(msg){
 case WM_SETTINGCHANGE:{HICON n=makeIcon();if(n){HICON o=iconV;iconV=n;updateIcon();if(o)DestroyIcon(o);}return 0;}
 case TRAY_MSG:if(lp==WM_RBUTTONUP)menu();return 0;
 case RESET_CONTEXT:
  // The keyboard hook may already have started a new word after handling this focus event.
  if(wp){focusMessageQueued.store(false);processPendingLogicalFocus();}
  else driver->resetContext();
  return 0;
 case WM_TIMER:pollFocus(false);refreshRemotePolicy(false);if(trayRegistration.pending)addTrayIcon();return 0;
 case REFRESH_REMOTE:remoteRefreshQueued.store(false);refreshRemotePolicy(true);return 0;
 case WM_APP+3:guide();return 0;
 case WM_APP+7:driver->resetContext();MessageBoxW(nullptr,L"Không gửi được ký tự vào cửa sổ hiện tại. Univi sẽ thoát. Hãy mở lại Univi với cùng quyền với ứng dụng cần gõ.",L"Univi",MB_OK|MB_ICONINFORMATION);DestroyWindow(h);return 0;
 case WM_APP+8:{std::unique_ptr<PasswordState> state(reinterpret_cast<PasswordState*>(lp));if(focusGate.Apply(state->generation,state->foreground,state->focus,state->secret)&&state->secret)driver->resetContext();return 0;}
 case WM_APP+9:{const us::Failure failure{us::Stage::TrayAdd,trayRegistration.lastError};reportFailure(L"Không thể thêm biểu tượng Univi vào khay hệ thống. Univi sẽ thoát.",failure);DestroyWindow(h);return 0;}
 case WM_COMMAND:switch(LOWORD(wp)){case MENU_GUIDE:guide();break;case MENU_STARTUP:toggleStartup();break;case MENU_REMOTE_OVERRIDE:toggleRemoteOverride();break;case MENU_QUIT:DestroyWindow(h);break;}return 0;
 case WM_CLOSE:DestroyWindow(h);return 0;
 case WM_DESTROY:if(keyboard)UnhookWindowsHookEx(keyboard);if(mouse)UnhookWindowsHookEx(mouse);if(focusHook)UnhookWinEvent(focusHook);if(foregroundHook)UnhookWinEvent(foregroundHook);Shell_NotifyIconW(NIM_DELETE,&icon);PostQuitMessage(0);return 0;
 }return DefWindowProcW(h,msg,wp,lp);
}
static bool otherIme(){HANDLE snap=CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS,0);if(snap==INVALID_HANDLE_VALUE)return false;PROCESSENTRY32W p{};p.dwSize=sizeof(p);bool found=false;if(Process32FirstW(snap,&p))do{for(auto name:{L"Vikey.exe",L"UniKeyNT.exe",L"UniKey.exe",L"EVKey.exe",L"EVKey64.exe",L"OpenKey.exe"})if(!_wcsicmp(name,p.szExeFile))found=true;}while(Process32NextW(snap,&p));CloseHandle(snap);return found;}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int){
 const bool startupLaunch=us::HasStartupArgument(GetCommandLineW());SetLastError(ERROR_SUCCESS);
 HANDLE lock=CreateMutexW(nullptr,TRUE,L"Local\\UniVNIRunning");const DWORD lockError=GetLastError();const us::SingleInstanceAction instanceAction=us::ClassifySingleInstance(lock!=nullptr,lockError,startupLaunch);
 if(instanceAction==us::SingleInstanceAction::Failure){reportFailure(L"Không tạo được khóa phiên Univi.",{us::Stage::InstanceLock,lockError});return 1;}
 if(instanceAction==us::SingleInstanceAction::SilentDuplicate){CloseHandle(lock);return 0;}
 if(instanceAction==us::SingleInstanceAction::NotifyDuplicate){HWND existing=FindWindowW(L"UniVNITray",nullptr);if(existing){DWORD pid;GetWindowThreadProcessId(existing,&pid);AllowSetForegroundWindow(pid);PostMessageW(existing,WM_APP+3,0,0);}CloseHandle(lock);return 0;}
 if(otherIme()){MessageBoxW(nullptr,L"Một bộ gõ khác đang chạy. Hãy thoát Vikey/UniKey/EVKey/OpenKey ở khay hệ thống rồi mở Univi để tránh hai bộ gõ cùng xử lý phím.",L"Univi",MB_OK|MB_ICONINFORMATION);CloseHandle(lock);return 2;}
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 driver=std::make_unique<VikeyDriver>();vniInit(*driver);driver->setLanguage(1);
 logRemotePolicyFailure(remoteInputBackend.LoadInitial(univni::remoteinput::WindowsRegistry()));
 // Remove obsolete preferences; Telex is always active and there is no overlay.
 RegDeleteKeyValueW(HKEY_CURRENT_USER,prefs,L"Vietnamese");RegDeleteKeyValueW(HKEY_CURRENT_USER,prefs,L"OverlayEnabled");
 WNDCLASSW c{};c.lpfnWndProc=windowProc;c.hInstance=instance;c.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));c.lpszClassName=L"UniVNITray";
 SetLastError(ERROR_SUCCESS);if(!RegisterClassW(&c)){const DWORD code=GetLastError();reportFailure(L"Không khởi tạo được lớp cửa sổ Univi.",{us::Stage::RegisterWindowClass,code});ReleaseMutex(lock);CloseHandle(lock);return 1;}
 SetLastError(ERROR_SUCCESS);tray=CreateWindowExW(WS_EX_TOOLWINDOW,c.lpszClassName,L"UniVNI",0,0,0,0,0,nullptr,nullptr,instance,nullptr);
 if(!tray){const DWORD code=GetLastError();reportFailure(L"Không tạo được cửa sổ Univi.",{us::Stage::CreateWindow,code});ReleaseMutex(lock);CloseHandle(lock);return 1;}
 SetLastError(ERROR_SUCCESS);taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");if(!taskbarCreated){const DWORD code=GetLastError();us::LogFailure(L"startup",{us::Stage::TrayEvent,code==ERROR_SUCCESS?ERROR_GEN_FAILURE:code});}
 iconV=makeIcon();icon.cbSize=sizeof(icon);icon.hWnd=tray;icon.uID=1;icon.uFlags=NIF_ICON|NIF_MESSAGE|NIF_TIP;icon.uCallbackMessage=TRAY_MSG;icon.hIcon=iconV;wcscpy_s(icon.szTip,L"Univi");us::ResetTrayRegistration(trayRegistration);addTrayIcon();
 SetLastError(ERROR_SUCCESS);passwordWake=CreateEventW(nullptr,FALSE,FALSE,nullptr);bool ready=passwordWake!=nullptr;
 if(!ready){const DWORD code=GetLastError();reportFailure(L"Không tạo được sự kiện kiểm tra vùng mật khẩu.",{us::Stage::PasswordEvent,code});}
 if(ready){pollFocus(false);SetLastError(ERROR_SUCCESS);passwordThread=CreateThread(nullptr,0,checkPasswords,nullptr,0,nullptr);if(!passwordThread){const DWORD code=GetLastError();reportFailure(L"Không tạo được luồng kiểm tra vùng mật khẩu.",{us::Stage::PasswordThread,code});ready=false;}}
 if(ready){
  SetLastError(ERROR_SUCCESS);keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,onKey,instance,0);const DWORD keyboardCode=keyboard?ERROR_SUCCESS:GetLastError();
  SetLastError(ERROR_SUCCESS);mouse=SetWindowsHookExW(WH_MOUSE_LL,onMouse,instance,0);const DWORD mouseCode=mouse?ERROR_SUCCESS:GetLastError();
  SetLastError(ERROR_SUCCESS);focusHook=SetWinEventHook(EVENT_OBJECT_FOCUS,EVENT_OBJECT_FOCUS,nullptr,onFocus,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);const DWORD focusCode=focusHook?ERROR_SUCCESS:GetLastError();
   SetLastError(ERROR_SUCCESS);foregroundHook=SetWinEventHook(EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_FOREGROUND,nullptr,onForeground,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);const DWORD foregroundCode=foregroundHook?ERROR_SUCCESS:GetLastError();
  if(!keyboard){us::LogFailure(L"startup",{us::Stage::KeyboardHook,keyboardCode});MessageBoxW(nullptr,L"Không khởi tạo được bộ gõ.",L"Univi",MB_OK|MB_ICONERROR);ready=false;}
  else{
   if(!mouse)us::LogFailure(L"startup",{us::Stage::MouseHook,mouseCode});
   if(!focusHook)us::LogFailure(L"startup",{us::Stage::FocusHook,focusCode});
    if(!foregroundHook)us::LogFailure(L"startup",{us::Stage::RemotePolicy,foregroundCode});
    refreshRemotePolicy(true);
   SetLastError(ERROR_SUCCESS);if(!SetTimer(tray,1,us::kTimerIntervalMs,nullptr)){const DWORD code=GetLastError();reportFailure(L"Không tạo được bộ hẹn giờ Univi.",{us::Stage::Timer,code});ready=false;}
  }
 }
 if(!ready)DestroyWindow(tray);
 if(ready){MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){TranslateMessage(&msg);DispatchMessageW(&msg);}}
 stopping=true;if(passwordWake){SetEvent(passwordWake);if(passwordThread){WaitForSingleObject(passwordThread,500);CloseHandle(passwordThread);}CloseHandle(passwordWake);}if(iconV)DestroyIcon(iconV);ReleaseMutex(lock);CloseHandle(lock);return ready?0:1;
}









