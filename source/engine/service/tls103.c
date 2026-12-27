/* i40 Maps variant, changed 2026-12-27 from Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0, (C) kvonloraque): see README.txt */
/* USB103 launcher part: TLS handshake over the Android Auto control channel
 * (USB100 code; differences: head-unit files hu_cert.der + hu_key.der are
 * required, phone_ca.der / phone_name.txt optional for the verify-none
 * HyundaiTLS15.dll, and the loop returns right after AUTH_COMPLETE so that the
 * encrypted session (aa103.c) starts with the receive stream intact).
 * Included into HyundaiDiag103.c (uses its report helpers and capture unit).
 *
 * aasdk/openauto order after VERSION_RESPONSE (not MISMATCH): the head unit is
 * the TLS client; each TLS flight travels as message SSL_HANDSHAKE (0x0003),
 * plain, single frame on channel 0; after completion AUTH_COMPLETE (0x0004)
 * with payload 08 00. */
typedef struct {const BYTE*cert;DWORD cert_len;const BYTE*key;DWORD key_len;const BYTE*ca;DWORD ca_len;const char*peer_name;} TLS_CFG;
typedef DWORD (*TLS_OPEN)(const TLS_CFG*);
typedef DWORD (*TLS_FEED)(const BYTE*,DWORD);
typedef DWORD (*TLS_DRAIN)(BYTE*,DWORD);
typedef int (*TLS_STEP)(void);
typedef DWORD (*TLS_U)(void);
typedef int (*TLS_I)(void);
typedef int (*TLS_RW)(BYTE*,DWORD);
static TLS_FEED tls_feed;static TLS_DRAIN tls_drain;static TLS_RW tls_write,tls_read;
static void aa_session(void);
typedef struct {DWORD magic,result,state,status,actual,seq;} IO_HEAD;
#define TLS_WANT_READ (-0x6900)
#define TLS_WANT_WRITE (-0x6880)
static BYTE rxbuf[sizeof(IO_HEAD)+16384] __attribute__((aligned(8)));
static BYTE stream[131072] __attribute__((aligned(8)));static DWORD stream_len;
static BYTE msgbuf[40000];static DWORD msg_len,msg_total,msg_flags,msg_partial;
static BYTE tls_cap[16384];static DWORD tls_cap_len;
static BYTE cred[3][4096];
static BYTE frame[4200],drainbuf[4160],hs[16384];
static DWORD tls_dll,tls_selftest,tls_creds,tls_open,tls_first_step,tls_hello,tls_steps,tls_last_step,tls_done;
static DWORD tls_auth_sent,tls_peer_flags,tls_last_error,tls_rx_frames,tls_rx_msgs,tls_rx_tls_msgs,tls_rx_other;
static DWORD tls_tx_msgs,tls_rx_bytes,tls_polls,tls_detached,tls_fail,tls_after_auth_id,tls_after_auth_flags,tls_after_auth_len;
static DWORD tls_send_fail,tls_close,tls_flights,tls_flight_odd;static const DWORD*tls_damage;      /* damaged records: only the check value, content, wrong check bytes */
static BYTE tls_after_auth[16];

