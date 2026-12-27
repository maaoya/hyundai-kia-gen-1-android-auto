/* i40 Maps variant, changed 2026-12-27 from Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0, (C) kvonloraque): see README.txt */
/* USB103 stage 2 ("car" on the command line): Android Auto as a background service for the MAP-button launcher.
 * Included into HyundaiDiag103.c after round103.c. No message boxes; waits for the phone by itself and connects again by itself.
 * The picture (player process) exists only while the launcher wants it - the phone is told with VIDEO_FOCUS, the session stays up.
 * One session per USB connection: after its end the phone no longer listens, so it is made to connect anew (car_kick).
 * The driver stays loaded until the radio restarts, so this process never exits after activation. */
static NAVCTL car_dummy;static DWORD car_start_seen,car_pl,car_pl_t,car_pl_fail,car_user;
static BYTE car_cfg[1024];static DWORD car_cfg_len;static BOOL car_step_tried;
static DWORD car_assist_seen,car_key_seen,car_key,car_map_seen,car_map_due,car_map_t,car_idr_t;     /* open Maps: 0 no, 1 with the first picture, 2 at car_map_t */

static void car_state(DWORD s,DWORD d){ctl->detail=d;ctl->state=s;ctl->beat=GetTickCount();}
static void car_open(void){
 HANDLE h=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,sizeof(NAVCTL),NAVCTL_NAME);
 NAVCTL*c=h?(NAVCTL*)MapViewOfFile(h,FILE_MAP_WRITE,0,0,0):NULL;
 ctl=c?c:&car_dummy;
 if(ctl->magic!=NAVCTL_MAGIC){ctl->want_visible=1;ctl->magic=NAVCTL_MAGIC;}      /* started without the launcher */
 car_end_seen=ctl->cmd_end;car_start_seen=ctl->cmd_start;
}
/* One report per session; the previous one is kept next to it. */
static void car_log_new(void){
 WCHAR prev[MAX_PATH];DWORD n;static const WCHAR bom=0xfeff;
 if(logh!=INVALID_HANDLE_VALUE){checkpoint();CloseHandle(logh);logh=INVALID_HANDLE_VALUE;}
 sibling(outpath,L"HyundaiAA-report.txt");sibling(prev,L"HyundaiAA-report-prev.txt");
 DeleteFileW(prev);MoveFileW(outpath,prev);
 logh=CreateFileW(outpath,GENERIC_WRITE,FILE_SHARE_READ,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
 logok=logh!=INVALID_HANDLE_VALUE&&WriteFile(logh,&bom,2,&n,NULL);
 add(L"HyundaiAA car mode, folder " HY_FOLDER L"\r\n");checkpoint();
}
static BOOL car_fetch(DWORD code){DWORD q=quiet;BOOL r;quiet=1;r=fetch(code,L"CAR",TRUE);quiet=q;ctl->beat=GetTickCount();return r;}
/* Between sessions: TRUE when the phone is no longer connected as an accessory. */
static BOOL car_gone(void){return !car_fetch(CAP_INFO)||packet.acc.state!=ACC_BOUND;}
/* Make the phone connect anew: port reset by the driver. The phone takes it for a pulled cable, leaves accessory mode and comes back
 * as an ordinary phone. TRUE = the old connection is gone. */
static BOOL car_kick(void){
 IO_HEAD h;DWORD n,i,k;
 for(k=0;k<2;k++){
  n=0;h.result=0;
  if(!DeviceIoControl(capture.dev,CAP_KICK,NULL,0,&h,sizeof(h),&n,NULL)||n<sizeof(h)){add(L"Port reset: no answer\r\n");Sleep(300);continue;}
  field(L"Port reset (140 = done, 169 = not possible): ",h.result);checkpoint();
  if(h.result!=140)return FALSE;
  for(i=0;i<80;i++){Sleep(100);if(car_gone()){field(L" phone gone after ms: ",(i+1)*100);checkpoint();return TRUE;}}
 }
 return FALSE;
}
/* ---- picture (player process) on demand; called from every session loop ---- */
static void car_player_start(void){
 live_idr_seen=live_need_idr=0;tl_down=tl_moved=0;
 if(car_cfg_len){mcopy(live_cfg,car_cfg,car_cfg_len);live_cfg_len=car_cfg_len;}   /* codec config of this session */
 if(live_start()){car_pl=1;car_pl_t=car_idr_t=GetTickCount();video_focus_send(1,1);}
 else{if(live){UnmapViewOfFile(live);live=NULL;}if(live_map){CloseHandle(live_map);live_map=NULL;}live_started=0;car_pl_fail++;car_pl_t=GetTickCount();}
}
static void car_focus_setup(void){if(ctl->want_visible)car_player_start();else video_focus_send(2,0);}
/* The phone asks: 2 = leave Android Auto (its exit icon) -> radio menu; otherwise as the radio screen is now. */
static void car_focus_request(DWORD mode){
 if(mode==2){ctl->menu_service++;video_focus_send(2,0);}
 else video_focus_send(ctl->want_visible&&car_pl==1?1:2,0);
}
static void car_player_release(void){
 if(!GetExitCodeProcess(live_pi.hProcess,&live_play_exit))live_play_exit=0xffffffffUL;
 hf(L"Player exit code: ",live_play_exit);field(L" ran ms: ",GetTickCount()-car_pl_t);field(L" access units fed: ",live->au_fed);
 field(L" dropped: ",live->au_dropped);field(L" longest feed gap ms: ",live->feed_gap_max);
 add(L" closed by (2 session over, 3 session silent, 4 feed failure, 5 corner held, 6 hidden): ");dec(live->closed_by);field(L", ms after our last sign: ",live->closed_ms);checkpoint();
#ifdef MAPLOG
 watch_end(live_play_exit);
#endif
 live_fed+=live->au_fed;
 CloseHandle(live_pi.hThread);CloseHandle(live_pi.hProcess);UnmapViewOfFile(live);CloseHandle(live_map);
 live=NULL;live_map=NULL;live_started=0;car_pl=0;car_pl_t=GetTickCount();
}
/* The player hides itself within one timer tick when want_visible drops; here the phone is told and cleanup follows. */
static void car_player_stop(void){
 if(tl_down){live_send_touch(1,tl_dx,tl_dy,GetTickCount());tl_down=0;}          /* no finger left down on the phone */
 live->diag_state=2;video_focus_send(2,1);car_pl=2;car_pl_t=GetTickCount();
}
/* v26: receiving goes before drawing, or a full screen change delays the music behind it. If pictures pile up for the
 * player, it gets the same share as we until it has caught up. Back to normal at the end of the session. */
static void car_prio(void){
 static DWORD low;DWORD wait=live_waiting(),high;
 if(wait>40000)low=1;else if(wait<10000)low=0;
 high=!low;
 if(high!=prio_high){SetThreadPriority(GetCurrentThread(),high?THREAD_PRIORITY_HIGHEST:THREAD_PRIORITY_NORMAL);prio_high=high;prio_changes++;}
}
static void car_tick(void){
 DWORD now=GetTickCount(),want=ctl->want_visible;
 ctl->beat=now;ctl->player=car_pl;au_tick();
 if(!vid_first_ms)ctl->detail=(DWORD)(now-aa_t0)>8000&&(ctl->want_visible||!sd_resp)?2:0;else if(ctl->detail)ctl->detail=0;      /* no picture yet: the page asks to look at the phone */
 if(used&&!car_pl&&(DWORD)(now-rx_seen)>500){log_hold=0;checkpoint();log_hold=1;}      /* nothing to do: write the report so far */
 if(ctl->cmd_end!=car_end_seen){car_end_seen=ctl->cmd_end;car_ending=1;aa_stop_reason=15;return;}
 if(((ctl->video_30!=0)!=(sd_30!=0)||(ctl->no_music!=0)!=(sd_nomus!=0))&&sd_resp){aa_stop_reason=16;return;}        /* 60 / 30 pictures, music: announced at the start of a session */
 car_prio();
 if(night_asked&&(ctl->night!=0)!=(night_sent!=0))sensor_event(10);
 if(!want)car_pl_fail=car_user=0;
 if(ctl->go_maps!=car_map_seen){car_map_seen=ctl->go_maps;if(car_map_due!=1){car_map_due=2;car_map_t=now;}}
 if(car_map_due==1&&live_idr_seen){car_map_due=2;car_map_t=now+700;}                /* first picture of the session: the phone's screen is just being built */
 if(car_map_due==2&&car_pl==1&&(long)(now-car_map_t)>=0){car_map_due=0;live_send_key(KEY_NAVIGATION);}
 if(ctl->assist!=car_assist_seen){car_assist_seen=ctl->assist;car_assist_n++;live_send_key(KEY_ASSISTANT);field(L"Voice button, ms ",now-aa_t0);}
 if(ctl->key_n!=car_key_seen){car_key_seen=ctl->key_n;car_key=ctl->key;}
 if(car_key&&(car_key<256||(car_pl==1&&!car_map_due))){car_assist_n++;live_send_key(car_key);field(L"Button for the phone: ",car_key);car_key=0;}      /* a page: when the picture is on, and after the map of a new session */
 if(car_user&&!car_pl&&(DWORD)(now-car_pl_t)>3000)car_user=0;
 if(car_pl==1){
  if(live_player_gone()){
   DWORD by_user=live->play_state==2;
   add(L"Player ended by itself\r\n");car_player_release();car_user=by_user;     /* corner held: the launcher shows its menu */
   if(tl_down){live_send_touch(1,tl_dx,tl_dy,GetTickCount());tl_down=0;}
   if(!by_user&&want){car_pl_fail++;if(car_pl_fail>=3)ctl->menu_service++;}
   video_focus_send(2,1);
  }else if(!want)car_player_stop();
  else if((!live_idr_seen||live_need_idr)&&(DWORD)(now-car_idr_t)>(live_need_idr?1500UL:3000UL)){   /* no key frame, or one is needed after a lost picture: ask for the stream again */
   add(L"Key frame asked for\r\n");video_focus_send(2,1);video_focus_send(1,1);car_idr_t=now;}
 }else if(car_pl==2){
  if(live_player_gone())car_player_release();
  else if((DWORD)(now-car_pl_t)>5000){add(L"Player did not end in 5 s\r\n");TerminateProcess(live_pi.hProcess,22);WaitForSingleObject(live_pi.hProcess,1000);car_player_release();}
 }else if(want&&!car_user&&(setup_mask&8)&&car_pl_fail<3&&(!car_pl_fail||(DWORD)(now-car_pl_t)>1000))car_player_start();
}
static void car_session_begin(void){car_assist_seen=ctl->assist;car_key_seen=ctl->key_n;car_key=0;car_map_seen=ctl->go_maps;car_map_due=1;car_pl=car_pl_fail=car_cfg_len=car_user=0;car_pl_t=GetTickCount();ctl->sessions++;au_begin();car_state(CAR_LIVE,0);}
static void car_session_end(void){
 if(prio_high){SetThreadPriority(GetCurrentThread(),THREAD_PRIORITY_NORMAL);prio_high=0;}
 au_end();                                           /* sound off first: nothing left looping or requested */
 if(car_pl){
  live->diag_state=2;
  if(WaitForSingleObject(live_pi.hProcess,5000)!=WAIT_OBJECT_0){TerminateProcess(live_pi.hProcess,22);WaitForSingleObject(live_pi.hProcess,1000);}
  car_player_release();
 }
 ctl->player=0;live_touch_report();checkpoint();
}
static void car_config(const BYTE*p,DWORD n){if(n<=sizeof(car_cfg)){mcopy(car_cfg,p,n);car_cfg_len=n;}}

/* v23: why a plugged-in device is not taken (report): N55 reason, P77 preflight; one line per change. */
static void car_usb_note(void){
 static DWORD v,p,r,f,k;const N55_DIAG*d=&packet.last_probe;DWORD pf=packet.control_busy==2?packet.preflight_status:0;
 if(k>=40||(d->vid==v&&d->pid==p&&d->reason==r&&pf==f))return;
 v=d->vid;p=d->pid;r=d->reason;f=pf;k++;
 hf(L"USB device vendor: ",v);hf(L" product: ",p);field(L" interface: ",d->ifnum);field(L" reason (14 = phone taken, 12 = no file transfer interface): ",r);
 field(L" preflight (1 = ready, 0 = not bound): ",f);checkpoint();
}
/* ---- one plugged-in phone: handshake to accessory mode ---- */
static BOOL car_handshake(void){
 DWORD i,k;
 for(i=0;i<3;i++){
  if(i)Sleep(600);
  if(!fetch(CAP_INFO,L"BOUND SAMPLE",FALSE)||!bound_sample(reg,pin)||packet.preflight_status!=1)return FALSE;
  if(!i)node=packet.bound_node;if(node!=packet.bound_node)return FALSE;
 }
 stable=TRUE;
 for(i=0;i<S98_STEPS;i++){
  step_input=i;car_step_tried=TRUE;
  if(!fetch(CAP_STEP,L"AOA STEP REQUEST",FALSE)||packet.aoa.request_status!=140)return FALSE;
  steps_sent=i+1;
  for(k=0;k<160;k++){
   Sleep(50);
   if(!car_fetch(CAP_INFO))return FALSE;
   if(!step_busy(i)||(i==S98_STEPS-1&&k>=20))break;
  }
  if(i==S98_STEPS-1)break;
  if(!step_ok(i)){fetch(CAP_INFO,L"AOA STEP FAILED",FALSE);return FALSE;}
  steps_ok=i+1;
  if(!i){aoa_version=packet.aoa.step[0].reply[0]|((DWORD)packet.aoa.step[0].reply[1]<<8);}
 }
 for(i=0;i<160;i++){Sleep(100);if(!car_fetch(CAP_INFO))return FALSE;if(packet.acc.state==ACC_BOUND)break;}
 accessory=packet.aoa.other_vid==0x18d1;acc_bound=packet.acc.state==ACC_BOUND;
 if(!acc_bound)return FALSE;
 acc_sent=fetch(CAP_ACC,L"ACCESSORY PIPES OPEN",FALSE)&&packet.acc.request_status==140;
 return acc_sent;
}
/* One session, then the phone is made to connect anew. Returns when the old connection is gone. fails = connections in a row that
 * never got as far as Android Auto; after the fourth the user is asked for the cable, and it starts from the beginning. */
static DWORD car_fails,car_back;
static void car_session(void){
 DWORD ended,t0=GetTickCount();car_back=0;
 car_state(CAR_CONNECTING,car_fails);
 cache_query(!(car_fails&2));                                  /* own transfer memory; after two failures the stack's own way, for comparison */
 aa_reply=us_open_version(car_fails&1,car_fails?45000:180000,&aa_major,&aa_minor,&aa_status);
 if(aa_reply&&aa_status!=0xffff)tls_stage();else us_report();
 attempt_summary();
 if(tls_auth_sent&&sd_resp)car_fails=0;else if(!car_ending)car_fails++;
 field(L"Connection lasted ms: ",GetTickCount()-t0);field(L"Failures in a row: ",car_fails);checkpoint();
 if(car_gone())return;
 ended=car_ending;car_ending=0;
 if(ended){
  car_fails=0;car_start_seen=ctl->cmd_start;car_state(CAR_ENDED,0);
  while(ctl->cmd_start==car_start_seen){if(car_gone())return;Sleep(200);}
 }
 car_start_seen=ctl->cmd_start;
 car_state(ended||aa_stop_reason==16?CAR_CONNECTING:CAR_RETRY,0);
 if(car_fails<4&&car_kick()){car_back=1;return;}
 car_fails=0;car_state(CAR_REPLUG,0);
 while(!car_gone())Sleep(300);
}
static void car_dead(DWORD why){
 field(L"CAR ERROR: ",why);checkpoint();car_state(CAR_ERROR,why);
 if(!activation_attempted){Sleep(500);ExitProcess(why);return;}
 for(;;){Sleep(1000);car_state(CAR_ERROR,why);}      /* never exit after activation */
}
static void car_main(void){
 DWORD i,stuck,kicked;
 car_open();car_state(CAR_LOADING,0);car_log_new();
 if(!load_unit(&capture)){car_dead(prefix_busy?1:2);return;}
 if(!fetch(CAP_INFO,L"PRE ARM ABI",FALSE)||packet.registration||packet.pinned||packet.retained||packet.armed||packet.stopped){car_dead(3);return;}
 attempted=TRUE;
 /* v27: 105 = the radio's USB stack still has a device nobody has taken (phone plugged in before the start, engine start):
  * nothing was registered, so try again; after two seconds ask for the cable. Before, only a radio restart helped. */
 for(i=0;;i++){
  DWORD q=quiet;BOOL got;quiet=i>0;got=fetch(CAP_ARM,L"ARM",FALSE);quiet=q;
  if(!got||packet.status!=105||packet.registration||packet.pinned||packet.retained)break;
  if(i==4)car_state(CAR_REPLUG,0);
  Sleep(500);
 }
 if(i)field(L"USB stack busy at the start, tries: ",i+1);
 if(packet.status!=10||packet.signature_count!=11||packet.armed!=1||packet.retained!=1||packet.halted||packet.stopped||!packet.registration||!packet.pinned){car_dead(4);return;}
 reg=packet.registration;pin=packet.pinned;gen0=packet.generation;
 for(round_no=1;;round_no++){
  car_step_tried=FALSE;
  if(round_no>1){
   for(i=0;;i++){
    if(car_fetch(CAP_ROUND)&&packet.status==10)break;
    if(i==15)car_state(CAR_REPLUG,0);                /* still plugged after a failed handshake */
    Sleep(200);
   }
   gen0=packet.generation;car_log_new();session_reset();
   stable=accessory=acc_bound=acc_sent=aa_reply=FALSE;node=aoa_version=steps_sent=steps_ok=aa_major=aa_minor=aa_status=0;
  }
  add(L"\r\n######## PHONE ");dec(round_no);add(L" ########\r\n");checkpoint();
  if(!car_back)car_state(CAR_WAIT_PHONE,0);
  for(stuck=kicked=0,t0=GetTickCount();;){
   car_fetch(CAP_INFO);car_usb_note();
   if(car_back&&(DWORD)(GetTickCount()-t0)>12000){car_back=0;car_state(CAR_WAIT_PHONE,0);}       /* it did not come back after the port reset */
   /* a phone still in accessory mode from before: nobody has taken it, so it is made to connect anew */
   if(packet.acc.state==ACC_IDLE&&packet.aoa.other_vid==0x18d1&&packet.aoa.other_pid>=0x2d00&&packet.aoa.other_pid<=0x2d05&&++stuck>=4&&kicked<3){
    IO_HEAD h;DWORD n=0;stuck=0;kicked++;h.result=0;DeviceIoControl(capture.dev,CAP_KICK,NULL,0,&h,sizeof(h),&n,NULL);
    field(L"Phone already in accessory mode, port reset: ",h.result);checkpoint();Sleep(3000);continue;
   }
   /* v23: nothing was sent to a phone in this round yet, so plugging in and out (or the phone changing its USB mode
    * by itself) only moves the starting point; CAP_ROUND is for rounds with requests. */
   gen0=packet.attaches==packet.detaches?packet.generation:packet.generation-1;
   if(!bound_sample(reg,pin)||packet.preflight_status!=1){if(ctl->state!=CAR_WAIT_PHONE&&!car_back)car_state(CAR_WAIT_PHONE,0);Sleep(car_back?200:500);continue;}
   car_state(CAR_PREPARE,0);
   if(car_handshake()){car_session();break;}
   quiet=0;
   if(car_step_tried){attempt_summary();break;}
   Sleep(500);
  }
  quiet=0;
 }
}
