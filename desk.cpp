#define UNICODE
#define _UNICODE
#include <stddef.h>
#include <windows.h>
#include <commdlg.h>
#include <psapi.h>
#include <bluetoothapis.h>
extern "C" {
#include <hidsdi.h>
}
#include <shellapi.h>
#include <setupapi.h>
#include <bcrypt.h>
#include <stdio.h>
#include <time.h>
#include <wchar.h>
#include <assert.h>
#include <initguid.h>
#include <devpkey.h>
using W=wchar_t;
const W* names[]={L"外设电量",L"个人备注",L"日历"};
W dir[MAX_PATH],ini[MAX_PATH],screen[64],path[MAX_PATH];
HWND root,pan[3],host,box,input,opts[4],editor;
int locks,year,month,day,pos[]={2,5,0},mode,editing=-1,rows;

struct Monitor{RECT area;W id[64];UINT dpi;} mon[16],active;
int count;
NOTIFYICONDATA tray;
const COLORREF ink=RGB(81,56,42),mint=RGB(66,102,76),base=RGB(255,250,239),edge=RGB(211,169,129),gold=RGB(229,148,84);

struct Device{W name[100];int pct,kind;GUID container;bool online;bool receiverOnly;};
struct List{Device d[16];int n;};
List devices;
bool probeRunning,testing;
int readInt(const W*k,int def){return GetPrivateProfileInt(L"desk",k,def,ini);}
void save(const W*k,int v){W s[20];swprintf(s,20,L"%d",v);WritePrivateProfileString(L"desk",k,s,ini);}
void init(){
 GetModuleFileName(0,dir,MAX_PATH);*wcsrchr(dir,'\\')=0;
 if(testing)wcscat(dir,L"\\check");else wcscat(dir,L"\\data");
 CreateDirectory(dir,0);swprintf(ini,MAX_PATH,L"%ls\\settings.ini",dir);
 HANDLE cfg=CreateFile(ini,GENERIC_WRITE,0,0,CREATE_NEW,0,0);
 if(cfg!=INVALID_HANDLE_VALUE){DWORD written;W bom=0xfeff;WriteFile(cfg,&bom,2,&written,0);CloseHandle(cfg);}
 locks=readInt(L"locked",0)&7;
 for(int i=0;i<3;i++)pos[i]=readInt(names[i],pos[i])%9;
 GetPrivateProfileString(L"desk",L"monitor",L"",screen,64,ini);
 SYSTEMTIME t;GetLocalTime(&t);year=t.wYear;month=t.wMonth;day=t.wDay;
}
bool password(W*s,bool create){
 BYTE rec[48]={},hash[32]; BCRYPT_ALG_HANDLE alg;
 if(create){if(BCryptGenRandom(0,rec,16,BCRYPT_USE_SYSTEM_PREFERRED_RNG))return false;}
 else if(!GetPrivateProfileStruct(L"desk",L"verify",rec,48,ini))return false;
 if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,0,BCRYPT_ALG_HANDLE_HMAC_FLAG))return false;
 auto status=BCryptDeriveKeyPBKDF2(alg,(BYTE*)s,wcslen(s)*2,rec,16,600000,hash,32,0);
 BCryptCloseAlgorithmProvider(alg,0);if(status)return false;
 if(create){memcpy(rec+16,hash,32);return WritePrivateProfileStruct(L"desk",L"verify",rec,48,ini);}
 unsigned diff=0;for(int i=0;i<32;i++)diff|=hash[i]^rec[i+16];return !diff;
}
int first(){tm t={};t.tm_year=year-1900;t.tm_mon=month-1;t.tm_mday=1;t.tm_hour=12;t.tm_isdst=-1;mktime(&t);return (t.tm_wday+6)%7;}
int days(){int n[]={31,28,31,30,31,30,31,31,30,31,30,31};return n[month-1]+(month==2&&year%4==0&&(year%100!=0||year%400==0));}
void fileName(int n,W*p){if(n)swprintf(p,MAX_PATH,L"%ls\\%04d-%02d-%02d.txt",dir,year,month,n);else swprintf(p,MAX_PATH,L"%ls\\note.txt",dir);}
W note[16385];
void loadNote(const W*p){
 note[0]=0;HANDLE f=CreateFile(p,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,0,0);
 if(f==INVALID_HANDLE_VALUE)return;
 char *buf=(char*)malloc(65537);DWORD n=0;ReadFile(f,buf,65536,&n,0);CloseHandle(f);
 note[MultiByteToWideChar(CP_UTF8,0,buf,n,note,16384)]=0;free(buf);
}
bool storeNote(){
 W tmp[MAX_PATH];swprintf(tmp,MAX_PATH,L"%ls.tmp",path);
 HANDLE f=CreateFile(tmp,GENERIC_WRITE,0,0,CREATE_ALWAYS,0,0);if(f==INVALID_HANDLE_VALUE)return false;
 char *buf=(char*)malloc(65537);DWORD n=WideCharToMultiByte(CP_UTF8,0,note,wcslen(note),buf,65536,0,0),w;
 bool ok=WriteFile(f,buf,n,&w,0)&&w==n;CloseHandle(f);free(buf);
 return ok&&MoveFileEx(tmp,path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}

const DEVPROPKEY battery={{0x104ea319,0x6ee2,0x4701,{0xbd,0x47,0x8d,0xdb,0xf4,0x25,0xbb,0xe5}},2};
const DEVPROPKEY connected={{0x78c34fc8,0x104a,0x4aca,{0x9e,0xa4,0x52,0x4d,0x52,0x99,0x6e,0x57}},55};
// A8A5:2255 is shared by several models. E7 can reply with a constant
// 100 even when not charging. Keep this field separate from a verified level.
int reportedE7(const BYTE *res){
 return res[0]==0xf0&&res[1]==0x30&&res[8]>0&&res[8]<=100?res[8]:-1;
}
bool transfer(HANDLE h,BYTE*buf,bool send,int size){
 OVERLAPPED o={};o.hEvent=CreateEvent(0,TRUE,FALSE,0);if(!o.hEvent)return false;
 DWORD n=0;BOOL ok=send?WriteFile(h,buf,size,&n,&o):ReadFile(h,buf,size,&n,&o);
 if(!ok&&GetLastError()==ERROR_IO_PENDING){
   if(WaitForSingleObject(o.hEvent,400)!=WAIT_OBJECT_0)CancelIoEx(h,&o);
   ok=GetOverlappedResult(h,&o,&n,TRUE);
 }
 CloseHandle(o.hEvent);return ok&&n>=10;
}
int receiver(){
 GUID g;HidD_GetHidGuid(&g);int pct=-1;
 auto set=SetupDiGetClassDevs(&g,0,0,DIGCF_DEVICEINTERFACE|DIGCF_PRESENT);
 SP_DEVICE_INTERFACE_DATA it={sizeof(it)};
 for(int i=0;SetupDiEnumDeviceInterfaces(set,0,&g,i,&it);i++){
  alignas(8) BYTE mem[2048]={};auto det=(SP_DEVICE_INTERFACE_DETAIL_DATA*)mem;det->cbSize=sizeof(*det);
  if(!SetupDiGetDeviceInterfaceDetail(set,&it,det,sizeof(mem),0,0)||!wcsstr(det->DevicePath,L"vid_a8a5&pid_2255"))continue;
  HANDLE h=CreateFile(det->DevicePath,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,0,OPEN_EXISTING,FILE_FLAG_OVERLAPPED,0);
  if(h==INVALID_HANDLE_VALUE)continue;
  PHIDP_PREPARSED_DATA pp;HIDP_CAPS cap={};
  if(HidD_GetPreparsedData(h,&pp)){HidP_GetCaps(pp,&cap);
   if(testing&&cap.UsagePage==0xff01){HIDP_VALUE_CAPS vc[20]={};USHORT n=20;
    HidP_GetValueCaps(HidP_Output,vc,&n,pp);wprintf(L"HID output ID %x count %d\n",vc[0].ReportID,n);}
   HidD_FreePreparsedData(pp);}
  if(testing)wprintf(L"HID %x:%x %u/%u\n",cap.UsagePage,cap.Usage,cap.InputReportByteLength,cap.OutputReportByteLength);
  int len=cap.OutputReportByteLength;
  W product[128]={};
  if(cap.UsagePage==0xff01&&cap.Usage==16&&cap.InputReportByteLength==len&&len==64&&
     HidD_GetProductString(h,product,sizeof(product))&&!lstrcmpi(product,L"EWEADN E7")){
   BYTE req[64]={0xf0,0x30,1},res[64]={};
   if(transfer(h,req,true,len))for(int j=0;j<4&&transfer(h,res,false,len);j++){
    if(testing){for(int k=0;k<len;k++)wprintf(L"%02x ",res[k]);wprintf(L"\n");}
    pct=reportedE7(res);if(pct>=0)break;
   }
  }
  CloseHandle(h);if(pct>=0)break;
 }
 SetupDiDestroyDeviceInfoList(set);return pct;
}
List scan(){
 BLUETOOTH_DEVICE_SEARCH_PARAMS query={sizeof(query)};query.fReturnConnected=TRUE;
 BLUETOOTH_DEVICE_INFO info={sizeof(info)};ULONGLONG addrs[32];int num=0;
 query.fReturnRemembered=TRUE;
 auto find=BluetoothFindFirstDevice(&query,&info);
 if(testing&&find)wprintf(L"BT %ls online=%d\n",info.szName,info.fConnected);
 if(find){do{if(info.fConnected&&num<32)addrs[num++]=info.Address.ullLong;}while(BluetoothFindNextDevice(find,&info));BluetoothFindDeviceClose(find);}
 List l={};HDEVINFO h=SetupDiGetClassDevs(0,0,0,DIGCF_ALLCLASSES|DIGCF_PRESENT);
 SP_DEVINFO_DATA d={sizeof(d)};
 for(int i=0;SetupDiEnumDeviceInfo(h,i,&d);i++){
 W id[512]={},name[128]={};SetupDiGetDeviceInstanceId(h,&d,id,512,0);
 bool e7=wcsstr(id,L"USB\\VID_A8A5&PID_2255")!=0;
 bool bt=!wcsncmp(id,L"BTH",3);
 if(!e7&&!bt)continue;
 auto get=[&](DEVPROPKEY k,void*p,DWORD n){DEVPROPTYPE t;return SetupDiGetDeviceProperty(h,&d,&k,&t,(BYTE*)p,n,0,0);};
 GUID c={};if(!get(DEVPKEY_Device_ContainerId,&c,sizeof(c)))continue;
 if(!get(DEVPKEY_Device_FriendlyName,name,sizeof(name)))get(DEVPKEY_Device_BusReportedDeviceDesc,name,sizeof(name));
 DWORD level=0;bool valid=get(battery,&level,4)&&level<=100;
 BYTE on=0;bool known=get(connected,&on,1);
 bool main=wcsstr(id,L"BTHENUM\\DEV_")||wcsstr(id,L"BTHLE\\DEV_");
 if(testing)wprintf(L"%ls  pct=%d connected=%d\n",name,valid?(int)level:-1,known?(int)on:-1);
 if(!main&&!valid&&!e7)continue;
 int j=0;while(j<l.n&&memcmp(&c,&l.d[j].container,sizeof(c)))j++;
 if(j==16)continue;Device& a=l.d[j];if(j==l.n){l.n++;a.container=c;a.pct=-1;}
 if(e7&&lstrcmpi(name,L"EWEADN E7"))continue;
 if(e7)a.receiverOnly=true;
 if(e7||main||!a.name[0])lstrcpyn(a.name,e7?L"前行者 E7":name,100);
 if(valid)a.pct=level;
 if(main){W*addr=wcsstr(id,L"DEV_");if(addr)for(int z=0;z<num;z++)if(wcstoull(addr+4,0,16)==addrs[z])on=1;}
 if(e7||on)a.online=true;
 a.kind=e7||wcsstr(name,L"Mouse")?0:wcsstr(name,L"Keyboard")?1:2;
 }
 SetupDiDestroyDeviceInfoList(h);int k=0;
 for(int j=0;j<l.n;j++){auto&a=l.d[j];if(a.online&&*a.name&&(a.pct>=0||!a.kind||wcsstr(a.name,L"FreeBuds")))l.d[k++]=a;}
 l.n=k;for(int i=0;i<k;i++)if(l.d[i].receiverOnly)l.d[i].pct=receiver();return l;
}
DWORD WINAPI worker(void*){List*p=(List*)malloc(sizeof(List));*p=scan();if(!PostMessage(root,WM_APP+2,0,(LPARAM)p))free(p);return 0;}
void refresh(){if(testing||probeRunning||locks&1)return;HANDLE t=CreateThread(0,0,worker,0,0,0);if(t){probeRunning=true;CloseHandle(t);}}
int widths[]={320,320,518},heights[]={60,142,390};
BOOL CALLBACK locate(HWND h,LPARAM){if(FindWindowEx(h,0,L"SHELLDLL_DefView",0)){host=h;return FALSE;}return TRUE;}
BOOL CALLBACK monitors(HMONITOR m,HDC,LPRECT,LPARAM){
 MONITORINFOEX info={sizeof(info)};GetMonitorInfo(m,&info);Monitor a={info.rcWork,{},96};
 DISPLAY_DEVICE dd={sizeof(dd)};EnumDisplayDevices(info.szDevice,0,&dd,0);
 lstrcpyn(a.id,*dd.DeviceID?dd.DeviceID:info.szDevice,64);
 static auto dpi=(HRESULT(WINAPI*)(HMONITOR,int,UINT*,UINT*))GetProcAddress(LoadLibrary(L"shcore.dll"),"GetDpiForMonitor");
 UINT y;if(dpi)dpi(m,0,&a.dpi,&y);
 if(!*screen?(info.dwFlags&1):!wcscmp(a.id,screen))active=a;
 mon[count++]=a;return count<16;
}
#include "layout.h"
void fill(HDC dc,int x,int y,int w,int h,COLORREF c){RECT r={x,y,x+w,y+h};SetDCBrushColor(dc,c);FillRect(dc,&r,(HBRUSH)GetStockObject(DC_BRUSH));}
// Geometry follows the panel on both axes. Measure and draw text in device
// pixels instead, so a wide or tall panel cannot stretch the typeface.
void drawTextPixels(HDC dc,const W* s,RECT& r,UINT flags){
 if(GetMapMode(dc)==MM_TEXT){DrawText(dc,s,-1,&r,flags);return;}
 POINT p[]={{r.left,r.top},{r.right,r.bottom}};
 if(!LPtoDP(dc,p,2))return;
 int state=SaveDC(dc);
 if(!state)return;
 SetMapMode(dc,MM_TEXT);
 SetWindowOrgEx(dc,0,0,nullptr);SetViewportOrgEx(dc,0,0,nullptr);
 RECT pixels={p[0].x,p[0].y,p[1].x,p[1].y};
 DrawText(dc,s,-1,&pixels,flags);
 RestoreDC(dc,state);
 if(flags&DT_CALCRECT){
  POINT end={pixels.right,pixels.bottom};
  DPtoLP(dc,&end,1);r.right=end.x;r.bottom=end.y;
 }
}
void label(HDC dc,const W*s,int x,int y,int w,int h,COLORREF c=ink,UINT flags=DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS){
 SetTextColor(dc,c);RECT r={x,y,x+w,y+h};drawTextPixels(dc,s,r,flags|DT_NOPREFIX);
}
void sprite(HDC dc,int x,int y,const char*s,int size,COLORREF color){
 int u=0,v=0;for(;*s;s++){if(*s=='/'){v++;u=0;continue;}if(*s!='.')fill(dc,x+u*size,y+v*size,size,size,*s=='x'?base:*s=='p'?RGB(255,141,128):color);u++;}
}
#include "warm.h"
void lockTo(int v){
 Calendar::close();
 locks=v;save(L"locked",locks);layout();if(!(locks&1))refresh();
}
void finish(bool commit){
 if(!editor)return;
 if(commit){
 GetWindowText(editor,note,16385);
 if(!storeNote()){MessageBox(root,L"请检查数据目录的写入权限。",L"保存失败",MB_ICONERROR);return;}
 }
 HWND e=editor;editor=0;DestroyWindow(e);
 if(editorFont){DeleteObject(editorFont);editorFont=nullptr;}
 InvalidateRect(pan[editing],0,FALSE);editing=-1;
}
LRESULT CALLBACK editProc(HWND h,UINT msg,WPARAM w,LPARAM l){
 if(editing==1){
  if(msg==WM_KEYDOWN&&w=='K'&&(GetKeyState(VK_CONTROL)&0x8000)){
   Tasks::insert(h);return 0;
  }
  if(msg==WM_CHAR&&w==11)return 0;
  if(msg==WM_CHAR&&w==L'\r'&&!(GetKeyState(VK_SHIFT)&0x8000)&&Tasks::enter(h))return 0;
  if(msg==WM_LBUTTONDOWN&&Tasks::checkInEditor(h,l))return 0;
 }
 if(msg==WM_KEYDOWN&&w==VK_ESCAPE){finish(false);return 0;}
 if(msg==WM_KILLFOCUS){PostMessage(root,WM_APP+3,(WPARAM)h,0);}
 return CallWindowProc((WNDPROC)GetWindowLongPtr(h,GWLP_USERDATA),h,msg,w,l);
}
void edit(int i,int n,RECT r){
 finish(true);if(editor)return;
 fileName(n,path);loadNote(path);editing=i;
 editor=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"EDIT",note,WS_POPUP|WS_BORDER|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|(i==1?WS_CLIPCHILDREN:0),r.left,r.top,r.right-r.left,r.bottom-r.top,root,0,0,0);
 if(!editor){editing=-1;return;}
 editorFont=typeface(textLimit(active.dpi));
 SendMessage(editor,WM_SETFONT,(WPARAM)(editorFont?editorFont:uiFont),1);SendMessage(editor,EM_SETLIMITTEXT,16384,0);
 SetWindowLongPtr(editor,GWLP_USERDATA,SetWindowLongPtr(editor,GWLP_WNDPROC,(LONG_PTR)editProc));
 if(i==1)Tasks::addToolbar(editor);
 maskIcons(editor,r);ShowWindow(editor,SW_SHOW);SetForegroundWindow(editor);SetFocus(editor);SendMessage(editor,EM_SETSEL,-1,-1);
}
// Keep original client coordinates in DIPs. A tool window's caption and
// frame can be much taller than expected at high display scaling.
struct DialogItem {HWND handle;int x,y,w,h;};
DialogItem dialogItems[10];
int itemCount;
HFONT dialogFont;
HWND control(const W*cls,const W*s,int x,int y,int w,int h,int id,DWORD style=0){
 if(!wcscmp(cls,L"BUTTON"))style=BS_OWNERDRAW;
 HWND z=CreateWindow(cls,s,WS_CHILD|WS_VISIBLE|style,x,y,w,h,box,(HMENU)(INT_PTR)id,0,0);
 if(z&&itemCount<10)dialogItems[itemCount++]={z,x,y,w,h};
 SendMessage(z,WM_SETFONT,(WPARAM)uiFont,1);return z;
}
struct DialogSize {int dpi,width,height;};
DialogSize dialogSize(int kind,int dpi,int availableWidth,int availableHeight){
 int w=kind==4?344:360,h=kind==4?86:kind==3?244:134;
 int scale=bound(dpi,1,bound(availableWidth*96/w,1,32767));
 scale=bound(scale,1,bound(availableHeight*96/h,1,32767));
 return {scale,MulDiv(w,scale,96),MulDiv(h,scale,96)};
}
void fitDialog(HWND h,const RECT* suggested=nullptr){
 RECT outer,client;GetWindowRect(h,&outer);GetClientRect(h,&client);
 MONITORINFO monitor={sizeof(monitor)};
 GetMonitorInfo(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&monitor);
 RECT work=monitor.rcWork;
 int frameW=outer.right-outer.left-client.right,frameH=outer.bottom-outer.top-client.bottom;
 int aw=work.right-work.left,ah=work.bottom-work.top;
 auto size=dialogSize(mode,GetDpiForWindow(h),aw-frameW,ah-frameH);
 auto px=[&](int v){return MulDiv(v,size.dpi,96);};
 int width=size.width+frameW,height=size.height+frameH;
 int x=suggested?suggested->left:work.left+(aw-width)/2;
 int y=suggested?suggested->top:work.top+(mode==4?px(12):(ah-height)/2);
 SetWindowPos(h,nullptr,bound(x,work.left,work.right-width),bound(y,work.top,work.bottom-height),
              width,height,SWP_NOZORDER|SWP_NOACTIVATE);
 HFONT old=dialogFont;
 dialogFont=typeface(textLimit(size.dpi));
 for(int i=0;i<itemCount;i++){
  auto& c=dialogItems[i];
  SendMessage(c.handle,WM_SETFONT,(WPARAM)(dialogFont?dialogFont:uiFont),FALSE);
  MoveWindow(c.handle,px(c.x),px(c.y),px(c.w),px(c.h),FALSE);
 }
 if(old)DeleteObject(old);
 RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
void prompt(int type){
 if(box){SetForegroundWindow(box);return;}
 mode=type;
 W title[64];wcscpy(title,type==1?L"设置解锁密码":type==2?L"解锁全部窗口":L"猫猫桌面 · 设置");
 RECT r;SystemParametersInfo(SPI_GETWORKAREA,0,&r,0);
 box=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"PixelControl",title,WS_POPUP|WS_CAPTION|WS_SYSMENU,(r.left+r.right)/2-180,(r.top+r.bottom)/2-120,360,240,root,0,GetModuleHandle(0),0);
 if(!box)return;
 if(type!=3){
 control(L"STATIC",type==1?L"首次使用，请设置统一密码（至少 4 位）":L"输入密码，恢复所有已锁定窗口",16,15,335,22,0);
 input=control(L"EDIT",L"",16,42,330,26,8,ES_PASSWORD|ES_AUTOHSCROLL|WS_BORDER);
 SendMessage(input,EM_SETLIMITTEXT,128,0);
 }else{
 layout();
 const W* anchors[]={L"左上",L"中上",L"右上",L"左中",L"中心",L"右中",L"左下",L"中下",L"右下",L"默认布局"};
 for(int i=0;i<4;i++){
 int y=17+45*i;control(L"STATIC",i<3?names[i]:L"显示器",18,y+3,98,25,0);
 HWND c=opts[i]=control(L"COMBOBOX",L"",120,y,220,250,10+i,CBS_DROPDOWNLIST|WS_VSCROLL);
 int selected=i<3?anchorIndex(i):0;
 for(int j=0;j<(i==3?count+1:10);j++){
 W name[100]=L"跟随主屏";if(i==3&&j){auto&m=mon[j-1];swprintf(name,100,L"屏幕 %d    %ld × %ld",j,m.area.right-m.area.left,m.area.bottom-m.area.top);if(!wcscmp(screen,m.id))selected=j;}
 SendMessage(c,CB_ADDSTRING,0,(LPARAM)(i<3?anchors[j]:name));
 }SendMessage(c,CB_SETCURSEL,selected,0);
 }}
 if(type==3)control(L"BUTTON",L"进入编辑模式",16,197,150,30,42);
 control(L"BUTTON",type==3?L"保存布局":L"确定",234,type==3?197:86,110,30,1,BS_DEFPUSHBUTTON);
 fitDialog(box);
 ShowWindow(box,SW_SHOW);SetForegroundWindow(box);if(type!=3)SetFocus(input);
}
LRESULT CALLBACK controls(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_DPICHANGED&&h==box&&itemCount){
  RECT next=*(RECT*)l;
  SetWindowPos(h,nullptr,next.left,next.top,next.right-next.left,next.bottom-next.top,SWP_NOZORDER|SWP_NOACTIVATE);
  fitDialog(h,&next);return 0;
 }
 if(m==WM_CTLCOLORSTATIC||m==WM_CTLCOLOREDIT){SetTextColor((HDC)w,ink);SetBkColor((HDC)w,base);return (LRESULT)creamBrush;}
 if(m==WM_DRAWITEM){
 auto a=(DRAWITEMSTRUCT*)l;
 if(a->CtlType==ODT_BUTTON){
 HDC d=a->hDC;RECT r=a->rcItem;W s[64];GetWindowText(a->hwndItem,s,64);
 FillRect(d,&r,creamBrush);bool prime=a->CtlID==1;
 pill(d,0,0,r.right-1,r.bottom-1,9,(a->itemState&ODS_SELECTED)?edge:prime?terra:blush);
 auto old=SelectObject(d,dialogFont?dialogFont:uiFont);
 SetBkMode(d,TRANSPARENT);label(d,s,0,0,r.right,r.bottom,prime?paper:ink,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
 SelectObject(d,old);
 if(a->itemState&ODS_FOCUS){InflateRect(&r,-4,-4);DrawFocusRect(d,&r);}
 return TRUE;
 }}
 if(m==WM_COMMAND&&LOWORD(w)==42&&mode==3){
 if(!active.dpi){MessageBox(h,L"请先选择并保存可用的显示器。",L"编辑布局",0);return 0;}
 DestroyWindow(h);mode=4;arranging=true;memcpy(before,custom,sizeof custom);
 readIcons();layout();
 box=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"PixelControl",L"编辑布局",WS_POPUP|WS_CAPTION|WS_SYSMENU,
 active.area.left+(active.area.right-active.area.left-344)/2,active.area.top+12,344,120,root,0,GetModuleHandle(0),0);
 if(!box){cancelArrange();return 0;}
 control(L"STATIC",L"拖动窗口调整位置，拖动右下角调整大小",12,7,320,27,43,SS_CENTER|SS_CENTERIMAGE|SS_NOPREFIX);
 control(L"BUTTON",L"保存布局",12,42,100,32,1);
 control(L"BUTTON",L"取消",122,42,100,32,2);
 control(L"BUTTON",L"恢复预设",232,42,100,32,3);
 fitDialog(box);
 ShowWindow(box,SW_SHOW);SetForegroundWindow(box);return 0;
 }
 if(arranging&&mode==4){
 if(m==WM_CLOSE||(m==WM_COMMAND&&LOWORD(w)==2)){cancelArrange();DestroyWindow(h);return 0;}
 if(m==WM_COMMAND&&LOWORD(w)==3){endDrag();restorePreset();layout();return 0;}
 if(m==WM_COMMAND&&LOWORD(w)==1){
 endDrag();if(!persist()){MessageBox(h,L"布局保存失败，请检查目录权限。",L"猫猫桌面",0);return 0;}
 arranging=false;DestroyWindow(h);layout();return 0;
 }}
 if(m==WM_CLOSE&&mode==1){PostQuitMessage(0);return 0;}
 if(m==WM_DESTROY){box=input=0;itemCount=0;return 0;}
 if(m==WM_NCDESTROY&&dialogFont){DeleteObject(dialogFont);dialogFont=nullptr;}
 if(m==WM_COMMAND&&LOWORD(w)==1){
 if(mode==3){
 int next[3];for(int i=0;i<3;i++){
 next[i]=SendMessage(opts[i],CB_GETCURSEL,0,0);
 for(int j=0;j<i;j++)if(next[i]!=9&&next[i]==next[j]){MessageBox(h,L"请为每个组件选择不同的位置。",L"位置重叠",0);return 0;}}
 for(int i=0;i<3;i++){
  if(next[i]==9)custom[i]=usePreset;
  else if(next[i]>=0&&next[i]!=anchorIndex(i)){custom[i]={};save(names[i],pos[i]=next[i]);}
 }
 if(!persist()){MessageBox(h,L"布局保存失败，请检查目录权限。",L"猫猫桌面",0);return 0;}
 int ix=SendMessage(opts[3],CB_GETCURSEL,0,0);
 wcscpy(screen,ix>0&&ix<=count?mon[ix-1].id:L"");WritePrivateProfileString(L"desk",L"monitor",screen,ini);layout();
 }else{
 W s[129];GetWindowText(input,s,129);bool ok=*s&&(mode!=1||wcslen(s)>=4)&&password(s,mode==1);SecureZeroMemory(s,sizeof(s));
 if(!ok){MessageBox(h,mode==1?L"密码至少 4 位，请检查目录可写。":L"密码不正确",L"猫猫桌面",MB_ICONWARNING);SetFocus(input);return 0;}
 lockTo(0);
 }
 DestroyWindow(h);return 0;
 }
 return DefWindowProc(h,m,w,l);
}
LRESULT CALLBACK panel(HWND h,UINT m,WPARAM w,LPARAM l){
 int i=(int)GetWindowLongPtr(h,GWLP_USERDATA);
 if(m==WM_ERASEBKGND)return 1;
 if(m==WM_PAINT){paint(h,i);return 0;}
 if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
 if(m==WM_CONTEXTMENU)return 0;
 if(!arranging&&i==2&&m==WM_SETCURSOR){
  POINT p;GetCursorPos(&p);ScreenToClient(h,&p);RECT a;GetClientRect(h,&a);
  if(a.right&&a.bottom&&Calendar::navAt(PanelIcons(2,a.right,a.bottom),p)>=0){
   SetCursor(LoadCursor(0,IDC_HAND));return TRUE;
  }
 }
 if(arranging){
 POINT pt;GetCursorPos(&pt);RECT r;GetWindowRect(h,&r);
 bool grip=i<3&&pt.x>=r.right-28&&pt.y>=r.bottom-28;
 if(m==WM_SETCURSOR){SetCursor(LoadCursor(0,grip?IDC_SIZENWSE:IDC_SIZEALL));return TRUE;}
 if(m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK){
 initial=r;origin=pt;drag=i;sizing=grip;SetCapture(h);return 0;}
 if(drag==i&&m==WM_MOUSEMOVE){movePanel(i,pt);return 0;}
 if(drag==i&&(m==WM_LBUTTONUP||m==WM_CAPTURECHANGED)){endDrag();return 0;}
 if(m>=WM_MOUSEFIRST&&m<=WM_MOUSELAST)return 0;
 }
 if(m==WM_RBUTTONUP&&i==2&&!(locks&4)){
  finish(true);if(editor||box)return 0;
  RECT a;GetClientRect(h,&a);if(!a.right||!a.bottom)return 0;
  POINT p={(short)LOWORD(l),(short)HIWORD(l)};
  int n=Calendar::dateAt(p.x*518/a.right,p.y*390/a.bottom);
  ClientToScreen(h,&p);Calendar::open(n,p);return 0;
 }
 if(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN||m==WM_LBUTTONDBLCLK||m==WM_RBUTTONDBLCLK){
 Calendar::close();
 finish(true);if(editor||box)return 0;
 bool right=m==WM_RBUTTONDOWN||m==WM_RBUTTONDBLCLK;
 if(right)return 0;
 RECT r;GetWindowRect(h,&r);int rw=r.right-r.left,rh=r.bottom-r.top;
 if(!rw||!rh)return 0;
 PanelIcons icons(i,rw,rh);
 POINT point={(short)LOWORD(l),(short)HIWORD(l)};
 int x=point.x*widths[i]/rw,y=point.y*heights[i]/rh;
 if(icons.lockAt(point)){lockTo(locks|(1<<i));return 0;}
 if(i==1&&!(locks&2)){
  int hit=Tasks::target(point.x,point.y);
  if(hit>=0){if(m==WM_LBUTTONDOWN)Tasks::toggleSaved(hit);return 0;}
  if(m==WM_LBUTTONDBLCLK){r.right-=30;edit(i,0,r);}
 }
 if(i==2&&!(locks&4)){
 int button=Calendar::navAt(icons,point);
 if(button>=0)Calendar::go(button);
 else if(m==WM_LBUTTONDBLCLK){
 int n=Calendar::dateAt(x,y);
 if(n){int col=(x-7)/72,row=(y-60)/rowHeight();r.left+=rw*(7+72*col)/518;r.top+=rh*(60+rowHeight()*row)/390;
 r.right=r.left+rw*72/518;r.bottom=r.top+rh*rowHeight()/390;edit(i,n,r);}
 }}
 return 0;
 }
 return DefWindowProc(h,m,w,l);
}
UINT taskMsg;
// A desktop with WS_EX_NOREDIRECTIONBITMAP cannot supply a normal shared
// GDI surface to a child. Give just our panels an opaque redirected surface.
bool configureSurface(HWND panelWindow,bool layered){
 LONG_PTR style=GetWindowLongPtr(panelWindow,GWL_EXSTYLE);
 LONG_PTR desired=layered?style|WS_EX_LAYERED:style&~WS_EX_LAYERED;
 if(style!=desired){
  SetWindowLongPtr(panelWindow,GWL_EXSTYLE,desired);
  SetWindowPos(panelWindow,nullptr,0,0,0,0,SWP_FRAMECHANGED|SWP_NOACTIVATE|SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER);
 }
 if(!layered)return true;
 return SetLayeredWindowAttributes(panelWindow,0,255,LWA_ALPHA)!=FALSE;
}
void attach(){
 host=0;EnumWindows(locate,0);readIcons();
 bool layered=host&&(GetWindowLongPtr(host,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP);
 for(int i=0;i<3;i++){
 if(!IsWindow(pan[i])){
 pan[i]=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE|(layered?WS_EX_LAYERED:0),L"PixelPanel",L"",WS_POPUP,0,0,1,1,0,0,GetModuleHandle(0),0);
 SetWindowLongPtr(pan[i],GWLP_USERDATA,i);
 }
 if(host&&GetParent(pan[i])!=host){
 SetWindowLongPtr(pan[i],GWL_STYLE,WS_CHILD|WS_CLIPSIBLINGS);
 SetParent(pan[i],host);
 if(GetParent(pan[i])!=host)SetWindowLongPtr(pan[i],GWL_STYLE,WS_POPUP);
 }
 if(!configureSurface(pan[i],layered))configureSurface(pan[i],false);
 }
 if(GetParent(pan[0])!=host)host=0;
 layout();
 for(auto wnd:pan)if(IsWindowVisible(wnd))UpdateWindow(wnd);
}
LRESULT CALLBACK mainProc(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_CTLCOLOREDIT){SetTextColor((HDC)w,ink);SetBkColor((HDC)w,base);return (LRESULT)creamBrush;}
 if(taskMsg&&m==taskMsg){Shell_NotifyIcon(NIM_ADD,&tray);attach();return 0;}
 switch(m){
 case WM_APP+1:
 if(l==WM_RBUTTONUP||l==WM_LBUTTONUP){
 Calendar::close();
 if(box){SetForegroundWindow(box);return 0;}
 if(l==WM_LBUTTONUP&&locks){finish(true);if(!editor)prompt(2);return 0;}
 HMENU menu=CreatePopupMenu();AppendMenu(menu,0,1,L"全部上锁");AppendMenu(menu,locks?0:MF_GRAYED,2,L"全部解锁…");AppendMenu(menu,0,3,L"位置与显示器…");AppendMenu(menu,0,4,L"退出");
 POINT p;GetCursorPos(&p);SetForegroundWindow(h);int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_RIGHTBUTTON,p.x,p.y,0,h,0);DestroyMenu(menu);
 finish(true);if(editor)return 0;
 if(cmd==1)lockTo(7);if(cmd==2||cmd==3)prompt(cmd);if(cmd==4)PostQuitMessage(0);
 }return 0;
 case WM_APP+2:{probeRunning=false;List*p=(List*)l;if(!(locks&1)&&memcmp(p,&devices,sizeof(List))){devices=*p;layout();}free(p);return 0;}
 case WM_APP+3:if(editor==(HWND)w&&GetFocus()!=editor)finish(true);return 0;
 case WM_DISPLAYCHANGE:case WM_SETTINGCHANGE:Calendar::close();if(pan[0])SetTimer(h,2,700,0);break;
 case WM_DEVICECHANGE:SetTimer(h,3,1300,0);break;
 case WM_TIMER:
 if(w==7){KillTimer(h,7);readIcons();layout();if(editor){RECT r;GetWindowRect(editor,&r);maskIcons(editor,r);}return 0;}
 if(w==2){if(arranging)SendMessage(box,WM_CLOSE,0,0);KillTimer(h,2);finish(true);attach();return 0;}
 if(w==3)KillTimer(h,3);
 if(!IsWindow(host)||!IsWindow(pan[0]))attach();else if(!watcher){readIcons();layout();}
 {SYSTEMTIME t;GetLocalTime(&t);if(t.wDay!=day){day=t.wDay;year=t.wYear;month=t.wMonth;InvalidateRect(pan[2],0,FALSE);}}
 refresh();return 0;
 case WM_QUERYENDSESSION:finish(true);return TRUE;
 case WM_ENDSESSION:case WM_CLOSE:PostQuitMessage(0);return 0;
 }
 return DefWindowProc(h,m,w,l);
}

