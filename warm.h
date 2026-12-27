const COLORREF blush=RGB(255,229,207),terra=RGB(174,78,49),sage=RGB(112,147,104),soft=RGB(246,227,202),paper=RGB(255,251,240);
HBRUSH creamBrush;
HFONT uiFont,editorFont;
bool sample=false;
constexpr int maxTextDip=14;
int textLimit(UINT dpi){return MulDiv(maxTextDip,dpi?dpi:96,96);}
int panelTextSize(int i,int size,int rw,int rh,UINT dpi){
 int x=MulDiv(size,rw,widths[i]),y=MulDiv(size,rh,heights[i]);
 return bound(x<y?x:y,1,textLimit(dpi));
}
HFONT typeface(int size,int weight=400){
 return CreateFont(-size,0,0,0,weight,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Microsoft YaHei UI");
}
void pill(HDC d,int x,int y,int w,int h,int radius,COLORREF color){
 auto pen=SelectObject(d,GetStockObject(NULL_PEN));auto brush=SelectObject(d,GetStockObject(DC_BRUSH));
 SetDCBrushColor(d,color);RoundRect(d,x,y,x+w+1,y+h+1,radius*2,radius*2);
 SelectObject(d,pen);SelectObject(d,brush);
}
void paw(HDC d,int x,int y,COLORREF c){
 // Four separate toes and a broad pad, in a 16 x 14 pixel grid.
 sprite(d,x,y,"....##....##..../...####..####.../...####..####.../....##....##..../"
              ".##..........##./####...##...####/####..####..####/.##..######..##./"
              "....########..../...##########.../..############../..############../"
              "...####..####.../....##....##....",1,c);
}
// Positions follow the panel, but each complete icon (including its frame)
// uses the same scale on both axes, up to the monitor's normal DPI.
struct PanelIcons {
 int panel,w,h,rw,rh,fit,scale;
 PanelIcons(int i,int width,int height,UINT dpi=active.dpi)
   :panel(i),w(widths[i]),h(heights[i]),rw(width),rh(height){
  fit=panelFit(i,rw,rh);
  scale=bound(fit,1,dpi?dpi:96);
 }
 int px(int v)const{return MulDiv(v,scale,96);}
 int X(int v)const{return MulDiv(v,rw,w);}
 int Y(int v)const{return MulDiv(v,rh,h);}
 RECT box(int x,int y,int a,int b)const{return {x,y,x+px(a),y+px(b)};}
 RECT centered(int cx,int cy,int a,int b)const{
  return box(X(cx)-px(a)/2,Y(cy)-px(b)/2,a,b);
 }
 RECT lockBox()const{
  return box(rw-px(31),panel==2?Y(19)-px(12):px(7),24,24);
 }
 bool lockAt(POINT p)const{
  RECT r=lockBox();InflateRect(&r,px(3),px(3));return PtInRect(&r,p);
 }
 template<class Draw> void paint(HDC d,RECT area,Draw draw)const{
  int state=SaveDC(d);
  if(!state)return;
  SetMapMode(d,MM_ANISOTROPIC);
  SetWindowExtEx(d,96,96,nullptr);SetViewportExtEx(d,scale,scale,nullptr);
  SetViewportOrgEx(d,area.left,area.top,nullptr);
  draw();
  RestoreDC(d,state);
 }
 void drawPaw(HDC d,RECT area,COLORREF c)const{
  paint(d,area,[&]{paw(d,0,0,c);});
 }
};
void deviceBadge(HDC d,int kind){
 pill(d,0,0,30,30,11,kind==0?blush:RGB(227,237,216));
 if(kind==0)sprite(d,8,6,"..###../.##.##./###.###/###.###/#######/#######/#######/.#####./..###..",2,terra);
 else if(kind==1)sprite(d,4,8,"###########/#.#.#.#.#.#/###########/#.#.#.#.#.#/###########/##.......##/###########",2,mint);
 else sprite(d,6,6,"...###.../..#...#../.#.....#./#.......#/#.......#/###...###/###...###/###...###/.##...##.",2,mint);
}
#include "tasks.h"
int rowHeight(){return 324/((first()+days()+6)/7);}
#include "calendar.h"
void drawPanel(HDC d,int i,int rw,int rh){
 int w=widths[i],h=heights[i];
 PanelIcons icons(i,rw,rh);
 // Match the window region even when the panel is very wide or tall.
 auto pad=[&](int v){return bound(icons.px(v),1,32767);};
 fill(d,0,0,rw,rh,edge);
 pill(d,pad(1),pad(1),rw-2*pad(1),rh-pad(3),pad(15),i==2?RGB(255,238,216):base);
 pill(d,pad(3),pad(3),rw-2*pad(3),rh-pad(7),pad(13),i==1?RGB(255,247,221):paper);
 if(i==2){
  pill(d,pad(4),pad(4),rw-2*pad(4),icons.Y(55)-pad(4),pad(12),blush);
  fill(d,pad(4),icons.Y(26),rw-2*pad(4),icons.Y(56)-icons.Y(26),blush);
 }
 if(w!=rw||h!=rh){
  SetMapMode(d,MM_ANISOTROPIC);SetWindowExtEx(d,w,h,0);SetViewportExtEx(d,rw,rh,0);
 }
 auto px=[&](int size){return panelTextSize(i,size,rw,rh,active.dpi);};
 HFONT font=typeface(px(15)),bold=typeface(px(16),700),small=typeface(px(13));
 auto prev=SelectObject(d,font);SetBkMode(d,TRANSPARENT);
 icons.paint(d,icons.lockBox(),[&]{
  pill(d,0,0,24,24,9,i==2?paper:blush);
  sprite(d,5,5,"..###../.#...#./.#...#./#######/###x###/###x###/#######",2,RGB(148,91,58));
 });
 W buf[128],p[MAX_PATH];
 if(arranging&&(locks&(1<<i))){
 label(d,L"已锁定 · 仅调整布局",12,0,w-24,h,mint,DT_SINGLELINE|DT_CENTER|DT_VCENTER);
 }else if(i==0){
 if(!devices.n){icons.drawPaw(d,icons.centered(27,29,16,14),gold);label(d,L"等待外设连接",46,10,230,38,mint);}
 for(int j=0;j<devices.n;j++){
 auto&a=devices.d[j];int y=14+j*36;COLORREF col=a.pct<=20?terra:sage;
 icons.paint(d,icons.centered(27,y+15,30,30),[&]{deviceBadge(d,a.kind);});
 label(d,a.name,50,y,116,30);
 if(a.receiverOnly){
   if(a.pct<0)wcscpy(buf,L"电量未知");
   else swprintf(buf,128,L"上报 %d%% · 未验证",a.pct);
   SelectObject(d,small);
   label(d,buf,158,y,126,30,terra,DT_SINGLELINE|DT_VCENTER|DT_RIGHT);
   SelectObject(d,font);
   continue;
 }
 icons.paint(d,icons.centered(205,y+15,68,12),[&]{
  for(int n=0;n<10;n++)pill(d,n*7,0,5,12,2,n*10<a.pct?col:soft);
 });
 if(a.pct<0)wcscpy(buf,L"未知");else swprintf(buf,128,L"%d%%",a.pct);
 SelectObject(d,small);label(d,buf,244,y,42,30,a.pct<=20&&a.pct>=0?terra:ink,DT_SINGLELINE|DT_VCENTER|DT_CENTER);SelectObject(d,font);
 }}
 else if(i==1){
 icons.paint(d,icons.box((rw-icons.px(72))/2,icons.px(2),72,12),[&]{
  for(int k=0;k<8;k++)fill(d,k*9,0,9,12,k%2?RGB(245,189,145):RGB(255,212,169));
 });
 icons.drawPaw(d,icons.box(rw-icons.px(34),rh-icons.px(27),16,14),RGB(221,166,112));
 if(sample)wcscpy(note,L"周末去野餐\r\n☑ 洗好水果\r\n☑ 带上相机\r\n☐ 买一束小雏菊");
 else{fileName(0,p);loadNote(p);}
 Tasks::draw(d,icons);
 }
 else if(i==2){
 icons.drawPaw(d,icons.centered(25,19,16,14),RGB(201,119,73));
 Calendar::header(d,bold,small,icons);
 Calendar::MonthStyles styles;
 if(sample){
  styles[3].fill=Calendar::colors[4];styles[5].fill=Calendar::colors[3];styles[8].fill=Calendar::colors[5];
  styles[14].fill=Calendar::colors[7];styles[16].fill=Calendar::colors[6];styles[22].fill=Calendar::colors[1];
  styles[25].schedule=Calendar::Schedule::Rest;styles[26].fill=Calendar::colors[5];
  styles[28].schedule=Calendar::Schedule::Work;styles[31].fill=Calendar::colors[0];
 }else Calendar::load(styles);
 SYSTEMTIME t;GetLocalTime(&t);int offset=first();
 SelectObject(d,small);
 for(int j=0;j<7;j++){W s[]={L"一二三四五六日"[j],0};label(d,s,7+j*72,35,72,20,Calendar::restDay(j)?terra:ink,DT_CENTER|DT_VCENTER|DT_SINGLELINE);}
 int pitch=rowHeight();
 HFONT restFont=Calendar::restTypeface(pitch,icons.fit);
 for(int k=0;k<((offset+days()+6)/7)*7;k++){
 int n=k-offset+1,x=7+k%7*72,y=60+k/7*pitch;
 bool current=n>=1&&n<=days();
 bool today=current&&year==t.wYear&&month==t.wMonth&&n==t.wDay;
 if(!current){icons.paint(d,icons.centered(x+35,y+(pitch-3)/2,5,5),[&]{pill(d,0,0,5,5,2,soft);});continue;}
 bool tinted=styles[n].fill!=CLR_INVALID,rest=styles[n].isRest(k%7);
 COLORREF bg=styles[n].background(k%7,today);
 COLORREF fg=tinted?Calendar::textOn(bg):ink;
 COLORREF accent=tinted&&Calendar::brightness(bg)<195?fg:terra;
 if(today)pill(d,x+1,y,69,pitch-3,8,RGB(205,106,55));
 if(today)pill(d,x+3,y+2,65,pitch-7,7,bg);
 else pill(d,x+1,y,69,pitch-3,8,bg);
 if(rest)Calendar::watermark(d,restFont,x,y,pitch,bg);
 SelectObject(d,today||rest?bold:font);
 swprintf(buf,128,L"%d",n);label(d,buf,x+8,y+2,44,22,rest||today?accent:fg);
 if(sample)wcscpy(note,n==3?L"开会":n==5?L"看电影":n==8?L"出差":n==14?L"小聚":n==16?L"生日":n==22?L"交稿":n==27?L"野餐":L"");
 else{fileName(n,p);loadNote(p);}
 for(W*q=note;*q;q++)if(*q==10||*q==13)*q=' ';
 if(today)icons.drawPaw(d,icons.centered(x+54,y+13,16,14),accent);
 else if(*note)icons.paint(d,icons.centered(x+58,y+12,6,6),[&]{pill(d,0,0,6,6,3,tinted?fg:sage);});
 SelectObject(d,small);label(d,note,x+7,y+22,56,pitch-26,fg);
 }
 DeleteObject(restFont);
 }
 SetMapMode(d,MM_TEXT);
 if(arranging){
 fill(d,0,0,rw,3,gold);fill(d,0,rh-3,rw,3,gold);
 fill(d,0,0,3,rh,gold);fill(d,rw-3,0,3,rh,gold);
 for(int k=0;k<3;k++)fill(d,rw-9-k*6,rh-9,5,5,terra);
 }
 SelectObject(d,prev);DeleteObject(font);DeleteObject(bold);DeleteObject(small);
}
void paint(HWND wnd,int i){
 PAINTSTRUCT ps;HDC dest=BeginPaint(wnd,&ps);RECT rc;GetClientRect(wnd,&rc);
 int rw=rc.right,rh=rc.bottom;
 if(dest&&rw>0&&rh>0){
  HDC d=CreateCompatibleDC(dest);
  HBITMAP bm=d?CreateCompatibleBitmap(dest,rw,rh):nullptr;
  auto old=bm?SelectObject(d,bm):nullptr;
  bool copied=false;
  if(old&&old!=HGDI_ERROR){
   drawPanel(d,i,rw,rh);
   copied=BitBlt(dest,0,0,rw,rh,d,0,0,SRCCOPY)!=FALSE;
   SelectObject(d,old);
  }
  if(bm)DeleteObject(bm);
  if(d)DeleteDC(d);
  if(!copied)drawPanel(dest,i,rw,rh);
 }
 EndPaint(wnd,&ps);
}
bool testPanelText(){
 HDC d=CreateCompatibleDC(nullptr);
 if(!d)return false;
 bool ok=true;
 for(int dpi=96;dpi<=192;dpi+=24){
  int limit=MulDiv(14,dpi,96);
  for(int i=0;i<3;i++){
   int w=MulDiv(widths[i],dpi,96),h=MulDiv(heights[i],dpi,96);
   ok&=panelTextSize(i,16,w*2,h*2,dpi)==limit;
   ok&=panelTextSize(i,13,w*2,h*2,dpi)==limit;
   ok&=panelTextSize(i,15,w/2,h*2,dpi)<limit;
   ok&=panelTextSize(i,15,w*2,h/2,dpi)<limit;
  }
  // Compare actual GDI measurements against an unscaled reference font.
  HFONT font=typeface(limit);auto old=SelectObject(d,font);
  RECT ref={0,0,400,100};
  const UINT flags=DT_CALCRECT|DT_SINGLELINE|DT_NOPREFIX;
  DrawText(d,L"备注 123",-1,&ref,flags);
  for(int x=1;x<=3;x++)for(int y=1;y<=3;y++){
   int saved=SaveDC(d);
   SetMapMode(d,MM_ANISOTROPIC);SetWindowExtEx(d,1,1,nullptr);SetViewportExtEx(d,x,y,nullptr);
   RECT r={0,0,400,100};
   drawTextPixels(d,L"备注 123",r,flags);
   ok&=ref.right>0&&ref.bottom>0&&labs(x*r.right-ref.right)<=x/2&&labs(y*r.bottom-ref.bottom)<=y/2;
   RestoreDC(d,saved);
  }
  SelectObject(d,old);DeleteObject(font);
 }
 DeleteDC(d);return ok;
}
bool testPanelIcons(){
 for(int dpi=96;dpi<=192;dpi+=24)for(int i=0;i<3;i++){
  int w=MulDiv(widths[i],dpi,96),h=MulDiv(heights[i],dpi,96);
  for(int x=1;x<=4;x++)for(int y=1;y<=4;y++){
   PanelIcons icons(i,w*x/2,h*y/2,dpi);
   int expected=x==1||y==1?dpi/2:dpi;
   if(abs(icons.scale-expected)>1)return false;
   RECT r=icons.lockBox();
   if(r.right-r.left!=r.bottom-r.top||r.right>icons.rw||r.top<0||
      !icons.lockAt({(r.left+r.right)/2,(r.top+r.bottom)/2})||
      icons.lockAt({r.left-icons.px(6),r.top}))return false;
   if(i==2){
    for(int j=0;j<5;j++){
     auto b=Calendar::nav[j];
     if(Calendar::navAt(icons,{icons.X(b.x+b.width/2),icons.Y(19)})!=j)return false;
    }
   }
  }
 }
 return true;
}
void preview(const W* args){
 bool paletteDemo=wcsstr(args,L"--palette")!=nullptr;
 int sx=wcsstr(args,L"--wide")||wcsstr(args,L"--large")?200:100;
 int sy=wcsstr(args,L"--tall")||wcsstr(args,L"--large")?200:100;
 if(wcsstr(args,L"--compact"))sx=sy=68;
 sample=true;devices.n=2;devices.d[0]={L"前行者 E7",100,0,{},true,true};devices.d[1]={L"FreeBuds Pro 2",60,2};heights[0]=96;
 if(wcsstr(args,L"--icons")){
  devices.d[2]={L"蓝牙键盘",80,1};devices.n=3;heights[0]=132;
 }
 int w=MulDiv(918,sx,100),h=MulDiv(450,sy,100);
 BITMAPINFO info={};info.bmiHeader={sizeof(BITMAPINFOHEADER),w,h,1,32,BI_RGB};
 void* data;HDC dst=CreateCompatibleDC(0);
 auto bm=CreateDIBSection(dst,&info,DIB_RGB_COLORS,&data,0,0);auto old=SelectObject(dst,bm);
 fill(dst,0,0,w,h,RGB(225,214,190));
 for(int i=0;i<3;i++){
 if(paletteDemo&&i!=2){
  int x=78,y=44+i*193;
  int state=SaveDC(dst);
  SetViewportOrgEx(dst,x,y,nullptr);
  auto clip=CreateRoundRectRgn(x,y,x+Calendar::pw+1,y+Calendar::ph+1,24,24);
  SelectClipRgn(dst,clip);
  Calendar::target={year,month,i==0?3:25};
  Calendar::targetRest=i==1;
  Calendar::current=i==0?Calendar::Style{Calendar::colors[4]}:Calendar::Style{CLR_INVALID,Calendar::Schedule::Rest};
  Calendar::drawPalette(dst,Calendar::pw,Calendar::ph);
  RestoreDC(dst,state);DeleteObject(clip);
  continue;
 }
 int x=i==2?370:30,y=i==0?96:i==1?212:30;
 if(i==0&&devices.n==3)y=60;
 x=MulDiv(x,sx,100);y=MulDiv(y,sy,100);
 int a=MulDiv(widths[i],sx,100),b=MulDiv(heights[i],sy,100);HDC src=CreateCompatibleDC(dst);
 auto b1=CreateCompatibleBitmap(dst,a,b);auto prev=SelectObject(src,b1);drawPanel(src,i,a,b);
 int radius=PanelIcons(i,a,b).px(32);
 auto clip=CreateRoundRectRgn(x,y,x+a+1,y+b+1,radius,radius);SelectClipRgn(dst,clip);
 BitBlt(dst,x,y,a,b,src,0,0,SRCCOPY);SelectClipRgn(dst,0);DeleteObject(clip);
 SelectObject(src,prev);DeleteObject(b1);DeleteDC(src);
 }
 GdiFlush();BITMAPFILEHEADER f={0x4d42,(DWORD)(54+4*w*h),0,0,54};
 auto out=_wfopen(L"check\\preview.bmp",L"wb");if(out){fwrite(&f,14,1,out);fwrite(&info.bmiHeader,40,1,out);fwrite(data,w*h*4,1,out);fclose(out);}
 SelectObject(dst,old);DeleteObject(bm);DeleteDC(dst);
}


