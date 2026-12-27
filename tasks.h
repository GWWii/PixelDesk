// Personal notes only. A checkbox is a Unicode character followed by a space
// at the start of a logical line. No sidecar file or per-item HWNDs.
namespace Tasks {
constexpr W emptyBox=L'\u2610',tickBox=L'\u2611';
constexpr int cap=16384;
constexpr UINT_PTR toolsId=109;
struct Target {RECT area;int index;};
Target hits[10];
int hitCount;
W painted[cap+1];

bool item(const W* s){
 return (s[0]==emptyBox||s[0]==tickBox)&&s[1]==L' ';
}
int startOf(const W* s,int i){
 while(i>0&&s[i-1]!=L'\n'&&s[i-1]!=L'\r')--i;
 return i;
}
int endOf(const W* s,int i){
 while(s[i]&&s[i]!=L'\r'&&s[i]!=L'\n')++i;
 return i;
}
int nextLine(const W* s,int i){
 if(s[i]==L'\r')++i;
 if(s[i]==L'\n')++i;
 return i;
}
int target(int x,int y){
 for(int j=0;j<hitCount;++j)if(PtInRect(&hits[j].area,POINT{x,y}))return hits[j].index;
 return -1;
}
void square(HDC d,int x,int y,bool done){
 pill(d,x,y,15,15,4,done?mint:RGB(167,119,77));
 if(!done)pill(d,x+1,y+1,13,13,3,paper);
 else sprite(d,x+3,y+4,"........#/.......##/......##./##...##../.##.##.../..###..../...#.....",1,paper);
}
void draw(HDC d,const PanelIcons& icons){
 int width=icons.w,height=icons.h;
 hitCount=0;
 if(!*note||(!wcsstr(note,L"\u2610 ")&&!wcsstr(note,L"\u2611 "))){
  label(d,*note?note:L"双击写下备注",20,27,width-55,height-39,*note?ink:RGB(146,107,78),DT_WORDBREAK|DT_END_ELLIPSIS);
  return;
 }
 wcscpy(painted,note);
 const int bottom=height-10;
 int y=19;
 for(int i=0;note[i]&&y+20<=bottom;){
  int end=endOf(note,i),next=nextLine(note,end);
  bool check=item(note+i),checked=check&&note[i]==tickBox;
  int left=20+(check?MulDiv(icons.px(23),width,icons.rw):0);
  W* content=note+i+(check?2:0);
  W saved=note[end];note[end]=0;
  RECT text={left,y,width-36,bottom};
  const UINT format=DT_NOPREFIX|DT_WORDBREAK|DT_EDITCONTROL;
  RECT measured=text;
  drawTextPixels(d,content,measured,format|DT_CALCRECT);
  int linesHeight=measured.bottom-measured.top;
  int step=bound(linesHeight+4,23,32767);
  if(linesHeight<21)text.top+=(21-linesHeight)/2;
  if(check&&hitCount<10){
   RECT r=icons.box(icons.X(20),icons.Y(y+10)-icons.px(15)/2,15,15);
   icons.paint(d,r,[&]{square(d,0,0,checked);});
   InflateRect(&r,icons.px(4),icons.px(3));
   hits[hitCount++]={r,i};
  }
  SetTextColor(d,checked?mint:ink);
  drawTextPixels(d,content,text,format|DT_END_ELLIPSIS);
  note[end]=saved;
  y+=step;
  if((note[next]&&y+20>bottom)||y-4>bottom){
   label(d,L"…",width-55,bottom-17,18,16,terra);
   break;
  }
  i=next;
 }
}
void toggleSaved(int i){
 fileName(0,path);loadNote(path);
 // Never apply an offset from a previous paint to changed text.
 if(!wcscmp(note,painted)&&i>=0&&i<(int)wcslen(note)&&item(note+i)){
  note[i]=note[i]==tickBox?emptyBox:tickBox;
  if(!storeNote())MessageBox(root,L"无法保存勾选状态，请检查目录的写入权限。",L"猫猫桌面",MB_ICONERROR);
 }
 InvalidateRect(pan[1],0,FALSE);UpdateWindow(pan[1]);
}
void replace(HWND h,int lo,int hi,const W* value,int a,int b){
 if(GetWindowTextLength(h)-(hi-lo)+(int)wcslen(value)>cap){MessageBeep(MB_ICONWARNING);return;}
 SendMessage(h,EM_SETSEL,lo,hi);SendMessage(h,EM_REPLACESEL,TRUE,(LPARAM)value);
 SendMessage(h,EM_SETSEL,a,b);SendMessage(h,EM_SCROLLCARET,0,0);
}
// Insert on the current line, or convert a selection of lines together.
void insert(HWND h){
 W text[cap+1];GetWindowText(h,text,cap+1);
 DWORD a=0,b=0;SendMessage(h,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
 int last=b;
 while(last>(int)a&&(text[last-1]==L'\r'||text[last-1]==L'\n'))--last;
 int lo=startOf(text,a),hi=endOf(text,last);
 bool remove=true;
 for(int p=lo;;){
  if(!item(text+p))remove=false;
  int e=endOf(text,p);if(e>=hi)break;p=nextLine(text,e);
 }
 W out[cap+1];int len=0;
 for(int p=lo;;){
  int e=endOf(text,p),next=e>=hi?e:nextLine(text,e);
  int from=p+(remove?2:0);
  bool add=!remove&&!item(text+p);
  if(len+next-from+2*add>cap){MessageBeep(MB_ICONWARNING);return;}
  if(add){out[len++]=emptyBox;out[len++]=L' ';}
  memcpy(out+len,text+from,(next-from)*sizeof(W));len+=next-from;
  if(e>=hi)break;
  p=next;
 }
 out[len]=0;
 int caret=bound((int)a+len-(hi-lo),lo,lo+len);
 replace(h,lo,hi,out,a==b?caret:lo,a==b?caret:lo+len);
}
bool enter(HWND h){
 W text[cap+1];GetWindowText(h,text,cap+1);
 DWORD a=0,b=0;SendMessage(h,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
 int lo=startOf(text,a);
 if(a!=b||!item(text+lo)||a<lo+2)return false;
 if(endOf(text,lo)==lo+2)replace(h,lo,lo+2,L"",lo,lo);
 else replace(h,a,a,L"\r\n\u2610 ",a+4,a+4);
 return true;
}
bool checkInEditor(HWND h,LPARAM point){
 int x=(short)LOWORD(point),y=(short)HIWORD(point);
 W text[cap+1];int count=GetWindowText(h,text,cap+1);
 int index=LOWORD(SendMessage(h,EM_CHARFROMPOS,0,point));
 if(index>count)return false;
 int lo=startOf(text,index);
 if(!item(text+lo))return false;
 LRESULT pt=SendMessage(h,EM_POSFROMCHAR,lo,0);
 if(pt==-1)return false;
 int px=(short)LOWORD(pt),py=(short)HIWORD(pt);
 HDC dc=GetDC(h);
 auto old=SelectObject(dc,(HFONT)SendMessage(h,WM_GETFONT,0,0));
 SIZE glyph={};GetTextExtentPoint32(dc,text+lo,1,&glyph);
 SelectObject(dc,old);ReleaseDC(h,dc);
 if(x<px-2||x>=px+glyph.cx+2||y<py||y>=py+glyph.cy)return false;
 W val[]={text[lo]==tickBox?emptyBox:tickBox,0};
 DWORD a,b;SendMessage(h,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
 replace(h,lo,lo+1,val,a,b);
 return true;
}
LRESULT CALLBACK toolbar(HWND h,UINT m,WPARAM w,LPARAM l){
 if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
 if(m==WM_LBUTTONDOWN){
  if(LOWORD(l)<113)insert(GetParent(h));
  return 0;
 }
 if(m==WM_SETCURSOR){
  POINT p;GetCursorPos(&p);ScreenToClient(h,&p);
  SetCursor(LoadCursor(0,p.x<113?IDC_HAND:IDC_ARROW));return TRUE;
 }
 if(m==WM_PAINT){
  PAINTSTRUCT ps;HDC d=BeginPaint(h,&ps);RECT r;GetClientRect(h,&r);
  FillRect(d,&r,creamBrush);SetBkMode(d,TRANSPARENT);
  auto prev=SelectObject(d,uiFont);
  pill(d,4,3,107,25,8,blush);square(d,12,8,true);
  label(d,L"复选框",38,2,72,26,ink);
  if(r.right>185)label(d,L"Ctrl + K",121,2,r.right-125,26,mint);
  SelectObject(d,prev);EndPaint(h,&ps);return 0;
 }
 return DefWindowProc(h,m,w,l);
}
void addToolbar(HWND h){
 RECT r;GetClientRect(h,&r);
 CreateWindow(L"NoteTools",L"复选框",WS_CHILD|WS_VISIBLE,0,0,r.right,31,h,(HMENU)toolsId,GetModuleHandle(0),0);
 r.left+=6;r.top+=33;r.right-=4;r.bottom-=1;
 SendMessage(h,EM_SETRECT,0,(LPARAM)&r);
}
bool tests(){
 wcscpy(note,L"标题\r\n\u2610 吃饭\r\n\u2611 散步");
 return !item(note)&&item(note+4)&&item(note+10)&&startOf(note,7)==4&&
  endOf(note,4)==8&&nextLine(note,8)==10&&!item(L"☐普通文字")&&!item(L"○ 普通文字");
}
}