static DWORD read_sibling(const WCHAR*name,BYTE*buf,DWORD max){
 WCHAR p[MAX_PATH];HANDLE h;DWORD n=0;
 sibling(p,name);h=CreateFileW(p,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
 if(h==INVALID_HANDLE_VALUE)return 0;
 if(!ReadFile(h,buf,max,&n,NULL)||n>=max)n=0;
 CloseHandle(h);return n;
}
static BOOL us_tx(const BYTE*p,DWORD n);
static DWORD us_pump(void);static BOOL us_stop(void);static void us_report(void);
/* The driver's buffers and counters, see CAP_CACHE: 1 = own transfer memory, 0 = the stack's hidden copy, 0xffffffff = only ask */
static DWORD cache_info[16];
static void cache_query(DWORD mode){DWORD n=0;memset(cache_info,0,sizeof(cache_info));
 if(!DeviceIoControl(capture.dev,CAP_CACHE,&mode,4,cache_info,sizeof(cache_info),&n,NULL))cache_info[1]=0xffffffffUL;}
/* One AA message as a single plain frame on channel 0. */
static BOOL aa_send(DWORD id,const BYTE*p,DWORD n){
 if(n+6>sizeof(frame)||n+2>0x3fff)return FALSE;
 frame[0]=0;frame[1]=3;frame[2]=(BYTE)((n+2)>>8);frame[3]=(BYTE)(n+2);frame[4]=(BYTE)(id>>8);frame[5]=(BYTE)id;memcpy(frame+6,p,n);
 if(!us_tx(frame,n+6))return FALSE;
 tls_tx_msgs++;return TRUE;
}
/* Handshake data for the phone: made so long that the whole message is a multiple of 4 (not of 512) bytes. TLS allows a handshake
 * message to be cut into records anywhere, and every cut adds the 5 bytes of a record head: the first record is cut into up to
 * seven more with 4 bytes each. */
static DWORD tls_align(BYTE*d,DWORD n,DWORD cap){
 BYTE head[28],h[3];DWORD k=(2-n)&3,len,i;
 if(!((n+5*k+6)&511))k+=4;
 if(!k||n<5||d[0]!=22)return n;
 len=((DWORD)d[3]<<8)|d[4];
 if(len<4*k+4||n<5+len||n+5*k>cap)return n;
 memcpy(head,d+5,4*k);memcpy(h,d,3);
 memmove(d+9*k+5,d+5+4*k,n-5-4*k);
 for(i=0;i<k;i++){memcpy(d+9*i,h,3);d[9*i+3]=0;d[9*i+4]=4;memcpy(d+9*i+5,head+4*i,4);}
 len-=4*k;memcpy(d+9*k,h,3);d[9*k+3]=(BYTE)(len>>8);d[9*k+4]=(BYTE)len;
 return n+5*k;
}
static BOOL tls_flight(DWORD n){
 n=tls_align(drainbuf,n,sizeof(drainbuf));tls_flights++;if((n+6)&3)tls_flight_odd++;
 return aa_send(3,drainbuf,n);
}
static DWORD aa_poll(void){DWORD r=us_pump();tls_polls++;if(r==168)tls_detached=1;return r;}
static void consume(DWORD n){if(n<stream_len)memmove(stream,stream+n,stream_len-n);stream_len-=n;}
#include "usb103.c"
/* 1 when a complete channel-0 message is in msgbuf (FIRST/MIDDLE/LAST joined). */
static int aa_next(void){
 while(stream_len>=4){
  DWORD fl=stream[1],hdr=((fl&3)==1)?8:4,size=((DWORD)stream[2]<<8)|stream[3],i;
  if(stream_len<hdr||stream_len<hdr+size)return 0;
  tls_rx_frames++;
  if(stream[0]!=0){tls_rx_other++;consume(hdr+size);continue;}
  if((fl&3)==3||(fl&3)==1)msg_len=0;
  if(msg_len+size<=sizeof(msgbuf)){for(i=0;i<size;i++)msgbuf[msg_len+i]=stream[hdr+i];msg_len+=size;}
  msg_flags=fl;consume(hdr+size);
  if((fl&3)==3||(fl&3)==2){tls_rx_msgs++;return 1;}
 }
 return 0;
}
static DWORD be24(const BYTE*p){return ((DWORD)p[0]<<16)|((DWORD)p[1]<<8)|p[2];}
/* Records -> handshake stream -> message types; dump certificate list. */
static void tls_dissect(DWORD*server_hello,DWORD*certs){
 DWORD i=0,n=0,k,len,type;
 while(i+5<=tls_cap_len){
  len=((DWORD)tls_cap[i+3]<<8)|tls_cap[i+4];
  add(L"TLS record type ");dec(tls_cap[i]);add(L" version ");hex(((DWORD)tls_cap[i+1]<<8)|tls_cap[i+2]);add(L" length ");dec(len);nl();
  if(i+5+len>tls_cap_len){add(L"(record truncated in capture)\r\n");break;}
  if(tls_cap[i]==22)for(k=0;k<len&&n<sizeof(hs);k++)hs[n++]=tls_cap[i+5+k];
  if(tls_cap[i]==21&&len>=2){add(L"TLS alert level/description: ");dec(tls_cap[i+5]);add(L"/");dec(tls_cap[i+6]);nl();}
  i+=5+len;
 }
 checkpoint();
 for(i=0;i+4<=n;i+=4+len){
  type=hs[i];len=be24(hs+i+1);
  add(L"Handshake message type ");dec(type);add(L" length ");dec(len);nl();
  if(i+4+len>n){add(L"(message truncated)\r\n");break;}
  if(type==2){*server_hello=1;if(len>=38){add(L"Server version ");hex(((DWORD)hs[i+4]<<8)|hs[i+5]);nl();
    k=i+4+34+1+hs[i+4+34];if(k+2<=i+4+len){add(L"Cipher suite ");hex(((DWORD)hs[k]<<8)|hs[k+1]);nl();}}}
  if(type==11&&len>=3){
   DWORD p=i+7,end=i+4+len,c=0,cl;
   while(p+3<=end){cl=be24(hs+p);if(p+3+cl>end)break;p+=3+cl;c++;}
   *certs=c;
  }
  if(type==13)add(L"Phone requests a client certificate\r\n");
 }
 checkpoint();
}
static DWORD tls_verdict_code;
static void tls_stage(void){
 WCHAR p[MAX_PATH];HMODULE dll;TLS_CFG cfg;char peer[64];DWORD n,i,t0,t1,t_auth=0,server_hello=0,certs=0,id;int rc;
 TLS_OPEN Open;TLS_FEED Feed;TLS_DRAIN Drain;TLS_STEP Step;TLS_U Done,PeerFlags,Close,SelfTest;TLS_I LastError;
 add(L"\r\n=== TLS STAGE ===\r\n");checkpoint();
 sibling(p,L"HyundaiTLS15.dll");dll=LoadLibraryW(p);tls_dll=dll!=NULL;field(L"TLS DLL loaded: ",tls_dll);
 if(!dll){checkpoint();return;}
 Open=(TLS_OPEN)GetProcAddressW(dll,L"HYTLS_Open");Feed=(TLS_FEED)GetProcAddressW(dll,L"HYTLS_Feed");
 Drain=(TLS_DRAIN)GetProcAddressW(dll,L"HYTLS_Drain");Step=(TLS_STEP)GetProcAddressW(dll,L"HYTLS_Step");
 Done=(TLS_U)GetProcAddressW(dll,L"HYTLS_HandshakeDone");PeerFlags=(TLS_U)GetProcAddressW(dll,L"HYTLS_PeerFlags");
 LastError=(TLS_I)GetProcAddressW(dll,L"HYTLS_LastError");Close=(TLS_U)GetProcAddressW(dll,L"HYTLS_Close");
 SelfTest=(TLS_U)GetProcAddressW(dll,L"HYTLS_SelfTest");
 tls_write=(TLS_RW)GetProcAddressW(dll,L"HYTLS_Write");tls_read=(TLS_RW)GetProcAddressW(dll,L"HYTLS_Read");tls_feed=Feed;tls_drain=Drain;
 {const DWORD*(*Damage)(void)=(const DWORD*(*)(void))GetProcAddressW(dll,L"HYTLS_Damage");tls_damage=Damage?Damage():0;}
 if(!tls_damage||!Open||!Feed||!Drain||!Step||!Done||!PeerFlags||!LastError||!Close||!SelfTest||!tls_write||!tls_read){add(L"TLS export missing\r\n");checkpoint();return;}
 t0=GetTickCount();tls_selftest=SelfTest();field(L"TLS self-test: ",tls_selftest);field(L" ms: ",GetTickCount()-t0);
 /* Head-unit files placed by the user next to the EXE (checked before the
  * session starts). The verify-none TLS layer needs no phone CA or name;
  * phone_ca.der and phone_name.txt are passed only when present. */
 cfg.cert_len=read_sibling(L"hu_cert.der",cred[0],sizeof(cred[0]));cfg.key_len=read_sibling(L"hu_key.der",cred[1],sizeof(cred[1]));
 cfg.ca_len=read_sibling(L"phone_ca.der",cred[2],sizeof(cred[2]));
 tls_creds=cfg.cert_len&&cfg.key_len?1:0;
 cfg.cert=cred[0];cfg.key=cred[1];cfg.ca=cfg.ca_len?cred[2]:NULL;
 n=read_sibling(L"phone_name.txt",(BYTE*)peer,sizeof(peer));while(n&&(peer[n-1]=='\r'||peer[n-1]=='\n'||peer[n-1]==' '))n--;
 peer[n]=0;cfg.peer_name=n?peer:NULL;
 field(L"Credentials (1=hu_cert.der + hu_key.der): ",tls_creds);field(L"Certificate bytes: ",cfg.cert_len);field(L"Key bytes: ",cfg.key_len);field(L"CA bytes (optional): ",cfg.ca_len);field(L"Peer name given (optional): ",n!=0);
 if(!tls_creds){add(L"Credential files missing\r\n");checkpoint();return;}
 t0=GetTickCount();tls_open=Open(&cfg);field(L"TLS open: ",tls_open);field(L" ms: ",GetTickCount()-t0);
 if(!tls_open){hf(L"TLS last error: ",(DWORD)LastError());checkpoint();return;}
 rc=Step();tls_first_step=(DWORD)rc;hf(L"First step: ",tls_first_step);
 n=Drain(drainbuf,4096);field(L"ClientHello bytes: ",n);
 tls_hello=n&&tls_flight(n);field(L"ClientHello sent: ",tls_hello);checkpoint();
 t0=GetTickCount();
 while(tls_hello&&(DWORD)(GetTickCount()-t0)<25000){
  i=aa_poll();if(i==163||i==0xffffffffUL||us_stop()){tls_send_fail=1;break;}
  while(aa_next()){
   id=msg_len>=2?(((DWORD)msgbuf[0]<<8)|msgbuf[1]):0;
   if(msg_flags&8){tls_rx_other++;if(tls_auth_sent&&!tls_after_auth_len){tls_after_auth_flags=msg_flags;tls_after_auth_len=msg_len;for(i=0;i<16&&i<msg_len;i++)tls_after_auth[i]=msgbuf[i];}continue;}
   if(tls_auth_sent&&!tls_after_auth_len){tls_after_auth_id=id;tls_after_auth_flags=msg_flags;tls_after_auth_len=msg_len;for(i=0;i<16&&i<msg_len;i++)tls_after_auth[i]=msgbuf[i];}
   if(id!=3||tls_done)continue;
   tls_rx_tls_msgs++;
   for(i=2;i<msg_len&&tls_cap_len<sizeof(tls_cap);i++)tls_cap[tls_cap_len++]=msgbuf[i];
   Feed(msgbuf+2,msg_len-2);
   t1=GetTickCount();rc=Step();add(L"Handshake step ms: ");dec(GetTickCount()-t1);field(L" at ms ",GetTickCount()-t0);tls_steps++;tls_last_step=(DWORD)rc;
   n=Drain(drainbuf,4096);
   if(n&&!tls_flight(n))tls_send_fail=1;
   if(Done()){tls_done=1;if(aa_send(4,(const BYTE*)"\x08\x00",2)){tls_auth_sent=1;t_auth=GetTickCount();}break;}
   else if(rc<0&&rc!=TLS_WANT_READ&&rc!=TLS_WANT_WRITE)tls_fail=1;
  }
  /* AUTH_COMPLETE sent: the session (aa103.c) takes over the stream as is. */
  if(tls_fail||tls_send_fail||tls_detached||tls_done)break;
  Sleep(3);
 }
 (void)t_auth;
 if(tls_auth_sent)aa_session();
 if(!tls_auth_sent)us_report();
 tls_peer_flags=PeerFlags();tls_last_error=(DWORD)LastError();tls_close=Close();
 field(L"Handshake steps: ",tls_steps);hf(L"Last step: ",tls_last_step);field(L"Handshake done: ",tls_done);
 hf(L"Peer verify flags: ",tls_peer_flags);hf(L"TLS last error: ",tls_last_error);field(L"TLS close: ",tls_close);
 field(L"AA frames received: ",tls_rx_frames);field(L"AA messages received: ",tls_rx_msgs);field(L"SSL_HANDSHAKE received: ",tls_rx_tls_msgs);
 field(L"Other/encrypted messages: ",tls_rx_other);field(L"Messages sent: ",tls_tx_msgs);field(L"Bytes received: ",tls_rx_bytes);
 field(L"Receive polls: ",tls_polls);field(L"Detached during TLS: ",tls_detached);field(L"Send failure: ",tls_send_fail);
 field(L"Handshake parts sent: ",tls_flights);field(L" not a multiple of 4: ",tls_flight_odd);
 field(L"AUTH_COMPLETE sent: ",tls_auth_sent);
 if(tls_after_auth_len){hf(L"Next message id: ",tls_after_auth_id);hf(L"Next message flags: ",tls_after_auth_flags);
  field(L"Next message length: ",tls_after_auth_len);byteshex(L"Next message head: ",tls_after_auth,tls_after_auth_len<16?tls_after_auth_len:16);}
 checkpoint();

 tls_dissect(&server_hello,&certs);
 field(L"Phone certificates captured: ",certs);
 tls_verdict_code=tls_auth_sent?4:tls_done?3:certs?2:server_hello?1:0;
 checkpoint();
}
