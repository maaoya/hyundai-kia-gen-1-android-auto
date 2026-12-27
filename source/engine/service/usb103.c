/* Direct link: the Android Auto byte stream straight over the USB cable, with nothing in between on the phone.
 * Part of the i40 Maps variant of Hyundai-Gen15-AA-Mod (GPL-3.0). Included into tls103.c after the stream helpers.
 *
 * What the link needs, and who sees to it:
 *  - Every transfer to the phone is a multiple of 4 bytes long, and never a multiple of 512. A part of a word at the end is where
 *    this radio's USB damaged bytes (HyundaiCapture103.c says why); after a multiple of 512 the phone would wait for more. The
 *    senders pad their messages in ways the phone's Android Auto skips over: version request (here), TLS records (tls_align),
 *    a field nobody knows in the last message of a transfer (tx_flush).
 *  - The phone's transfers have any length. A damaged last byte is always inside the 16 byte check value at the end of a TLS
 *    record, never in the content; the TLS layer lets that pass and counts it (tls/damage.c).
 * Not blocking: CAP_SEND takes one transfer at a time (166 = the last one is still on its way); us_pump() reads one transfer and
 * starts at most one. Never wait for a send without reading. */
#define US_Q 8
#define US_MAX 4092UL
static BYTE us_q[US_Q][4096] __attribute__((aligned(8)));static DWORD us_len[US_Q],us_head,us_count;
static DWORD us_detached,us_dead,us_delivered,us_reads,us_sent,us_bytes,us_busy,us_full,us_odd_out,us_odd_in,us_wait_max;
/* unusual answers of the driver: how many, the last one, and when the first one came */
static DWORD us_t0,us_err_n,us_err_first,us_err_res,us_err_state,us_err_status,us_ioctl,us_rx_last;
/* where the session loop spends its time (report). Low part of the performance counter, sums in ms. */
enum {TM_RECV,TM_SEND,TM_TLS,TM_SOUND,TM_VIDEO,TM_SLEEP,TM_N};
static DWORD tm_unit=1,tm_start[TM_N],tm_rem[TM_N],tm_ms[TM_N],tm_calls[TM_N],tm_max[TM_N];
static DWORD tm_now(void){LARGE_INTEGER t;t.LowPart=0;QueryPerformanceCounter(&t);return t.LowPart;}
static void tm_reset(void){LARGE_INTEGER f;DWORD i;f.LowPart=0;QueryPerformanceFrequency(&f);tm_unit=f.LowPart/1000;if(!tm_unit)tm_unit=1;for(i=0;i<TM_N;i++)tm_rem[i]=tm_ms[i]=tm_calls[i]=tm_max[i]=0;}
static void tm_in(DWORD k){tm_start[k]=tm_now();}
static void tm_out(DWORD k){DWORD d=tm_now()-tm_start[k];tm_calls[k]++;if(d>0x7fffffffUL)return;if(d>tm_max[k])tm_max[k]=d;tm_rem[k]+=d;if(tm_rem[k]>=tm_unit){tm_ms[k]+=tm_rem[k]/tm_unit;tm_rem[k]%=tm_unit;}}
static void tm_report(void){
 static const WCHAR*const name[TM_N]={L"receive call",L"send call",L"decrypt",L"sound",L"picture",L"sleep"};DWORD i;
 add(L"=== TIME (what: calls, ms together, longest in ms) ===\r\n");
 for(i=0;i<TM_N;i++){add(L" ");add(name[i]);add(L": ");dec(tm_calls[i]);add(L" ");dec(tm_ms[i]);add(L" ");dec(tm_max[i]/tm_unit);nl();}
}
static void us_reset(void){
 us_head=us_count=us_detached=us_dead=us_delivered=us_reads=us_sent=us_bytes=us_busy=us_full=us_odd_out=us_odd_in=us_wait_max=0;
 us_err_n=us_err_first=us_err_res=us_err_state=us_err_status=us_ioctl=us_rx_last=0;us_t0=GetTickCount();
}
static void us_note(const IO_HEAD*h){
 if(!us_err_n++)us_err_first=GetTickCount()-us_t0;
 us_err_res=h->result;us_err_state=h->state;us_err_status=h->status;
}
/* Hand the oldest waiting transfer to the driver, if it takes one. */
static void us_push(void){
 IO_HEAD h;DWORD r=0;BOOL io;
 if(!us_count||us_detached||us_dead)return;
 tm_in(TM_SEND);io=DeviceIoControl(capture.dev,CAP_SEND,us_q[us_head],us_len[us_head],&h,sizeof(h),&r,NULL);tm_out(TM_SEND);
 if(!io||r<sizeof(h)){us_ioctl++;us_dead=1;return;}
 if(h.result==140){us_sent++;us_bytes+=us_len[us_head];if(us_len[us_head]&3)us_odd_out++;us_head=(us_head+1)%US_Q;us_count--;return;}
 if(h.result==166||h.result==161){us_busy++;return;}                /* 161: the pipes are not open yet, or the phone is gone (the read tells) */
 us_note(&h);us_dead=1;                                             /* 163: the last transfer did not arrive, the stream has a hole */
}
/* One step. 140 data, 167 nothing, 161 not connected (yet), 168 unplugged, 162/163 transfer failed, 0xffffffff driver error */
static DWORD us_pump(void){
 IO_HEAD*h=(IO_HEAD*)rxbuf;DWORD r=0,res=167;BOOL io;
 if(stream_len+sizeof(rxbuf)-sizeof(IO_HEAD)>sizeof(stream))us_full++;       /* no room: the phone waits */
 else{
  tm_in(TM_RECV);io=DeviceIoControl(capture.dev,CAP_RECV,NULL,0,rxbuf,sizeof(rxbuf),&r,NULL);tm_out(TM_RECV);
  if(!io||r<sizeof(IO_HEAD)||h->magic!=0x41434331UL){us_ioctl++;return 0xffffffffUL;}
  res=h->result;
  if((res==140||res==168)&&!h->status&&h->actual&&r==sizeof(IO_HEAD)+h->actual){
   memcpy(stream+stream_len,rxbuf+sizeof(IO_HEAD),h->actual);stream_len+=h->actual;
   us_delivered+=h->actual;us_reads++;if(h->actual&3)us_odd_in++;us_rx_last=GetTickCount()-us_t0;
  }
  if(res!=140&&res!=167&&res!=161)us_note(h);
  if(res==168)us_detached=1;
  if(res==162)us_dead=1;
 }
 us_push();
 if(us_detached)return 168;
 return us_dead?163:res;
}
/* Queue bytes for the phone. Waits only while all places are taken, and reads meanwhile. */
static BOOL us_tx(const BYTE*p,DWORD n){
 DWORD t0=GetTickCount(),c,k,w;
 while(n){
  while(us_count>=US_Q){
   k=us_pump();if(k==0xffffffffUL||k==168||k==163)return FALSE;
   if((w=GetTickCount()-t0)>us_wait_max)us_wait_max=w;
   if(w>3000)return FALSE;
   Sleep(1);
  }
  c=n>US_MAX?US_MAX:n;k=(us_head+us_count)%US_Q;memcpy(us_q[k],p,c);us_len[k]=c;us_count++;p+=c;n-=c;
 }
 us_push();return !us_detached&&!us_dead;
}
/* Called in every wait before a session: the launcher sees that we are alive; TRUE = the user has pressed Disconnect. */
static BOOL us_stop(void){
 if(!ctl)return FALSE;
 ctl->beat=GetTickCount();
 if(ctl->cmd_end==car_end_seen)return FALSE;
 car_end_seen=ctl->cmd_end;car_ending=1;return TRUE;
}
/* The first words: version request and answer. The phone answers within a second once its Android Auto runs, but at the first
 * meeting it may show questions first, so this waits long; ctl->detail tells the launcher after 8 seconds.
 * The request is 10 bytes; two more (an empty unknown field) make it a multiple of 4. plain = exactly as every car sends it. */
