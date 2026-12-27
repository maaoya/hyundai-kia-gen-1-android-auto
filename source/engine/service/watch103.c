/* i40 Maps variant, 2026-12-27, GPL-3.0. Debug version only (build_service.py -DMAPLOG): why does the player end?
 * The player runs under the debugging functions of Windows CE, and everything about its run goes to MAPLOG.TXT next to this program:
 *  - before the start: the radio's picture memory (device MEM1:), free memory;
 *  - what the phone sends: codec configuration as it came, sizes and kinds of the first pictures;
 *  - what the decoder says (its messages normally go to a serial port nobody has);
 *  - a crash: where, with registers and the way there. The player is then ended here, so there is no "Application Error" window;
 *  - the player's own report.
 * Nothing is written while a picture is on the screen. The setup program copies the file to the USB stick ("Save log"). */
HANDLE CreateThread(void*,DWORD,DWORD(*)(void*),void*,DWORD,DWORD*);HANDLE CreateEventW(void*,BOOL,BOOL,const WCHAR*);BOOL EventModify(HANDLE,DWORD);
BOOL WaitForDebugEvent(void*,DWORD);BOOL ContinueDebugEvent(DWORD,DWORD,DWORD);BOOL ReadProcessMemory(HANDLE,const void*,void*,DWORD,DWORD*);
BOOL GetThreadContext(HANDLE,void*);HANDLE OpenThread(DWORD,BOOL,DWORD);void GlobalMemoryStatus(void*);
#define WL_MAX 60000
#define WL_FILE 600000UL            /* a longer file is put aside once and a new one begun */
#define WL_PICS 24
static char wl[WL_MAX+400];static DWORD wl_n,wl_t0,wl_runs;static BOOL wl_cut;
static BYTE wl_cfg[96];static DWORD wl_cfg_n,wl_cfg_len;static struct{DWORD ms,n;BYTE kind[6];}wl_pic[WL_PICS];static DWORD wl_pics;
static HANDLE wt_ready,wt_done;static WCHAR wt_exe[MAX_PATH],wt_cmd[16];static BOOL wt_ok,wt_crashed,wt_on;static DWORD wt_err;

static void w8(const char*s){while(*s){if(wl_n>=WL_MAX){wl_cut=TRUE;return;}wl[wl_n++]=*s++;}}
static void w16(const WCHAR*s,DWORD max){while(*s&&max--){if(wl_n>=WL_MAX){wl_cut=TRUE;return;}wl[wl_n++]=*s<127?(char)*s:'?';s++;}}
static void wd(DWORD v){char t[12];int i=11;t[11]=0;do{t[--i]=(char)('0'+v%10);v/=10;}while(v);w8(t+i);}
static void wx(DWORD v,int digits){char t[9];int i;for(i=0;i<digits;i++)t[i]="0123456789abcdef"[v>>(4*(digits-1-i))&15];t[digits]=0;w8(t);}
static void wt(void){w8("\r\n");wd(GetTickCount()-wl_t0);w8(" ms  ");}

/* ---- the radio's picture memory: the decoder needs areas 0 and 1 completely ---- */
typedef struct{DWORD block,va,pa,size,flags,region,a,b;}POOLREQ;
static DWORD pool_total(HANDLE h,DWORD r){POOLREQ p;DWORD v=0,k=0;memset(&p,0,sizeof(p));p.region=r;DeviceIoControl(h,0x22040C,&p,sizeof(p),&v,4,&k,NULL);return v;}
static BOOL pool_try(HANDLE h,DWORD r,DWORD size){   /* taken without an address in our memory (flag 2), and given back at once */
 POOLREQ p;DWORD k=0;memset(&p,0,sizeof(p));p.region=r;p.size=size;p.flags=2;
 if(!DeviceIoControl(h,0x220404,&p,sizeof(p),NULL,0,&k,NULL)||!p.block)return FALSE;
 DeviceIoControl(h,0x220408,&p,sizeof(p),NULL,0,&k,NULL);return TRUE;
}
static void pool_look(void){
 HANDLE h=CreateFileW(L"MEM1:",GENERIC_READ|GENERIC_WRITE,0,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);DWORD r,v,k,m[8];
 if(h==INVALID_HANDLE_VALUE){w8("\r\npicture memory: cannot be opened, error ");wd(GetLastError());return;}
 for(r=0;r<6;r++){
  if(!(v=pool_total(h,r)))continue;
  w8("\r\npicture memory area ");wd(r);w8(": ");wd(v>>10);w8(" KB, ");
  if(pool_try(h,r,v)){w8("free");continue;}
  for(k=15;k&&!pool_try(h,r,v/16*k);k--);
  w8("IN USE, largest free piece about ");wd((v>>14)*k);w8(" KB");
 }
 CloseHandle(h);memset(m,0,sizeof(m));m[0]=32;GlobalMemoryStatus(m);w8("\r\nprogram memory free: ");wd(m[3]>>10);w8(" of ");wd(m[2]>>10);w8(" KB");
}

