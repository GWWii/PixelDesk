// Calendar geometry is expressed in the panel's logical 518 x 390 coordinates.
namespace Calendar {
// Columns start on Monday. Headers and date cells use the same days off.
constexpr bool restDay(int column){return column==0||column==1;}
static_assert(restDay(0)&&restDay(1)&&!restDay(2)&&!restDay(3)&&!restDay(4)&&!restDay(5)&&!restDay(6));
struct Nav { int x, width, months; };
constexpr Nav nav[]={{91,36,-12},{134,30,-1},{307,30,1},{344,36,12},{409,56,0}};
RECT navBox(const PanelIcons& icons,Nav b){
 return icons.centered(b.x+b.width/2,19,b.width,24);
}
int navAt(const PanelIcons& icons,POINT point){
 for(int i=0;i<5;i++){
  RECT area=navBox(icons,nav[i]);InflateRect(&area,0,icons.px(2));
  if(PtInRect(&area,point))return i;
 }
 return -1;
}
void go(int button){
 if(button<0||button>=5)return;
 if(!nav[button].months){
  SYSTEMTIME now;GetLocalTime(&now);year=now.wYear;month=now.wMonth;
 }else{
  int idx=year*12+month-1+nav[button].months;
  if(idx<1971*12||idx>=3000*12)return;
  year=idx/12;month=idx%12+1;
 }
 if(pan[2])InvalidateRect(pan[2],0,FALSE);
}
int dateAt(int x,int y){
 if(x<7||x>=511||y<60||y>=384)return 0;
 int n=7*((y-60)/rowHeight())+(x-7)/72-first()+1;
 return n>0&&n<=days()?n:0;
}
void header(HDC d,HFONT bold,HFONT small,const PanelIcons& icons){
 W title[32];swprintf(title,32,L"%04d 年 %02d 月",year,month);
 SelectObject(d,bold);
 label(d,title,164,3,143,32,ink,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
 SelectObject(d,small);
 for(auto b:nav){
  icons.paint(d,navBox(icons,b),[&]{
   pill(d,0,0,b.width,24,9,paper);
   if(!b.months){
    label(d,L"今天",0,0,b.width,24,terra,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
    return;
   }
   int n=abs(b.months)==12?2:1;
   for(int j=0;j<n;j++){
    int x=b.width/2-4-(n-1)*5+j*10;
    sprite(d,x,5,b.months<0?"...#/..##/.##./##../.##./..##/...#":"#.../##../.##./..##/.##./##../#...",2,terra);
   }
  });
 }
}
constexpr COLORREF restFill=RGB(255,232,213),workFill=RGB(248,240,224);
constexpr COLORREF colors[]={
 restFill,
 RGB(255,201,192),RGB(255,219,173),RGB(255,238,161),
 RGB(206,232,192),RGB(198,227,250),RGB(222,207,244),
 RGB(255,213,228),RGB(229,204,181),RGB(255,255,255)
};
struct Date {int y,m,d;};
enum class Schedule { Weekly, Rest, Work };
struct Style {
 COLORREF fill=CLR_INVALID;
 Schedule schedule=Schedule::Weekly;
 bool isRest(int column) const {
  return schedule==Schedule::Weekly?restDay(column):schedule==Schedule::Rest;
 }
 COLORREF background(int column,bool today) const {
  if(fill!=CLR_INVALID)return fill;
  if(isRest(column))return restFill;
  return today&&schedule==Schedule::Weekly?RGB(255,224,172):workFill;
 }
};
using MonthStyles=Style[32]; // Dates use indices 1 to 31.
W colorFile[MAX_PATH];
void initFile(){swprintf(colorFile,MAX_PATH,L"%ls\\calendar-colors.ini",dir);}
void monthKey(W* section,int y,int m){swprintf(section,16,L"%04d-%02d",y,m);}
// Keep legacy RRGGBB values intact. A per-date override uses R or W,
// optionally followed by a colon and a separately chosen fill.
Style decode(const W* value){
 Style s;
 if((*value==L'R'||*value==L'W')&&(value[1]==0||value[1]==L':')){
  s.schedule=*value==L'R'?Schedule::Rest:Schedule::Work;
  if(!value[1])return s;
  value+=2;
 }
 if(wcslen(value)!=6||wcsspn(value,L"0123456789abcdefABCDEF")!=6)return s;
 unsigned long rgb=wcstoul(value,nullptr,16);
 s.fill=RGB(rgb>>16,(rgb>>8)&255,rgb&255);
 return s;
}
void load(MonthStyles& out){
 for(auto& c:out)c=Style{};
 W section[16],values[1024]={};monthKey(section,year,month);
 GetPrivateProfileSection(section,values,1024,colorFile);
 for(W* line=values;*line;line+=wcslen(line)+1){
  W* eq=nullptr;long n=wcstol(line,&eq,10);
  if(n>=1&&n<=31&&*eq==L'=')out[n]=decode(eq+1);
 }
}
bool saveStyle(Date date,Style s){
 W section[16],key[8],value[10]={};
 monthKey(section,date.y,date.m);
 swprintf(key,8,L"%02d",date.d);
 if(s.schedule!=Schedule::Weekly)value[0]=s.schedule==Schedule::Rest?L'R':L'W';
 if(s.fill!=CLR_INVALID){
  int offset=0;
  if(value[0]){value[1]=L':';offset=2;}
  swprintf(value+offset,10-offset,L"%02X%02X%02X",GetRValue(s.fill),GetGValue(s.fill),GetBValue(s.fill));
 }
 if(!WritePrivateProfileString(section,key,*value?value:nullptr,colorFile))return false;
 if(pan[2])InvalidateRect(pan[2],0,FALSE);
 return true;
}
int brightness(COLORREF c){return (299*GetRValue(c)+587*GetGValue(c)+114*GetBValue(c))/1000;}
COLORREF textOn(COLORREF c){
 int b=brightness(c);
 return b>=176?ink:b>=117?RGB(25,17,11):RGB(255,255,255);
}
// The self-contained font subset covers only 休. Register it privately for
// this process and use it only for the background glyph, never for notes.
struct RestFont {
 HANDLE handle=nullptr;
 RestFont(){
  HMODULE app=GetModuleHandle(nullptr);
  HRSRC resource=FindResource(app,MAKEINTRESOURCE(102),RT_RCDATA);
  if(!resource)return;
  HGLOBAL loaded=LoadResource(app,resource);
  void* data=loaded?LockResource(loaded):nullptr;
  DWORD count=0;
  if(data)handle=AddFontMemResourceEx(data,SizeofResource(app,resource),nullptr,&count);
 }
 ~RestFont(){if(handle)RemoveFontMemResourceEx(handle);}
};
HFONT restTypeface(int pitch,int scale=96){
 static RestFont embedded;
 return CreateFont(-MulDiv(bound(pitch-5,46,65),scale,96),0,0,0,FW_NORMAL,0,0,0,DEFAULT_CHARSET,0,0,
                   ANTIALIASED_QUALITY,0,embedded.handle?L"Hachi Maru Pop":L"YouYuan");
}
bool testTypeface(){
 HDC dc=CreateCompatibleDC(nullptr);
 if(!dc)return false;
 HFONT f=restTypeface(64);
 auto old=SelectObject(dc,f);
 W face[64]={};WORD glyph=0;
 bool ok=GetTextFace(dc,64,face)>0&&!lstrcmpi(face,L"Hachi Maru Pop")&&
  GetGlyphIndicesW(dc,L"休",1,&glyph,GGI_MARK_NONEXISTING_GLYPHS)==1&&glyph&&glyph!=0xffff;
 SelectObject(dc,old);DeleteObject(f);DeleteDC(dc);return ok;
}
void watermark(HDC d,HFONT face,int x,int y,int pitch,COLORREF bg){
 // Preblend against the actual solid cell color. No extra bitmap or timer.
 COLORREF pen=brightness(bg)<125?RGB(255,249,230):RGB(109,24,36);
 auto mix=[](int a,int b){return (87*a+13*b+50)/100;};
 COLORREF tint=RGB(mix(GetRValue(bg),GetRValue(pen)),mix(GetGValue(bg),GetGValue(pen)),mix(GetBValue(bg),GetBValue(pen)));
 auto old=SelectObject(d,face);
 // Fill the shorter dimension of the cell without distorting the glyph.
 RECT cell={x+3,y+1,x+68,y+pitch-7};
 COLORREF previous=SetTextColor(d,tint);
 drawTextPixels(d,L"休",cell,DT_SINGLELINE|DT_CENTER|DT_VCENTER|DT_NOPREFIX);
 SetTextColor(d,previous);
 SelectObject(d,old);
}

// A single transient palette for the date captured when the user right-clicks.
constexpr int pw=248,ph=168;
constexpr int custom=10,clear=11,toggle=12;
static_assert(sizeof(colors)/sizeof(colors[0])==custom);
HWND popup;
Date target;
int hot=-1;
Style current;
bool targetRest;
RECT swatch(int i){
 if(i==toggle)return {13,121,235,155};
 int x=13+(i%6)*38,y=i<6?40:80;
 return {x,y,x+32,y+32};
}
int pickAt(int x,int y){
 for(int i=0;i<=toggle;i++){RECT r=swatch(i);if(PtInRect(&r,POINT{x,y}))return i;}
 return -1;
}
void drawPalette(HDC d,int w,int h){
 SetMapMode(d,MM_ANISOTROPIC);SetWindowExtEx(d,pw,ph,0);SetViewportExtEx(d,w,h,0);
 SetBkMode(d,TRANSPARENT);
 fill(d,0,0,pw,ph,edge);pill(d,1,1,pw-2,ph-2,12,paper);
 HFONT font=typeface(MulDiv(maxTextDip,h,ph),500);auto old=SelectObject(d,font);
 W title[48];swprintf(title,48,L"%d 月 %d 日    填充颜色",target.m,target.d);
 label(d,title,15,7,pw-48,25,ink);
 paw(d,pw-31,13,RGB(195,110,66));
 COLORREF shown=current.fill==CLR_INVALID&&targetRest?restFill:current.fill;
 for(int i=0;i<=clear;i++){
  RECT r=swatch(i);int x=r.left,y=r.top,width=r.right-x;
  bool selected=i<custom&&shown==colors[i];
  pill(d,x,y,width,32,9,hot==i?terra:selected?mint:soft);
  int pad=hot==i||selected?2:1;
  pill(d,x+pad,y+pad,width-pad*2,32-pad*2,8,i<custom?colors[i]:base);
  if(selected)sprite(d,x+7,y+9,"........#/.......##/......##./##...##../.##.##.../..###..../...#.....",2,mint);
  if(i==custom){
   for(int j=0;j<6;j++)pill(d,x+6+(j%3)*7,y+9+(j/3)*7,7,7,3,colors[j+1]);
  }
  if(i==clear){
   HFONT small=typeface(MulDiv(12,h,ph),500);SelectObject(d,small);
   label(d,L"清除",x,y,width,32,terra,DT_SINGLELINE|DT_VCENTER|DT_CENTER);
   SelectObject(d,font);DeleteObject(small);
  }
 }
 RECT action=swatch(toggle);
 COLORREF tone=targetRest?mint:terra;
 pill(d,action.left,action.top,222,34,9,hot==toggle?tone:targetRest?colors[4]:restFill);
 pill(d,68,127,22,22,6,hot==toggle?paper:tone);
 label(d,targetRest?L"班":L"休",68,127,22,22,hot==toggle?tone:paper,DT_CENTER|DT_SINGLELINE|DT_VCENTER);
 label(d,targetRest?L"设为工作日":L"设为休息日",99,121,110,34,hot==toggle?paper:tone);
 SelectObject(d,old);DeleteObject(font);
}
void close(){if(popup)DestroyWindow(popup);}
void choose(int i){
 if(i<0||i>toggle||!popup)return;
 Date date=target;Style s=current;
 close();
 if(i==toggle){
  s={CLR_INVALID,targetRest?Schedule::Work:Schedule::Rest};
 }else if(i==clear){
  s=Style{};
 }else if(i==custom){
  static COLORREF customColors[16]={};
  CHOOSECOLOR cc={};cc.lStructSize=sizeof(cc);cc.hwndOwner=root;
  cc.rgbResult=s.fill==CLR_INVALID?(targetRest?restFill:workFill):s.fill;cc.lpCustColors=customColors;
  cc.Flags=CC_FULLOPEN|CC_RGBINIT;
  if(!ChooseColor(&cc))return;
  s.fill=cc.rgbResult;
 }else s.fill=colors[i];
 if(!(locks&4)&&!arranging&&!saveStyle(date,s))
  MessageBox(root,L"无法保存日期设置，请检查数据目录的写入权限。",L"猫猫桌面",MB_ICONERROR);
}
LRESULT CALLBACK paletteProc(HWND h,UINT m,WPARAM w,LPARAM l){
 switch(m){
 case WM_DESTROY:if(popup==h)popup=nullptr;return 0;
 case WM_KILLFOCUS:PostMessage(h,WM_CLOSE,0,0);return 0;
 case WM_ERASEBKGND:return 1;
 case WM_PAINT:{
  PAINTSTRUCT ps;HDC d=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
  drawPalette(d,r.right,r.bottom);EndPaint(h,&ps);return 0;
 }
 case WM_MOUSEMOVE:case WM_LBUTTONUP:{
  RECT r;GetClientRect(h,&r);
  int idx=pickAt((short)LOWORD(l)*pw/r.right,(short)HIWORD(l)*ph/r.bottom);
  if(m==WM_LBUTTONUP){choose(idx);return 0;}
  SetCursor(LoadCursor(0,idx<0?IDC_ARROW:IDC_HAND));
  if(hot!=idx){hot=idx;InvalidateRect(h,0,FALSE);}
  TRACKMOUSEEVENT track={sizeof(track),TME_LEAVE,h,0};TrackMouseEvent(&track);return 0;
 }
 case WM_MOUSELEAVE:hot=-1;InvalidateRect(h,0,FALSE);return 0;
 case WM_KEYDOWN:
  if(w==VK_ESCAPE){close();return 0;}
  if(w==VK_RETURN||w==VK_SPACE){choose(hot);return 0;}
  if(w==VK_DELETE){choose(clear);return 0;}
  if(w==VK_TAB||w==VK_RIGHT||w==VK_LEFT||w==VK_UP||w==VK_DOWN){
   int delta=w==VK_LEFT?-1:w==VK_UP?-6:w==VK_DOWN?6:1;
   hot=hot<0?0:bound(hot+delta,0,toggle);InvalidateRect(h,0,FALSE);return 0;
  }
 }
 return DefWindowProc(h,m,w,l);
}
void open(int n,POINT pt){
 close();
 if(n<1||n>days()||(locks&4)||arranging||box||editor)return;
 target={year,month,n};MonthStyles styles;load(styles);current=styles[n];hot=-1;
 targetRest=current.isRest((first()+n-1)%7);
 int dpi=active.dpi?active.dpi:96;
 int w=MulDiv(pw,dpi,96),h=MulDiv(ph,dpi,96);
 MONITORINFO monitor={sizeof(monitor)};
 GetMonitorInfo(MonitorFromPoint(pt,MONITOR_DEFAULTTONEAREST),&monitor);RECT work=monitor.rcWork;
 int left=bound(pt.x+6,work.left,work.right-w);
 int top=bound(pt.y+h+6>work.bottom?pt.y-h-6:pt.y+6,work.top,work.bottom-h);
 popup=CreateWindowEx(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"CalendarFill",L"日期填色",WS_POPUP,left,top,w,h,root,0,GetModuleHandle(0),0);
 if(!popup)return;
 int radius=MulDiv(24,dpi,96);
 HRGN r=CreateRoundRectRgn(0,0,w+1,h+1,radius,radius);
 if(!SetWindowRgn(popup,r,FALSE))DeleteObject(r);
 ShowWindow(popup,SW_SHOW);SetForegroundWindow(popup);SetFocus(popup);
}
bool tests(){
 if(!testTypeface())return false;
 int sy=year,sm=month;
 year=2024;month=1;go(1);if(year!=2023||month!=12)return false;
 go(2);go(3);if(year!=2025||month!=1)return false;
 go(0);go(2);if(year!=2024||month!=2||days()!=29)return false;
 if(dateAt(10,62)||dateAt(7+3*72,61)!=1||dateAt(7+3*72,61+4*rowHeight())!=29||dateAt(509,382))return false;
 if(decode(L"C6E3FA").fill!=RGB(198,227,250)||!decode(L"C6E3FA").isRest(0))return false;
 Date a={2024,2,29};MonthStyles c;
 if(!saveStyle(a,{colors[0]}))return false;load(c);
 if(c[29].fill!=restFill||c[29].isRest(3))return false;
 if(!saveStyle(a,{CLR_INVALID,Schedule::Rest}))return false;load(c);
 if(!c[29].isRest(3)||c[29].background(3,true)!=restFill)return false;
 c[29].fill=RGB(1,2,3);
 if(!saveStyle(a,c[29]))return false;
 go(3);load(c);if(c[29].fill!=CLR_INVALID||c[29].schedule!=Schedule::Weekly)return false;
 go(0);load(c);if(!c[29].isRest(3)||c[29].background(3,false)!=RGB(1,2,3))return false;
 if(!saveStyle(a,{}))return false;load(c);
 if(c[29].fill!=CLR_INVALID||c[29].isRest(3))return false;
 Date monday={2024,2,26};
 if(!saveStyle(monday,{colors[4],Schedule::Work}))return false;load(c);
 if(c[26].isRest(0)||c[26].fill!=colors[4]||!c[27].isRest(1))return false;
 if(!saveStyle(monday,{}))return false;load(c);
 if(!c[26].isRest(0)||c[26].background(0,false)!=restFill)return false;
 go(4);SYSTEMTIME t;GetLocalTime(&t);
 bool ok=year==t.wYear&&month==t.wMonth;
 year=sy;month=sm;return ok;
}
}

