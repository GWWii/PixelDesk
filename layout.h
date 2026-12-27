#include <oleacc.h>
struct Placement { int x,y,w,h; }; // fractions of available travel, size in DIPs
Placement custom[3],before[3];
// Each component's left, top, width and height in 1/10000 of the work area.
// A negative width in a stored Placement means use this responsive preset.
constexpr Placement preset[]={{3271,8145,2500,1627},{3266,3968,2526,4097},{5823,3968,4047,5804}};
constexpr Placement usePreset={0,0,-1,0};
void restorePreset(){for(auto& p:custom)p=usePreset;}
int anchorIndex(int i){return custom[i].w<0?9:pos[i];}
RECT presetRect(int i,RECT area){
 auto p=preset[i];
 int w=area.right-area.left,h=area.bottom-area.top;
 int x=area.left+MulDiv(p.x,w,10000),y=area.top+MulDiv(p.y,h,10000);
 return {x,y,x+MulDiv(p.w,w,10000),y+MulDiv(p.h,h,10000)};
}
bool arranging=false;
int drag=-1;
bool sizing=false;
POINT origin;
RECT initial;
HWND iconList;
HWINEVENTHOOK watcher;
HRGN blocked;
int iconCount;
int bound(int v,int a,int b){return v<a?a:v>b?b:v;}
int panelFit(int i,int rw,int rh){
 int sx=MulDiv(rw,96,widths[i]),sy=MulDiv(rh,96,heights[i]);
 return bound(sx<sy?sx:sy,1,32767);
}
void loadPositions(){
 if(!GetPrivateProfileStruct(L"desk",L"positions3",custom,sizeof custom,ini)){
  Placement old[4]={};
  if(GetPrivateProfileStruct(L"desk",L"positions2",old,sizeof old,ini))memcpy(custom,old,sizeof custom);
  else for(int i=0;i<3;i++)custom[i]=readInt(names[i],-1)<0?usePreset:Placement{};
 }
}
bool persist(){
 return WritePrivateProfileStruct(L"desk",L"positions3",custom,sizeof custom,ini);
}
void CALLBACK changed(HWINEVENTHOOK,DWORD,HWND wnd,LONG,LONG,DWORD,DWORD){
 if(wnd==iconList)SetTimer(root,7,180,0);
}
void readIcons(){
 HWND view=FindWindowEx(host,0,L"SHELLDLL_DefView",0);
 HWND list=view?FindWindowEx(view,0,L"SysListView32",0):0;
 iconList=list;
 if(!list)return;
 HRGN region=CreateRectRgn(0,0,0,0);
 int total=0;
 if(IsWindowVisible(list)){
 IAccessible *acc=nullptr;
 if(FAILED(AccessibleObjectFromWindow(list,OBJID_CLIENT,IID_IAccessible,(void**)&acc))||!acc){DeleteObject(region);return;}
 long n=0;acc->get_accChildCount(&n);
 for(long j=1;j<=n;j++){
 VARIANT id={};id.vt=VT_I4;id.lVal=j;
 long x,y,w,h;
 if(acc->accLocation(&x,&y,&w,&h,id)!=S_OK||w<=0||h<=0)continue;
 HRGN one=CreateRectRgn(x-5,y-5,x+w+5,y+h+5);
 CombineRgn(region,region,one,RGN_OR);DeleteObject(one);total++;
 }
 acc->Release();
 }
 if(blocked)DeleteObject(blocked);
 blocked=region;iconCount=total;
}
void maskIcons(HWND wnd,RECT r,int panel=-1){
 int radius=panel<0?0:MulDiv(32,bound(panelFit(panel,r.right-r.left,r.bottom-r.top),1,active.dpi),96);
 HRGN cut=wnd==editor||arranging?CreateRectRgnIndirect(&r):CreateRoundRectRgn(r.left,r.top,r.right+1,r.bottom+1,radius,radius);
 if(blocked&&RectInRegion(blocked,&r))CombineRgn(cut,cut,blocked,RGN_DIFF);
 OffsetRgn(cut,-r.left,-r.top);
 if(!SetWindowRgn(wnd,cut,TRUE))DeleteObject(cut);
}
RECT placed[3];
void placePanel(int i,RECT r){
 POINT pt={r.left,r.top};
 if(host)ScreenToClient(host,&pt);
 SetWindowPos(pan[i],host?HWND_TOP:HWND_BOTTOM,pt.x,pt.y,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE);
 maskIcons(pan[i],r,i);placed[i]=r;
 ShowWindow(pan[i],SW_SHOWNOACTIVATE);
 InvalidateRect(pan[i],0,FALSE);
}
RECT fitPanel(RECT desired,HRGN busy){
 RECT work=active.area;
 int w=desired.right-desired.left,h=desired.bottom-desired.top;
 int x=bound(desired.left,work.left,work.right-w),y=bound(desired.top,work.top,work.bottom-h);
 RECT best={x,y,x+w,y+h};
 if(!RectInRegion(busy,&best))return best;
 long long distance=LLONG_MAX;
 int pitch=bound(active.dpi/8,8,32);
 for(int v=work.top;;v=bound(v+pitch,work.top,work.bottom-h)){
 for(int u=work.left;;u=bound(u+pitch,work.left,work.right-w)){
   RECT test={u,v,u+w,v+h};long long d=1LL*(u-x)*(u-x)+1LL*(v-y)*(v-y);
   if(d<distance&&!RectInRegion(busy,&test)){best=test;distance=d;}
   if(u>=work.right-w)break;
 }
 if(v>=work.bottom-h)break;
 }
 return best;
}
void layout(){
 if(drag>=0)return;
 count=0;active={};EnumDisplayMonitors(0,0,monitors,0);
 heights[0]=24+36*(devices.n?devices.n:1);
 RECT r=active.area;int w=r.right-r.left,h=r.bottom-r.top;
 HRGN busy=CreateRectRgn(0,0,0,0);
 if(blocked)CombineRgn(busy,blocked,0,RGN_COPY);
 int order[]={2,1,0};
 for(int i:order){
 if(!active.dpi||(!arranging&&(locks&(1<<i)))){ShowWindow(pan[i],SW_HIDE);continue;}
 int f=bound(active.dpi,48,480);
 if(w<f*920/96)f=w*96/920;
 if(h<f*610/96)f=h*96/610;
 f=bound(f,48,480);
 int a=widths[i]*f/96,b=heights[i]*f/96;
 Placement p=custom[i];
 bool manual=p.w>0;
 if(manual){a=MulDiv(p.w,active.dpi,96);b=MulDiv(p.h,active.dpi,96);}
 a=bound(a,1,w);b=bound(b,1,h);
 int x=r.left+(manual?MulDiv(w-a,p.x,10000):16+(w-a-32)*(pos[i]%3)/2);
 int y=r.top+(manual?MulDiv(h-b,p.y,10000):16+(h-b-32)*(pos[i]/3)/2);
 RECT want={x,y,x+a,y+b};
 if(p.w<0)want=presetRect(i,r);
 RECT actual=fitPanel(want,busy);
 placePanel(i,actual);
 HRGN used=CreateRectRgnIndirect(&actual);
 CombineRgn(busy,busy,used,RGN_OR);DeleteObject(used);
 }
 DeleteObject(busy);
}
void remember(int i,RECT v){
 RECT a=active.area;int w=v.right-v.left,h=v.bottom-v.top;
 custom[i]={MulDiv(v.left-a.left,10000,bound(a.right-a.left-w,1,100000)),
 MulDiv(v.top-a.top,10000,bound(a.bottom-a.top-h,1,100000)),
 MulDiv(w,96,active.dpi),MulDiv(h,96,active.dpi)};
}
void movePanel(int i,POINT cursor){
 RECT r=initial,a=active.area;
 int dx=cursor.x-origin.x,dy=cursor.y-origin.y;
 int w=r.right-r.left,h=r.bottom-r.top;
 if(sizing){
 int minw=MulDiv(i==2?350:216,active.dpi,96),minh=MulDiv(i==2?260:i==0?52:80,active.dpi,96);
 r.right=bound(r.right+dx,bound(r.left+minw,r.left,a.right),a.right);
 r.bottom=bound(r.bottom+dy,bound(r.top+minh,r.top,a.bottom),a.bottom);
 }else{
 OffsetRect(&r,bound(dx,a.left-r.left,a.right-r.right),bound(dy,a.top-r.top,a.bottom-r.bottom));
 }
 placePanel(i,r);
}
void endDrag(){
 if(drag<0)return;
 int i=drag;drag=-1;remember(i,placed[i]);ReleaseCapture();layout();
}
void cancelArrange(){
 drag=-1;ReleaseCapture();arranging=false;memcpy(custom,before,sizeof custom);layout();
}