// Test the client surfaces after parenting to Explorer. Off-screen previews
// cannot detect missing desktop surfaces. Use only synthetic panel data.
bool testSurfaces(){
 sample=true;locks=0;
 devices.n=1;devices.d[0]={L"前行者 E7",100,0,{},true,true};
 attach();
 bool independent=host&&(GetWindowLongPtr(host,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP);
 wprintf(L"host=%d independent=%d dpi=%u\n",!!host,independent,active.dpi);
 bool ok=true;
 for(int pass=0;pass<3;pass++){
  if(pass==1)lockTo(7);
  if(pass==2)lockTo(0);
  for(int i=0;i<3;i++){
   HWND h=pan[i];
   if(pass==1){ok&=!IsWindowVisible(h);continue;}
   RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
   GdiFlush();
   RECT r;GetClientRect(h,&r);
   HDC dc=GetDC(h);
   int seen=0,black=0,warm=0;
   for(int y=1;y<12;y++)for(int x=1;x<12;x++){
    COLORREF c=GetPixel(dc,x*r.right/12,y*r.bottom/12);
    if(c==CLR_INVALID)continue;
    seen++;if(!c)black++;
    if(c==paper||c==base||c==blush||c==RGB(255,247,221)||
       c==Calendar::restFill||c==Calendar::workFill)warm++;
   }
   ReleaseDC(h,dc);
   bool layered=!!(GetWindowLongPtr(h,GWL_EXSTYLE)&WS_EX_LAYERED);
   wprintf(L"pass=%d panel=%d %ldx%ld visible=%d layered=%d readable=%d black=%d theme=%d\n",
     pass,i,r.right,r.bottom,IsWindowVisible(h),layered,seen,black,warm);
   ok&=IsWindowVisible(h)&&(!independent||(layered&&seen>0&&warm>0))&&(!seen||black<seen);
  }
 }
 for(auto h:pan)if(h)DestroyWindow(h);
 return ok;
}
bool testDialogBounds(){
 RECT client,outer;GetClientRect(box,&client);GetWindowRect(box,&outer);
 MONITORINFO m={sizeof(m)};
 GetMonitorInfo(MonitorFromWindow(box,MONITOR_DEFAULTTONEAREST),&m);
 RECT visible;
 if(!IntersectRect(&visible,&outer,&m.rcWork)||!EqualRect(&visible,&outer))return false;
 if(itemCount!=(mode==4?4:10))return false;
 for(int i=0;i<itemCount;i++){
  HWND child=dialogItems[i].handle;
  RECT r;GetWindowRect(child,&r);MapWindowPoints(nullptr,box,(POINT*)&r,2);
  if(!IsWindowVisible(child)||r.left<0||r.top<0||r.right>client.right||r.bottom>client.bottom)return false;
  int id=GetDlgCtrlID(child);
  if(id>=10&&id<=13)continue;
  W title[80];int length=GetWindowText(child,title,80);
  HDC dc=GetDC(child);auto old=SelectObject(dc,dialogFont);
  SIZE size={};bool fits=length>0&&GetTextExtentPoint32(dc,title,length,&size)&&
    size.cx<=r.right-r.left&&size.cy<=r.bottom-r.top;
  SelectObject(dc,old);ReleaseDC(child,dc);
  if(!fits)return false;
 }
 return true;
}
void reportPrivate(){
 auto data=(PSAPI_WORKING_SET_INFORMATION*)malloc(131072);
 if(QueryWorkingSet(GetCurrentProcess(),data,131072)){
  unsigned pages=0;
  for(size_t i=0;i<data->NumberOfEntries;i++)if(!data->WorkingSetInfo[i].Shared)pages++;
  SYSTEM_INFO info;GetSystemInfo(&info);
  wprintf(L"private WS KiB=%u\n",pages*info.dwPageSize/1024);
 }
 free(data);
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,W*args,int){
 testing=wcsstr(args,L"--test")!=0;
 SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
 init();
 Calendar::initFile();
 if(testing&&wcsstr(args,L"--preview")){preview(args);return 0;}
 if(testing&&!wcsstr(args,L"--ui")){
 W report[MAX_PATH];swprintf(report,MAX_PATH,L"%ls\\test.txt",dir);
 _wfreopen(report,L"w, ccs=UTF-8",stdout);
 year=2024;month=2;if(days()!=29||first()!=3)return 2;
 W pass[]=L"密码test",bad[]=L"no";if(!password(pass,true)||!password(pass,false)||password(bad,false))return 3;
 fileName(29,path);wcscpy(note,L"测试\r\n月末");if(!storeNote())return 4;loadNote(path);if(wcscmp(note,L"测试\r\n月末"))return 5;
 BYTE res[10]={0xf0,0x30,1,0,0,0,0,0,100,0};
 if(reportedE7(res)!=100)return 6;
 res[8]=78;if(reportedE7(res)!=78)return 7;
 res[8]=0;if(reportedE7(res)!=-1)return 8;
 res[8]=101;if(reportedE7(res)!=-1)return 9;
 res[8]=100;res[1]=4;if(reportedE7(res)!=-1)return 10;
 if(!Tasks::tests())return 11;
 if(!Calendar::tests())return 12;
 loadNote(path);if(wcscmp(note,L"测试\r\n月末"))return 13;
 if(!testPanelText())return 14;
 if(!testPanelIcons())return 15;
 wprintf(L"PASS icons uniformScale lockHit navigationHit\n");
 wprintf(L"PASS fontCap dpi96-192 nonUniformScale\n");
 wprintf(L"PASS nav leapDay fill custom clear keepNote legacyColor restDay workDay\n");
 wprintf(L"PASS calendar password UTF8 E7 checkboxes\n");devices=scan();for(int i=0;i<devices.n;i++)wprintf(L"SHOW %ls %d receiverOnly=%d\n",devices.d[i].name,devices.d[i].pct,devices.d[i].receiverOnly);
 fflush(stdout);return 0;
 }
 HANDLE single=CreateMutex(0,TRUE,L"Local\\PixelDeskV1");if(!testing&&(!single||GetLastError()==ERROR_ALREADY_EXISTS)){
 MessageBox(0,L"已有桌面程序正在运行，请先从托盘退出旧版。",L"猫猫桌面",MB_OK);return 0;}
 CoInitializeEx(0,COINIT_APARTMENTTHREADED);loadPositions();
 creamBrush=CreateSolidBrush(base);uiFont=typeface(maxTextDip);
 WNDCLASS c={};c.hIcon=LoadIcon(inst,MAKEINTRESOURCE(101));c.hInstance=inst;c.hCursor=LoadCursor(0,IDC_ARROW);c.lpfnWndProc=mainProc;c.lpszClassName=L"PixelRoot";RegisterClass(&c);
 c.lpfnWndProc=controls;c.lpszClassName=L"PixelControl";c.hbrBackground=creamBrush;RegisterClass(&c);
 c.lpfnWndProc=panel;c.lpszClassName=L"PixelPanel";c.style=CS_DBLCLKS;c.hbrBackground=0;RegisterClass(&c);
 c.lpfnWndProc=Tasks::toolbar;c.lpszClassName=L"NoteTools";c.style=0;RegisterClass(&c);
 c.lpfnWndProc=Calendar::paletteProc;c.lpszClassName=L"CalendarFill";RegisterClass(&c);
 root=CreateWindow(L"PixelRoot",L"猫猫桌面",WS_POPUP,0,0,0,0,0,0,inst,0);
 if(testing){
   W report[MAX_PATH];swprintf(report,MAX_PATH,L"%ls\\ui.txt",dir);
   _wfreopen(report,L"w, ccs=UTF-8",stdout);
   if(wcsstr(args,L"--surface"))return testSurfaces()?0:16;
   devices=scan();locks=0;attach();
   if(wcsstr(args,L"--preset")){
    if(!active.dpi)return 20;
    for(int i=0;i<3;i++){
     RECT want=presetRect(i,active.area),r=placed[i];
     wprintf(L"preset%d x=%ld y=%ld width=%ld height=%ld atDefault=%d\n",i,
       r.left-active.area.left,r.top-active.area.top,r.right-r.left,r.bottom-r.top,EqualRect(&want,&r));
     if(anchorIndex(i)!=9||r.right-r.left!=want.right-want.left||r.bottom-r.top!=want.bottom-want.top)return 21;
    }
    prompt(3);SendMessage(box,WM_COMMAND,1,0);
    if(box||!persist())return 22;
    memset(custom,0,sizeof custom);loadPositions();
    for(int i=0;i<3;i++)if(anchorIndex(i)!=9)return 23;
    for(auto h:pan)if(h)DestroyWindow(h);
    return 0;
   }
   wprintf(L"icons=%d\n",iconCount);
   prompt(3);
   if(!testDialogBounds())return 17;
   SendMessage(box,WM_COMMAND,42,0);
   if(!testDialogBounds())return 18;
   wprintf(L"dialogFit=1 dpi=%u\n",GetDpiForWindow(box));
   RECT saved=placed[1];origin={0,0};initial=saved;drag=1;sizing=true;
   movePanel(1,{-28,24});endDrag();
   wprintf(L"resized=%d\n",placed[1].right-placed[1].left!=saved.right-saved.left);
   initial=placed[0];drag=0;sizing=false;movePanel(0,{-110,80});endDrag();
   wprintf(L"panelMove=%d\n",!EqualRect(&initial,&placed[0]));
   SendMessage(box,WM_COMMAND,1,0);
   Placement expected=custom[0];memset(custom,0,sizeof custom);loadPositions();
   wprintf(L"reload=%d\n",expected.w>0&&!memcmp(&expected,&custom[0],sizeof expected));
   memset(custom,0,sizeof custom);persist();layout();
   prompt(3);SendMessage(box,WM_COMMAND,42,0);
   RECT oldPanel=placed[0];
   custom[1]={100,100,260,120};
   SendMessage(box,WM_COMMAND,3,0);
   if(anchorIndex(0)!=9||anchorIndex(1)!=9||anchorIndex(2)!=9||!testDialogBounds())return 19;
   wprintf(L"resetLayout=1\n");
   if(blocked&&iconCount){
    DWORD bytes=GetRegionData(blocked,0,0);
    RGNDATA* data=(RGNDATA*)malloc(bytes);
    if(data&&GetRegionData(blocked,bytes,data)){
     RECT icon=*(RECT*)data->Buffer;
     RECT over={icon.left-12,icon.top-12,icon.right+12,icon.bottom+12};
     placePanel(0,over);
     HRGN mask=CreateRectRgn(0,0,0,0);
     bool hole=GetWindowRgn(pan[0],mask)!=ERROR&&!PtInRegion(mask,12+(icon.right-icon.left)/2,12+(icon.bottom-icon.top)/2);
     wprintf(L"iconPassThrough=%d\n",hole);DeleteObject(mask);
     remember(0,over);layout();
    }
    free(data);
   }
   SendMessage(box,WM_COMMAND,2,0);
   wprintf(L"cancel=%d\n",EqualRect(&oldPanel,&placed[0])&&!arranging);
   for(int i=0;i<3;i++)wprintf(L"overlap=%d\n",blocked&&RectInRegion(blocked,&placed[i]));
   wprintf(L"desktop=%d monitors=%d\n",!!host,count);
   for(int i=0;i<3;i++){UpdateWindow(pan[i]);wprintf(L"panel%d visible=%d\n",i,IsWindowVisible(pan[i]));}
   SendMessage(pan[1],WM_LBUTTONDBLCLK,0,MAKELPARAM(50,50));
   if(editor){SetWindowText(editor,L"样例文本");finish(true);loadNote(path);wprintf(L"edit=%d\n",!wcscmp(note,L"样例文本"));}
   RECT noteRect;GetWindowRect(pan[1],&noteRect);
   edit(1,0,noteRect);
   HWND tools=GetDlgItem(editor,Tasks::toolsId);
   RECT textRect;SendMessage(editor,EM_GETRECT,0,(LPARAM)&textRect);
   wprintf(L"toolbar=%d textTop=%ld\n",!!tools,textRect.top);
   SetWindowText(editor,L"清单\r\n吃饭\r\n散步");
   SendMessage(editor,EM_SETSEL,4,-1);
   SendMessage(tools,WM_LBUTTONDOWN,1,MAKELPARAM(22,15));
   GetWindowText(editor,note,16385);
   wprintf(L"batch=%d\n",!wcscmp(note,L"清单\r\n☐ 吃饭\r\n☐ 散步"));
   SendMessage(editor,EM_SETSEL,14,14);
   SendMessage(editor,WM_CHAR,L'\r',0);GetWindowText(editor,note,16385);
   wprintf(L"continue=%d\n",!wcscmp(note,L"清单\r\n☐ 吃饭\r\n☐ 散步\r\n☐ "));
   SendMessage(editor,WM_CHAR,L'\r',0);GetWindowText(editor,note,16385);
   wprintf(L"exitList=%d\n",!wcscmp(note,L"清单\r\n☐ 吃饭\r\n☐ 散步\r\n"));
   finish(true);UpdateWindow(pan[1]);
   auto clickTask=[&](int index){
    if(index>=Tasks::hitCount)return;
    auto r=Tasks::hits[index].area;
    auto x=(r.left+r.right)/2;
    auto y=(r.top+r.bottom)/2;
    SendMessage(pan[1],WM_LBUTTONDOWN,1,MAKELPARAM(x,y));
   };
   clickTask(0);clickTask(1);loadNote(path);
   wprintf(L"independent=%d\n",!wcscmp(note,L"清单\r\n☑ 吃饭\r\n☑ 散步\r\n"));
   clickTask(0);edit(1,0,noteRect);GetWindowText(editor,note,16385);
   wprintf(L"uncheckAndReopen=%d\n",!wcscmp(note,L"清单\r\n☐ 吃饭\r\n☑ 散步\r\n"));
   SetWindowText(editor,L"撤销");finish(false);loadNote(path);
   wprintf(L"escape=%d\n",!wcscmp(note,L"清单\r\n☐ 吃饭\r\n☑ 散步\r\n"));
   edit(2,1,noteRect);
   wprintf(L"calendarPlain=%d\n",editor&&!GetDlgItem(editor,Tasks::toolsId));
   finish(false);
   RECT cal;GetClientRect(pan[2],&cal);
   auto calendarClick=[&](UINT msg,int x,int y){
    SendMessage(pan[2],msg,0,MAKELPARAM(MulDiv(x,cal.right,518),MulDiv(y,cal.bottom,390)));
   };
   year=2024;month=12;
   calendarClick(WM_LBUTTONDOWN,322,18);
   bool navOK=year==2025&&month==1;
   calendarClick(WM_LBUTTONDOWN,109,18);navOK&=year==2024&&month==1;
   calendarClick(WM_LBUTTONDOWN,149,18);navOK&=year==2023&&month==12;
   calendarClick(WM_LBUTTONDOWN,362,18);navOK&=year==2024&&month==12;
   calendarClick(WM_LBUTTONDOWN,436,18);
   SYSTEMTIME today;GetLocalTime(&today);
   wprintf(L"fiveButtons=%d\n",navOK&&year==today.wYear&&month==today.wMonth);
   int cell=first()+today.wDay-1,xx=42+72*(cell%7),yy=80+rowHeight()*(cell/7);
   calendarClick(WM_LBUTTONDBLCLK,xx,yy);
   if(editor){SetWindowText(editor,L"保留今日备注");finish(true);}
   auto pickColor=[&](int index){
    calendarClick(WM_RBUTTONDOWN,xx,yy);
    calendarClick(WM_RBUTTONUP,xx,yy);
    if(!Calendar::popup)return false;
    UpdateWindow(Calendar::popup);
    RECT size;GetClientRect(Calendar::popup,&size);
    RECT chip=Calendar::swatch(index);
    SendMessage(Calendar::popup,WM_LBUTTONUP,0,MAKELPARAM(MulDiv(chip.left+12,size.right,Calendar::pw),MulDiv(chip.top+12,size.bottom,Calendar::ph)));
    return !Calendar::popup;
   };
   Calendar::MonthStyles check;
   int col=cell%7;bool weeklyRest=Calendar::restDay(col);
   bool picked=pickColor(0);Calendar::load(check);UpdateWindow(pan[2]);
   auto& entry=check[today.wDay];
   wprintf(L"firstColorOnly=%d\n",picked&&entry.fill==Calendar::restFill&&entry.isRest(col)==weeklyRest);
   bool changed=pickColor(Calendar::toggle);Calendar::load(check);UpdateWindow(pan[2]);
   wprintf(L"toggleToday=%d\n",changed&&entry.isRest(col)!=weeklyRest&&entry.background(col,true)==(weeklyRest?Calendar::workFill:Calendar::restFill));
   bool repainted=pickColor(4);Calendar::load(check);UpdateWindow(pan[2]);
   wprintf(L"recolorKeepsStatus=%d\n",repainted&&entry.isRest(col)!=weeklyRest&&entry.fill==Calendar::colors[4]);
   bool reverse=pickColor(Calendar::toggle);Calendar::load(check);
   wprintf(L"reverseStatus=%d\n",reverse&&entry.isRest(col)==weeklyRest&&entry.fill==CLR_INVALID);
   pickColor(Calendar::toggle);pickColor(5);
   bool cleared=pickColor(Calendar::clear);Calendar::load(check);loadNote(path);
   wprintf(L"clearKeepNote=%d\n",cleared&&entry.fill==CLR_INVALID&&entry.schedule==Calendar::Schedule::Weekly&&entry.isRest(col)==weeklyRest&&!wcscmp(note,L"保留今日备注"));
   calendarClick(WM_RBUTTONUP,xx,yy);
   if(Calendar::popup)SendMessage(Calendar::popup,WM_KEYDOWN,VK_ESCAPE,0);
   wprintf(L"paletteClosed=%d\n",!Calendar::popup);
   RECT area;GetClientRect(pan[1],&area);
   RECT lockIcon=PanelIcons(1,area.right,area.bottom).lockBox();
   SendMessage(pan[1],WM_LBUTTONDOWN,0,MAKELPARAM((lockIcon.left+lockIcon.right)/2,(lockIcon.top+lockIcon.bottom)/2));
   wprintf(L"lock=%d\n",locks);
   lockTo(7);
   reportPrivate();PROCESS_MEMORY_COUNTERS_EX stats={};
   GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&stats,sizeof(stats));
   wprintf(L"locked WS KiB=%llu private commit KiB=%llu\n",stats.WorkingSetSize/1024,stats.PrivateUsage/1024);
   wprintf(L"allHidden=%d icon=%d\n",!IsWindowVisible(pan[0])&&!IsWindowVisible(pan[1])&&!IsWindowVisible(pan[2]),!!c.hIcon);
   SendMessage(root,WM_APP+1,1,WM_LBUTTONUP);
   wprintf(L"prompt=%d\n",box&&mode==2);
   if(box){SetWindowText(input,L"密码test");SendMessage(box,WM_COMMAND,1,0);}
   wprintf(L"unlocked=%d\n",!locks);
   reportPrivate();
   GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&stats,sizeof(stats));
   wprintf(L"open WS KiB=%llu private commit KiB=%llu\n",stats.WorkingSetSize/1024,stats.PrivateUsage/1024);
   for(auto h:pan)if(h)DestroyWindow(h);
   fflush(stdout);return 0;
 }
 taskMsg=RegisterWindowMessage(L"TaskbarCreated");
 tray.cbSize=sizeof(tray);tray.hWnd=root;tray.uID=1;tray.uFlags=NIF_ICON|NIF_TIP|NIF_MESSAGE;tray.uCallbackMessage=WM_APP+1;tray.hIcon=(HICON)LoadImage(inst,MAKEINTRESOURCE(101),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED);wcscpy(tray.szTip,L"猫猫桌面 · 设置与锁定");
 Shell_NotifyIcon(NIM_ADD,&tray);
 BYTE rec[48];bool fresh=!GetPrivateProfileStruct(L"desk",L"verify",rec,48,ini);
 if(fresh)locks=7;
 attach();
 DWORD pid=0;GetWindowThreadProcessId(iconList,&pid);
 if(pid)watcher=SetWinEventHook(EVENT_OBJECT_CREATE,EVENT_OBJECT_LOCATIONCHANGE,0,changed,pid,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);
 SetTimer(root,1,30000,0);if(fresh)prompt(1);else refresh();
 MSG m;while(GetMessage(&m,0,0,0)>0){
 if(box&&m.message==WM_KEYDOWN&&m.wParam==VK_RETURN){SendMessage(box,WM_COMMAND,1,0);continue;}
 if(box&&m.message==WM_KEYDOWN&&m.wParam==VK_ESCAPE){SendMessage(box,WM_CLOSE,0,0);continue;}
 TranslateMessage(&m);DispatchMessage(&m);}
 if(watcher)UnhookWinEvent(watcher);finish(true);Shell_NotifyIcon(NIM_DELETE,&tray);
 for(auto h:pan)if(h)DestroyWindow(h);return 0;
}




