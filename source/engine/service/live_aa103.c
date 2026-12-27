/* i40 Maps variant, changed 2026-12-27 from Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0, (C) kvonloraque): see README.txt */
/* Picture and touch between the session and the player. Included at the end of aa103.c. The player (HyundaiPlay103.exe
 * "live 1 car", unmodified) is fed through the shared ring of live103.h:
 *  - every picture goes in as soon as it is complete (codec config in front, SPS level at most 3.0, start at the first IDR);
 *  - touches come back and go to the phone as InputEventIndication (channel 1). */
static HANDLE live_map;static LIVE*live;static PROCESS_INFORMATION live_pi;
static DWORD live_put_fail,live_au_in;
static DWORD live_touch_fail,live_play_exit=0xffffffffUL,keys_sent;
static BYTE live_cfg[1024];static DWORD live_cfg_len;

static DWORD pv64(BYTE*o,DWORD p,DWORD lo,DWORD hi){
 do{BYTE b=(BYTE)(lo&0x7f);lo=(lo>>7)|(hi<<25);hi>>=7;if(lo||hi)b|=0x80;o[p++]=b;}while(lo||hi);return p;
}
static void mul64(DWORD a,DWORD b,DWORD*lo,DWORD*hi){
 DWORD al=a&0xffff,ah=a>>16,bl=b&0xffff,bh=b>>16,ll=al*bl,lh=al*bh,hl=ah*bl,hh=ah*bh,mid;
 mid=(ll>>16)+(lh&0xffff)+(hl&0xffff);*lo=(ll&0xffff)|(mid<<16);*hi=hh+(lh>>16)+(hl>>16)+(mid>>16);
}
/* 1 = key frame. An SPS level above 3.0 becomes 3.0 on the way: the radio's decoder freezes on 3.1 and refuses the first picture of
 * everything higher, and it would set aside more memory than it has. The picture itself (800x480) fits into 3.0. */
static DWORD live_scan(BYTE*p,DWORD n){
 DWORD i,t;
 for(i=0;i+3<n;i++){
  if(p[i]||p[i+1]||p[i+2]!=1)continue;
  t=p[i+3]&0x1f;
  if(t==7&&i+6<n&&p[i+6]>30)p[i+6]=30;
  if(t==5)return 1;
  if(t==1)return 0;
  i+=3;
 }
 return 0;
}
#ifdef MAPLOG
#include "watch103.c"
#endif
static void live_config(const BYTE*p,DWORD n){
#ifdef MAPLOG
 watch_config(p,n);
#endif
 if(n<=sizeof(live_cfg)){mcopy(live_cfg,p,n);live_cfg_len=n;live_scan(live_cfg,n);}}
static DWORD live_waiting(void){return live?live->vw-live->vr:0;}        /* picture bytes the player has not taken yet */
static DWORD live_behind(void){return live&&live_started?live->au_written-live->au_fed-live->au_fail:0;}   /* the same in pictures */
/* live_put() of live103.h without its byte loop and without a copy in between. FALSE when the ring is full. */
static BOOL live_write(const BYTE*p,DWORD n,DWORD flags){
 DWORD c=live_cfg_len,total=c+n,need=live_pad(total),pos=live->vw%LIVE_VIDEO_BYTES,tail=LIVE_VIDEO_BYTES-pos,used=live->vw-live->vr;BYTE*d;
 if(need>LIVE_VIDEO_BYTES/2)return FALSE;
 if(tail<need){
  if(used+tail+need>LIVE_VIDEO_BYTES)return FALSE;
  *(volatile DWORD*)(live->video+pos)=LIVE_WRAP;live->vw+=tail;pos=0;used+=tail;
 }else if(used+need>LIVE_VIDEO_BYTES)return FALSE;
 d=live->video+pos;((DWORD*)d)[0]=total;((DWORD*)d)[1]=flags;
 if(c)memcpy(d+8,live_cfg,c);
 memcpy(d+8+c,p,n);
 if(used+need>live->fill_max)live->fill_max=used+need;
 if(total>live->au_bytes_max)live->au_bytes_max=total;
 __asm__ __volatile__("":::"memory");                                     /* position published after the data */
 live->vw+=need;live->au_written++;return TRUE;
}
static void live_au(BYTE*p,DWORD n){
 DWORD idr;
 if(!live||!n)return;
 live_au_in++;
#ifdef MAPLOG
 watch_picture(p,n);
#endif
 idr=live_scan(p,n);
 if(!live_idr_seen){if(!idr)return;live_idr_seen=1;}
 if(live_need_idr){if(!idr){live->au_dropped++;return;}live_need_idr=0;}
 if(live_cfg_len+n<=AA_MAX_AU&&live_write(p,n,idr))live_cfg_len=0;
 else{live->au_dropped++;live_put_fail++;live_need_idr=1;}
}
static BOOL live_start(void){
 WCHAR exe[MAX_PATH],rep[MAX_PATH],cmd[16];
 live_map=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(LIVE),LIVE_MAP_NAME);
 if(!live_map){field(L"Live mapping error: ",GetLastError());return FALSE;}
 live=(LIVE*)MapViewOfFile(live_map,FILE_MAP_WRITE,0,0,0);
 if(!live){field(L"Live view error: ",GetLastError());CloseHandle(live_map);live_map=NULL;return FALSE;}
 memset(live,0,sizeof(LIVE)-LIVE_VIDEO_BYTES);
 live->version=LIVE_VERSION;live->geometry=live_geom;live->size=sizeof(LIVE);live->diag_state=1;live->diag_beat=GetTickCount();
 live->magic=LIVE_MAGIC;
 sibling(exe,L"HyundaiPlay103.exe");sibling(rep,L"HyundaiPlay103-report.txt");DeleteFileW(rep);
 cp(cmd,L"live 1 car");
 live_pi.hProcess=live_pi.hThread=NULL;