/* ---- what the phone sends ---- */
static void watch_config(const BYTE*p,DWORD n){wl_cfg_n=n<sizeof(wl_cfg)?n:sizeof(wl_cfg);wl_cfg_len=n;memcpy(wl_cfg,p,wl_cfg_n);}
static void watch_picture(const BYTE*p,DWORD n){
 DWORD i,k=0;if(wl_pics>=WL_PICS)return;
 wl_pic[wl_pics].ms=GetTickCount()-wl_t0;wl_pic[wl_pics].n=n;memset(wl_pic[wl_pics].kind,0,6);
 for(i=0;i+3<n&&k<6;i++)if(!p[i]&&!p[i+1]&&p[i+2]==1){wl_pic[wl_pics].kind[k++]=p[i+3];if((p[i+3]&31)==7&&!wl_cfg_n)watch_config(p,n<96?n:96);i+=3;}
 wl_pics++;
}

/* ---- the debugger ---- */
typedef struct{DWORD code,pid,tid,u[24];}DBG_EVENT;                       /* DEBUG_EVENT; u = the part that depends on the kind */
#define CTX_WORDS 256
static DWORD wt_mod[40],wt_mods;
static BOOL wt_peek(DWORD at,void*to,DWORD n){DWORD k=0;return ReadProcessMemory(live_pi.hProcess,(const void*)at,to,n,&k)&&k==n;}
static void wt_where(DWORD a){DWORD i,b=0;for(i=0;i<wt_mods;i++)if(wt_mod[i]<=a&&wt_mod[i]>b)b=wt_mod[i];wx(a,8);if(b&&a-b<0x400000){w8(" (");wx(b,8);w8("+");wx(a-b,6);w8(")");}}
static void wt_crash(const DBG_EVENT*e){
 static DWORD c[CTX_WORDS],s[512];static const char*const reg[32]={"0","at","v0","v1","a0","a1","a2","a3","t0","t1","t2","t3","t4","t5","t6","t7","s0","s1","s2","s3","s4","s5","s6","s7","t8","t9","k0","k1","gp","sp","s8","ra"};
 HANDLE h;DWORD i,n;
 h=OpenThread(0x1FFFFF,FALSE,e->tid);if(!h)h=(HANDLE)e->tid;
 memset(c,0,sizeof(c));c[73]=0x00010007UL;                               /* CONTEXT of MIPS II: 4 + 32 float + 32 registers from word 36, lo, hi, 3 status words from 68, flags in word 73 */
 if(!GetThreadContext(h,c)){w8("\r\n registers: not available, error ");wd(GetLastError());return;}
 for(i=0;i<32;i++){if(i%8==0)w8("\r\n ");w8(" ");w8(reg[i]);w8("=");wx(c[36+i],8);}
 w8("\r\n  return address ");wt_where(c[36+31]);w8("\r\n  the way there (addresses on the stack):");
 for(i=n=0;i<512;i+=16)if(!wt_peek(c[36+29]+i*4,s+i,64))break;
 for(DWORD k=0;k<i&&n<48;k++){DWORD v=s[k],j,b=0;if(v&3)continue;for(j=0;j<wt_mods;j++)if(v>wt_mod[j]&&v-wt_mod[j]<0x140000&&wt_mod[j]>b)b=wt_mod[j];if(!b&&!(v>=0x11000&&v<0x20000))continue;if(n%4==0)w8("\r\n  ");n++;w8(" ");if(b)wt_where(v);else wx(v,8);}
}
static void wt_say(const DBG_EVENT*e){                                      /* a message of the decoder or the player */
 static WCHAR t[512];static char last[48];static DWORD again;DWORD n=e->u[1]>>16,k;BOOL wide=(e->u[1]&0xffff)!=0;char*a=(char*)t;
 if(n>500)n=500;
 for(k=0;k<n*(wide?2:1);k+=2)if(!wt_peek(e->u[0]+k,(BYTE*)t+k,2))break;
 if(wide)t[k/2]=0;else a[k]=0;
 if(!k)return;
 {char s[48];DWORD i;for(i=0;i<47;i++){WCHAR c=wide?t[i]:(WCHAR)(BYTE)a[i];s[i]=(char)c;if(!c)break;}s[47]=0;
  i=0;while(i<47&&s[i]==last[i]&&s[i])i++;
  if(i>=40&&again++>=3)return;                                              /* the same message many times */
  if(i<40){if(again>3){w8("\r\n      (");wd(again-3);w8(" more like this)");}again=0;}
  memcpy(last,s,48);}
 wt();w8("says: ");
 for(k=0;;k++){WCHAR c=wide?t[k]:(WCHAR)(BYTE)a[k];char o[2]={0,0};if(!c)break;if(c=='\r'||c=='\n')continue;o[0]=c<127&&c>31?(char)c:'?';w8(o);}
}
static DWORD wt_run(void*arg){
 DBG_EVENT e;DWORD how,chances=0;(void)arg;
 wt_on=TRUE;wt_ok=CreateProcessW(wt_exe,wt_cmd,NULL,NULL,FALSE,2/*DEBUG_ONLY_THIS_PROCESS*/,NULL,NULL,NULL,&live_pi);
 if(!wt_ok){wt_err=GetLastError();w8("\r\nnot possible as a debugger, error ");wd(wt_err);wt_on=FALSE;wt_ok=CreateProcessW(wt_exe,wt_cmd,NULL,NULL,FALSE,0,NULL,NULL,NULL,&live_pi);wt_err=GetLastError();}
 EventModify(wt_ready,3);
 while(wt_ok&&wt_on){
  memset(&e,0,sizeof(e));if(!WaitForDebugEvent(&e,500)){if(WaitForSingleObject(live_pi.hProcess,0)==WAIT_OBJECT_0)break;continue;}
  how=0x00010002UL;                                                        /* DBG_CONTINUE */
  switch(e.code){
  case 1:                                                                  /* exception: record of 20 words, then 1 = first chance */
   if(e.u[0]==0x80000003UL)break;                                         /* the breakpoint at the start */
   how=0x80010001UL;                                                       /* not handled by us */
   if(e.u[20]&&++chances>12)break;
   wt();w8(e.u[20]?"exception (the program may handle it) ":"### CRASH ");wx(e.u[0],8);w8(" at ");wt_where(e.u[3]);if(e.u[20]){w8(e.u[5]?" writing ":" reading ");wx(e.u[6],8);}w8(", thread ");wx(e.tid,8);
   if(!e.u[20]){wt_crash(&e);wt_crashed=TRUE;TerminateProcess(live_pi.hProcess,0xC0000005UL);}
   break;
  case 2:wt();w8("thread ");wx(e.tid,8);w8(" starts at ");wt_where(e.u[2]);break;
  case 3:wt();w8("program loaded, main thread ");wx(e.tid,8);break;
  case 4:wt();w8("thread ");wx(e.tid,8);w8(" ends");break;
  case 6:{static WCHAR name[64];DWORD at=0,k=0;if(wt_mods<40)wt_mod[wt_mods++]=e.u[1];wt();w8("loads ");wx(e.u[1],8);w8(" ");
   if(e.u[4]){for(k=0;k<32&&wt_peek(e.u[4]+4*k,(DWORD*)name+k,4);k++){}name[2*k<63?2*k:63]=0;if(name[0]&&!name[1]&&wt_peek(e.u[4],&at,4)){for(k=0;k<32&&wt_peek(at+4*k,(DWORD*)name+k,4);k++){}name[2*k<63?2*k:63]=0;}w16(name,63);}
   break;}
  case 8:wt_say(&e);break;
  }
  if(e.code==5){wt();w8("program ended, code ");wx(e.u[0],8);ContinueDebugEvent(e.pid,e.tid,how);break;}
  ContinueDebugEvent(e.pid,e.tid,how);
 }
 EventModify(wt_done,3);return 0;
}
/* In place of CreateProcessW in live_start(). */
static BOOL watch_start(const WCHAR*exe,const WCHAR*cmd){
 HANDLE t;SYSTEMTIME now;
 if(!wt_ready){wt_ready=CreateEventW(NULL,FALSE,FALSE,NULL);wt_done=CreateEventW(NULL,TRUE,FALSE,NULL);}
 EventModify(wt_done,2);wl_t0=GetTickCount();wl_n=wl_pics=wt_mods=0;wl_cut=wt_crashed=FALSE;cp(wt_exe,exe);cp(wt_cmd,cmd);
 GetSystemTime(&now);w8("\r\n\r\n==================== map start ");wd(++wl_runs);w8(" since the radio is on, radio clock ");wd(now.wYear);w8("-");wd(now.wMonth);w8("-");wd(now.wDay);w8(" ");wd(now.wHour);w8(":");wd(now.wMinute);w8(":");wd(now.wSecond);w8(", running for ms ");wd(wl_t0);
 pool_look();
 t=CreateThread(NULL,0,wt_run,NULL,0,NULL);if(!t){w8("\r\nno thread for the debugger");EventModify(wt_done,3);return CreateProcessW(exe,cmd,NULL,NULL,FALSE,0,NULL,NULL,NULL,&live_pi);}
 CloseHandle(t);WaitForSingleObject(wt_ready,0xFFFFFFFFUL);if(!wt_ok)SetLastError(wt_err);return wt_ok;
}
/* The player is gone (car_player_release): write everything down. */
static void watch_end(DWORD code){
 WCHAR p[MAX_PATH],q[MAX_PATH];HANDLE h;DWORD i,k,n=0;static WCHAR t[2048];
 if(WaitForSingleObject(wt_done,2000)!=WAIT_OBJECT_0)w8("\r\n(the debugger has not finished)");
 w8("\r\nPLAYER ENDED: code ");wx(code,8);w8(", ran ms ");wd(GetTickCount()-wl_t0);w8(wt_crashed?", CRASHED":", no crash");
 w8("\r\n pictures given to it ");wd(live->au_written);w8(", taken ");wd(live->au_fed);w8(", refused by the decoder ");wd(live->au_fail);w8(", dropped ");wd(live->au_dropped);w8(", closed because (1 no ring, 2 session over, 3 session silent, 4 decoder refused, 5 corner held, 6 hidden) ");wd(live->closed_by);
 w8(", picture wanted now ");wd(ctl->want_visible);w8(", 30 a second ");wd(ctl->video_30);
 w8("\r\nPHONE'S CODEC CONFIGURATION, ");wd(wl_cfg_len);w8(" bytes as they came: ");for(i=0;i<wl_cfg_n;i++)wx(wl_cfg[i],2);
 for(i=0;i+6<wl_cfg_n;i++)if(!wl_cfg[i]&&!wl_cfg[i+1]&&wl_cfg[i+2]==1&&(wl_cfg[i+3]&31)==7){w8("\r\n profile ");wd(wl_cfg[i+4]);w8(" (66 baseline, 77 main, 100 high), level ");wd(wl_cfg[i+6]);w8(" (the decoder takes up to 31; higher ones are changed to 30)");}
 w8("\r\nfirst pictures (ms, bytes, kinds):");for(i=0;i<wl_pics;i++){w8("  ");wd(wl_pic[i].ms);w8(",");wd(wl_pic[i].n);for(k=0;k<6&&wl_pic[i].kind[k];k++){w8(k?"-":",");wx(wl_pic[i].kind[k],2);}}
 w8("\r\nafterwards:");pool_look();
 w8("\r\n----- the player's own report -----\r\n");sibling(p,L"HyundaiPlay103-report.txt");
 h=CreateFileW(p,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,0,NULL);
 if(h==INVALID_HANDLE_VALUE)w8("(missing)");
 else{while(ReadFile(h,t,sizeof(t)-2,&n,NULL)&&n){t[n/2]=0;for(i=0;i<n/2;i++)if(t[i]!=0xfeff&&t[i]!='\r'){WCHAR c[2]={t[i],0};if(t[i]=='\n')w8("\r\n");else w16(c,1);}}CloseHandle(h);}
 if(wl_cut){wl_n=WL_MAX;wl_cut=FALSE;memcpy(wl+wl_n,"\r\n(cut: too long)",17);wl_n+=17;}
 sibling(p,L"MAPLOG.TXT");h=CreateFileW(p,GENERIC_WRITE,FILE_SHARE_READ,NULL,4/*OPEN_ALWAYS*/,FILE_ATTRIBUTE_NORMAL,NULL);
 if(h!=INVALID_HANDLE_VALUE&&GetFileSize(h,NULL)>WL_FILE){CloseHandle(h);sibling(q,L"MAPLOG-OLD.TXT");DeleteFileW(q);MoveFileW(p,q);h=CreateFileW(p,GENERIC_WRITE,FILE_SHARE_READ,NULL,4,FILE_ATTRIBUTE_NORMAL,NULL);}
 if(h!=INVALID_HANDLE_VALUE){SetFilePointer(h,0,NULL,FILE_END);WriteFile(h,wl,wl_n,&n,NULL);FlushFileBuffers(h);CloseHandle(h);}
 wl_n=0;
}