static BOOL us_open_version(DWORD plain,DWORD wait_ms,DWORD*major,DWORD*minor,DWORD*status){
 static const BYTE ask[12]={0,3,0,8,0,1,0,1,0,1,0x78,0},ask_plain[10]={0,3,0,6,0,1,0,1,0,1};DWORD t0,r,i;
 us_reset();stream_len=0;
 if(!us_tx(plain?ask_plain:ask,plain?sizeof(ask_plain):sizeof(ask)))return FALSE;
 for(t0=GetTickCount();;Sleep(2)){
  r=us_pump();if(r==0xffffffffUL||r==168||r==163)return FALSE;
  while(stream_len>=4&&stream_len>=4+(r=((DWORD)stream[2]<<8)|stream[3])){
   if(!stream[0]&&r>=8&&!stream[4]&&stream[5]==2){
    *major=((DWORD)stream[6]<<8)|stream[7];*minor=((DWORD)stream[8]<<8)|stream[9];*status=((DWORD)stream[10]<<8)|stream[11];
    consume(4+r);return TRUE;}
   for(i=0;i<4;i++)us_err_state=(us_err_state<<8)|stream[i];        /* something else first: noted, skipped */
   consume(4+r);
  }
  if((DWORD)(GetTickCount()-t0)>wait_ms||us_stop())return FALSE;
  if(ctl&&(DWORD)(GetTickCount()-t0)>8000)ctl->detail=2;
 }
}
static void us_report(void){
 add(L"\r\n=== USB LINK (direct) ===\r\n");
 field(L"Transfers sent: ",us_sent);field(L"Bytes sent: ",us_bytes);field(L" of these not a multiple of 4: ",us_odd_out);field(L"Transfers received: ",us_reads);
 field(L"Bytes received: ",us_delivered);field(L" transfers that ended inside a word: ",us_odd_in);field(L"Last one at ms: ",us_rx_last);
 field(L"Driver busy: ",us_busy);field(L"No room for more data: ",us_full);field(L"Longest wait to send ms: ",us_wait_max);
 field(L"Unusual answers: ",us_err_n);field(L" first at ms: ",us_err_first);
 field(L" last one (162 read failed, 163 send failed, 164 task queue, 168 unplugged): ",us_err_res);field(L" transfer state: ",us_err_state);hf(L" USB status: ",us_err_status);
 field(L"Driver calls refused: ",us_ioctl);
 cache_query(0xffffffffUL);
 field(L"Own transfer memory in use: ",cache_info[1]);field(L"Words read again: ",cache_info[4]);field(L"Words written again: ",cache_info[5]);
 field(L"Port resets: ",cache_info[7]);hf(L" last result: ",cache_info[8]);
}