#ifdef MAPLOG
 live_started=watch_start(exe,cmd);
#else
 live_started=CreateProcessW(exe,cmd,NULL,NULL,FALSE,0,NULL,NULL,NULL,&live_pi);
#endif
 add(L"Player started: ");dec(live_started);field(L", ms ",GetTickCount()-aa_t0);if(!live_started)field(L"Player start error: ",GetLastError());
 checkpoint();return live_started;
}
/* Jitter filter: the radio's touch panel wobbles a few pixels while the finger rests. Android turns a tap whose pointer moves
 * beyond its touch slop (~7 px at 140 dpi) into a scroll, so buttons never fire while dragging the map still works. Moves
 * within TL_SLOP of the press point are held back until the finger really moves; a release without real movement is sent at
 * the press point. */
#define TL_SLOP 10
static DWORD tl_down,tl_dx,tl_dy,tl_moved,tl_jitter,tl_taps,tl_lag_max;
static DWORD tl_absd(DWORD a,DWORD b){return a>b?a-b:b-a;}
static void live_send_touch(DWORD action,DWORD x,DWORD y,DWORD tick){
 BYTE o[48],c[24],l[16];DWORD nl,nc,p,lo,hi,lag;
 nl=pf(l,0,1,x);nl=pf(l,nl,2,y);nl=pf(l,nl,3,0);                  /* TouchLocation x, y, pointer 0 */
 nc=pm(c,0,1,l,nl);nc=pf(c,nc,2,0);nc=pf(c,nc,3,action);          /* TouchEvent: location, action index, action */
 mul64(tick,1000000UL,&lo,&hi);                                     /* timestamp in ns */
 o[0]=0x08;p=pv64(o,1,lo,hi);p=pm(o,p,3,c,nc);                   /* field 1 timestamp (varint), 3 touch_event */
 if(sess_send(1,0,0x8001,o,p))live_touch_sent++;else live_touch_fail++;
 lag=GetTickCount()-tick;if(lag>tl_lag_max&&lag<0x7fffffffUL)tl_lag_max=lag;
}
/* A button of the head unit, pressed and released. */
static void live_send_key(DWORD code){
 BYTE o[48],c[24],l[16];DWORD nl,nc,p,lo,hi,down,now=GetTickCount();
 if(!(open_mask&2))return;
 for(down=2;down--;){
  nl=pf(l,0,1,code);nl=pf(l,nl,2,down);nl=pf(l,nl,3,0);nl=pf(l,nl,4,0);   /* ButtonEvent: scan_code, is_pressed, meta, long_press */
  nc=pm(c,0,1,l,nl);mul64(now+(down?0:40),1000000UL,&lo,&hi);
  o[0]=0x08;p=pv64(o,1,lo,hi);p=pm(o,p,4,c,nc);                  /* field 4 button_event */
  if(!sess_send(1,0,0x8001,o,p))return;
 }
 keys_sent++;
}
/* Every session loop: heartbeat and touches from the player to the phone. */
static void live_pump(void){
 LIVE_TOUCH t,m;BOOL held=FALSE;
 if(!live)return;
 live->diag_beat=GetTickCount();
 while(live_touch_get(live,&t)){
  if(!(open_mask&2)){live_touch_fail++;continue;}
  if(t.action==0){tl_down=1;tl_dx=t.x;tl_dy=t.y;tl_moved=0;}
  else if(t.action==2&&tl_down&&!tl_moved){
   if(tl_absd(t.x,tl_dx)<TL_SLOP&&tl_absd(t.y,tl_dy)<TL_SLOP){tl_jitter++;continue;}
   tl_moved=1;
  }else if(t.action==1&&tl_down){
   tl_down=0;
   if(!tl_moved){tl_taps++;if(tl_absd(t.x,tl_dx)<TL_SLOP&&tl_absd(t.y,tl_dy)<TL_SLOP){t.x=tl_dx;t.y=tl_dy;}}
  }
  if(t.action==2){m=t;held=TRUE;continue;}                         /* several movements waiting: only the newest position counts */
  if(held){live_send_touch(2,m.x,m.y,m.tick);held=FALSE;}
  live_send_touch(t.action,t.x,t.y,t.tick);
 }
 if(held)live_send_touch(2,m.x,m.y,m.tick);
}
static void live_touch_report(void){
 field(L"Pictures from the phone: ",live_au_in);field(L"Ring full events: ",live_put_fail);
 field(L"Touches sent: ",live_touch_sent);field(L"Touches not sent: ",live_touch_fail);field(L"Taps: ",tl_taps);
 field(L"Jitter moves held back: ",tl_jitter);field(L"Longest delay player->send (ms): ",tl_lag_max);field(L"Buttons sent (map, voice): ",keys_sent);
}
static BOOL live_player_gone(void){return live_started&&WaitForSingleObject(live_pi.hProcess,0)==WAIT_OBJECT_0;}
static void live_reset(void){
 live_started=live_idr_seen=live_need_idr=live_put_fail=live_au_in=live_touch_sent=live_touch_fail=keys_sent=0;
 live_play_exit=0xffffffffUL;live_cfg_len=live_fed=0;tl_down=tl_dx=tl_dy=tl_moved=tl_jitter=tl_taps=tl_lag_max=0;
}
