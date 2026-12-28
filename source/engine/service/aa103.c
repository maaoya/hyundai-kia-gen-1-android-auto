/* Maps variant, changed 2026-12-27 from Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0, (C) kvonloraque): see README.txt */
/* The encrypted Android Auto session after AUTH_COMPLETE, cut down to what a map needs: picture, touch, spoken guidance.
 * Included into HyundaiDiag103.c after tls103.c.
 *
 * Wire format (aasdk/openauto, f1xpl master): frame = channel, flags, 2-byte size [, 4-byte plaintext total for FIRST],
 * payload. Flags: FIRST 1, LAST 2, BULK 3, CONTROL 4, ENCRYPTED 8. Encryption is per frame: every encrypted frame payload is
 * a whole number of TLS records. Messages are joined per channel (FIRST..LAST). Message = 2-byte id + protobuf body.
 * Channels: 1 input, 2 sensors, 3 picture, 4 music, 5 spoken guidance, 6 system sounds, 7 microphone. */
#define AA_CHANNELS 8
#define AA_FIRST 1
#define AA_LAST 2
#define AA_BULK 3
#define AA_CONTROL 4
#define AA_ENC 8
#define AA_QUIET_ASK_MS 180000UL   /* nothing received at all: before the phone has asked what this radio can do (it may be asking its user something) */
#define AA_QUIET_FIRST_MS 30000UL  /* ... before the first picture */
#define AA_QUIET_MS 6000UL         /* ... and after it: the phone answers our ping every second, so this is a dead link */
#define AA_MAX_AU 262144UL         /* the player's limit for one picture */
#define VID_BACKLOG 3UL            /* pictures the player may be behind before the phone has to wait */
#define VID_HOLD_MS 400UL          /* but it never waits longer than this for one answer */
#include "live103.h"
static DWORD live_geom,live_started,live_fed,live_touch_sent,live_idr_seen,live_need_idr;
static void live_au(BYTE*,DWORD);static void live_config(const BYTE*,DWORD);static BOOL live_start(void);
static void live_pump(void);static BOOL live_player_gone(void);static DWORD live_waiting(void);static DWORD live_behind(void);
static DWORD pv64(BYTE*,DWORD,DWORD,DWORD);static void mul64(DWORD,DWORD,DWORD*,DWORD*);static void live_reset(void);static void mic_request(DWORD open);static DWORD mic_acked,mic_opens;

static DWORD vid_raw[(AA_MAX_AU+32)/4];         /* channel 3: id + timestamp + picture; starts at +2, so the picture itself is word aligned */
#define vid_msg ((BYTE*)vid_raw+2)
#define VID_CAP (sizeof(vid_raw)-2)
static BYTE ch_msg[AA_CHANNELS][16400];
static DWORD ch_len[AA_CHANNELS],ch_trunc[AA_CHANNELS];
static BYTE plainbuf[4096],txplain[2048];
static DWORD aa_rx_frames,aa_rx_msgs,aa_rx_bytes,aa_dec_err,aa_dec_rc,aa_desync,aa_bad_channel,aa_short;
static DWORD aa_tx_msgs,aa_tx_fail,aa_write_rc,aa_detached,aa_stop_reason,aa_session_ms;
static DWORD sd_req,sd_resp,open_req,open_mask,setup_mask,start_mask,focus_req,focus_sent,sensor_req,input_bind;
static DWORD audio_focus,nav_focus,shutdown_req,acks,av_session[AA_CHANNELS],media_msgs[AA_CHANNELS];
static DWORD unk_count,unk_log[16][4],rx_lost,rx_seen;
static DWORD vid_owed,vid_owed_t,vid_held,vid_held_max,vid_first_ms;
#define TLN_MAX 240
#define TLN_N 13
static DWORD tln_n,tln_last,tln[TLN_MAX][TLN_N];
static DWORD ping_sent,ping_resp,ping_last;
static DWORD aa_verdict_code,aa_t0;
/* damaged data from the phone: messages left out or played anyway, how many in a row, and what the TLS layer had counted before */
static DWORD dmg_msgs,dmg_run,dmg_base[3],ch_bad[AA_CHANNELS];
#define DMG_MAX 8
static DWORD sd_30,sd_t0,bye_ack,prio_high,prio_changes;

static void mcopy(BYTE*d,const BYTE*s,DWORD n){memcpy(d,s,n);}

/* ---- protobuf: varint and length-delimited fields only ---- */
static DWORD pv(BYTE*o,DWORD p,DWORD v){do{BYTE b=(BYTE)(v&0x7f);v>>=7;if(v)b|=0x80;o[p++]=b;}while(v);return p;}
static DWORD pf(BYTE*o,DWORD p,DWORD fieldno,DWORD v){p=pv(o,p,fieldno<<3);return pv(o,p,v);}
static DWORD pm(BYTE*o,DWORD p,DWORD fieldno,const BYTE*d,DWORD n){p=pv(o,p,(fieldno<<3)|2);p=pv(o,p,n);mcopy(o+p,d,n);return p+n;}
static DWORD ps(BYTE*o,DWORD p,DWORD fieldno,const char*s){DWORD n=0;while(s[n])n++;return pm(o,p,fieldno,(const BYTE*)s,n);}
static BOOL pb_varint(const BYTE*b,DWORD n,DWORD*i,DWORD*v){DWORD s=0;*v=0;
 while(*i<n){BYTE c=b[(*i)++];if(s<32)*v|=(DWORD)(c&0x7f)<<s;s+=7;if(!(c&0x80))return TRUE;if(s>63)return FALSE;}
 return FALSE;
}
/* First occurrence of a varint field. */
static BOOL pb_get(const BYTE*b,DWORD n,DWORD want,DWORD*val){
 DWORD i=0,key,v;
 while(i<n){
  if(!pb_varint(b,n,&i,&key))return FALSE;
  switch(key&7){
   case 0:if(!pb_varint(b,n,&i,&v))return FALSE;if((key>>3)==want){*val=v;return TRUE;}break;
   case 1:i+=8;break;
   case 2:if(!pb_varint(b,n,&i,&v)||v>n-i)return FALSE;i+=v;break;
   case 5:i+=4;break;
   default:return FALSE;
  }
 }
 return FALSE;
}

/* ---- transmit: messages are queued as plain text and leave together, one transfer for all answers of a round ----
 * The last message gets a few bytes more, so that the transfer is a multiple of 4 and not of 512: field 1999, which no message
 * has, with a zero written in as many bytes as needed. The phone's protobuf code skips fields it does not know. */
#define TXM_MAX 32
static BYTE txq[4096],txm_buf[4096+16];              /* 16: room for the padding behind the last message */
static DWORD txm_n,txm_used,txm_base,txm_ch[TXM_MAX],txm_fl[TXM_MAX],txm_off[TXM_MAX],txm_len[TXM_MAX],tls_ov=21,tx_batches;   /* tls_ov: what encryption adds, 21 ChaCha20 or 29 AES-GCM, both 1 more than a multiple of 4 */
static BOOL tx_flush(void){
 DWORD i,m,L=0;int w;BOOL ok;
 if(!txm_n)return TRUE;
 for(i=0;i<txm_n;i++){
  if(i==txm_n-1){
   DWORD t=L+4+tls_ov+txm_len[i],pad=(0-t)&3;BYTE*q=txm_buf+txm_off[i]+txm_len[i];
   if(pad==1||pad==2)pad+=4;                                              /* 3 bytes at least: two for the field number */
   if(!((t+pad)&511))pad+=4;
   if(pad){*q++=0xf8;*q++=0x7c;for(m=3;m<pad;m++)*q++=0x80;*q=0;txm_len[i]+=pad;}
  }
  w=tls_write(txm_buf+txm_off[i],txm_len[i]);
  if(w!=(int)txm_len[i]){aa_write_rc=(DWORD)w;goto fail;}
  if(L+4+txm_len[i]+64>sizeof(txq))goto fail;
  m=tls_drain(txq+L+4,sizeof(txq)-L-4);if(!m)goto fail;
  tls_ov=m-txm_len[i];
  txq[L]=(BYTE)txm_ch[i];txq[L+1]=(BYTE)(AA_BULK|AA_ENC|txm_fl[i]);txq[L+2]=(BYTE)(m>>8);txq[L+3]=(BYTE)m;L+=4+m;
  aa_tx_msgs++;
 }
 txm_n=txm_used=txm_base=0;tx_batches++;
 ok=us_tx(txq,L);
 if(!ok){aa_tx_fail++;if(us_detached){aa_detached=1;aa_stop_reason=5;}else aa_stop_reason=13;}
 return ok;
fail:
 txm_n=txm_used=txm_base=0;aa_tx_fail++;aa_stop_reason=13;return FALSE;      /* a record was lost: the cipher sequence no longer fits */
}
static BOOL sess_send(DWORD ch,DWORD flags,DWORD id,const BYTE*body,DWORD n){
 if(n+2>sizeof(txplain)){aa_tx_fail++;return FALSE;}
 if((txm_n>=TXM_MAX-1||txm_base+4+tls_ov+n+2>3400||txm_used+n+2>sizeof(txm_buf)-16)&&!tx_flush())return FALSE;
 txm_ch[txm_n]=ch;txm_fl[txm_n]=flags;txm_off[txm_n]=txm_used;txm_len[txm_n]=n+2;
 txm_buf[txm_used]=(BYTE)(id>>8);txm_buf[txm_used+1]=(BYTE)id;mcopy(txm_buf+txm_used+2,body,n);
 txm_used+=n+2;txm_base+=4+tls_ov+n+2;txm_n++;return TRUE;
}
static BOOL send_status(DWORD ch,DWORD flags,DWORD id,DWORD fieldno,DWORD v){BYTE b[8];return sess_send(ch,flags,id,b,pf(b,0,fieldno,v));}

/* ---- message handlers ---- */
static void unknown(DWORD ch,DWORD id,DWORD fl,DWORD n){
 if(unk_count<16){unk_log[unk_count][0]=ch;unk_log[unk_count][1]=id;unk_log[unk_count][2]=fl;unk_log[unk_count][3]=n;}
 unk_count++;
}
static DWORD sd_audio(BYTE*o,DWORD p,DWORD ch,DWORD type,DWORD rate,DWORD chans){
 BYTE a[64],b[48],c[24];DWORD na,nb,nc;
 nc=pf(c,0,1,rate);nc=pf(c,nc,2,16);nc=pf(c,nc,3,chans);         /* AudioConfig */
 nb=pf(b,0,1,1);nb=pf(b,nb,2,type);nb=pm(b,nb,3,c,nc);            /* AVChannel AUDIO */
 na=pf(a,0,1,ch);na=pm(a,na,3,b,nb);                              /* ChannelDescriptor.av_channel */
 return pm(o,p,1,a,na);
}
#define KEY_NAVIGATION 65538UL                                           /* opens the phone's map application, full screen */
#define KEY_ASSISTANT 84UL                                               /* the voice button: the Assistant listens */
/* The name of the car on the phone. The radio's main program knows the model (NAVCTL.car); these are its own numbers for the cars with this
 * radio. The names of the Hyundais are those of the radio's Bluetooth page, which also makes the difference by option 19; every Kia is
 * just "KIA MOTORS" there. */
static const struct{WORD car;const char*name;}sd_cars[]={{7+19*256,"Hyundai Grand Santa Fe"},{7,"Hyundai Santa Fe"},{11,"Hyundai Veloster"},{12,"Hyundai i30"},{42,"Hyundai i40"},{55,"Hyundai ix35"},
 {19,"Kia cee'd"},{31,"Kia Carens"},{37,"Kia Optima"},{40,"Kia Rio"},{54,"Kia Sorento"},{56,"Kia Sportage"}};
static const char*sd_car(void){
 DWORD i,car=ctl?ctl->car:0;
 for(i=0;i<sizeof(sd_cars)/sizeof(sd_cars[0]);i++)if(sd_cars[i].car==car||sd_cars[i].car==(car&255))return sd_cars[i].name;
 return ctl&&ctl->kia?"Kia Gen1":"Hyundai Gen1";
}
static DWORD sd_nomus;
static DWORD sd_build(BYTE*o){
 BYTE a[96],b[64],c[32];DWORD p=0,na,nb,nc;const char*name=sd_car(),*make=*name=='K'?"Kia":"Hyundai",*model=name+(*name=='K'?4:8);
 nc=pf(c,0,1,800);nc=pf(c,nc,2,480);                              /* TouchConfig */
 nb=pf(b,0,1,KEY_NAVIGATION);nb=pf(b,nb,1,KEY_ASSISTANT);nb=pf(b,nb,1,87);nb=pf(b,nb,1,88);nb=pm(b,nb,2,c,nc);                  /* InputChannel: supported_keycodes, touch_screen_config */
 na=pf(a,0,1,1);na=pm(a,na,4,b,nb);p=pm(o,p,1,a,na);
 nc=pf(c,0,1,13);nb=pm(b,0,1,c,nc);nc=pf(c,0,1,10);nb=pm(b,nb,1,c,nc);   /* DRIVING_STATUS, NIGHT_DATA */
 na=pf(a,0,1,2);na=pm(a,na,2,b,nb);p=pm(o,p,1,a,na);
 sd_30=ctl&&ctl->video_30;
 nc=pf(c,0,1,1);nc=pf(c,nc,2,sd_30?2:1);nc=pf(c,nc,3,0);nc=pf(c,nc,4,0);nc=pf(c,nc,5,140);   /* VideoConfig 480p, 1 = 60 / 2 = 30 fps, dpi 140 */
 nb=pf(b,0,1,3);nb=pm(b,nb,4,c,nc);nb=pf(b,nb,5,1);               /* AVChannel VIDEO, available_while_in_call */
 na=pf(a,0,1,3);na=pm(a,na,3,b,nb);p=pm(o,p,1,a,na);
 p=sd_audio(o,p,5,1,16000,1);                                     /* spoken guidance */
 sd_nomus=ctl&&ctl->no_music;
 if(!sd_nomus)p=sd_audio(o,p,4,3,48000,2);                        /* music (and news, podcasts, ...); not offered: the phone plays it itself */
 p=sd_audio(o,p,6,2,16000,1);                                     /* system sounds */
#ifndef NO_MIC
 /* the phone refuses a unit without a microphone entry ("Critical error 2 detail: 24 msg: No audio/mic"); opened only while the phone listens */
 nc=pf(c,0,1,16000);nc=pf(c,nc,2,16);nc=pf(c,nc,3,1);nb=pf(b,0,1,1);nb=pm(b,nb,2,c,nc);nb=pf(b,nb,3,1);
 na=pf(a,0,1,7);na=pm(a,na,5,b,nb);p=pm(o,p,1,a,na);
#endif
 p=ps(o,p,2,name);p=ps(o,p,3,model);p=ps(o,p,4,"2013");p=ps(o,p,5,"0");p=pf(o,p,6,1);
 p=ps(o,p,7,make);p=ps(o,p,8,"GEN15");p=ps(o,p,9,"103");p=ps(o,p,10,"1.03");p=pf(o,p,11,0);p=pf(o,p,12,0);p=ps(o,p,13,name);
 return p;
}
static void control_msg(DWORD id,const BYTE*b,DWORD n){
 BYTE o[512];DWORD v=0;
 if(id==0x0005){sd_req++;sd_t0=GetTickCount();if(sess_send(0,0,0x0006,o,sd_build(o)))sd_resp++;}
 else if(id==0x000b)sess_send(0,0,0x000c,b,n);                            /* PingResponse echoes the timestamp */
 else if(id==0x000c)ping_resp++;
 else if(id==0x000d){nav_focus++;send_status(0,0,0x000e,1,2);}
 else if(id==0x000f){shutdown_req++;sess_send(0,0,0x0010,o,0);aa_stop_reason=6;}
 else if(id==0x0010)bye_ack=1;
 else if(id==0x0011)return;                                               /* voice session of the Assistant: not used */
 else if(id==0x0012){audio_focus++;pb_get(b,n,1,&v);send_status(0,0,0x0013,1,au_focus(v));}
 else unknown(0,id,0,n);
}
static DWORD night_asked,night_sent;                                       /* the phone wants to know about day and night; what it was told last */
static void sensor_event(DWORD type){
 BYTE o[16],c[8];
 if(type==13)sess_send(2,0,0x8003,o,pm(o,0,13,c,pf(c,0,1,0)));             /* driving status 0 */
 else if(type==10){
  night_asked=1;night_sent=ctl&&ctl->night;sess_send(2,0,0x8003,o,pm(o,0,10,c,pf(c,0,1,night_sent)));
  add(night_sent?L"Night":L"Day");field(L" for the phone, ms ",GetTickCount()-aa_t0);
 }
}
/* mode 1 = projected (picture wanted), 2 = native (radio screen: the phone stops the video, the session stays) */
static void video_focus_send(DWORD mode,DWORD unsolicited){BYTE o[8];DWORD p=pf(o,0,1,mode);p=pf(o,p,2,unsolicited);if(sess_send(3,0,0x8008,o,p))focus_sent++;}
static void media_ack(DWORD ch,DWORD n){BYTE o[16];DWORD p=pf(o,0,1,av_session[ch]);p=pf(o,p,2,n);if(sess_send(ch,0,0x8004,o,p))acks+=n;}
/* The phone may have four pictures unanswered. A picture is answered when the player has nearly caught up, not when it has
 * arrived: if the radio cannot follow, the phone leaves pictures out and what is on the screen stays current. */
static void vid_ack(void){
 DWORD now;
 if(!vid_owed)return;
 if(live_behind()<=VID_BACKLOG){while(vid_owed){media_ack(3,1);vid_owed--;}return;}
 now=GetTickCount();
 if(!vid_held++)vid_held_max=0;
 if((DWORD)(now-vid_owed_t)>=VID_HOLD_MS){media_ack(3,1);vid_owed--;vid_owed_t=now;}
 if((DWORD)(now-vid_owed_t)>vid_held_max)vid_held_max=now-vid_owed_t;
}
static void av_msg(DWORD ch,DWORD id,BYTE*b,DWORD n,DWORD fl){
 BYTE o[16];DWORD p,v=0;
 if(id==0x8000){p=pf(o,0,1,2);p=pf(o,p,2,4);p=pf(o,p,3,0);if(sess_send(ch,0,0x8003,o,p))setup_mask|=1UL<<ch;if(ch==3)car_focus_setup();}   /* OK, max_unacked 4, config 0 */
 else if(id==0x8001){if(pb_get(b,n,1,&v))av_session[ch]=v;start_mask|=1UL<<ch;}
 else if(id==0x8002)return;                                               /* stop: nothing to do */
 else if(id==0x8007&&ch==3){focus_req++;pb_get(b,n,2,&v);car_focus_request(v);}
 else if(id==0x8005&&ch==7){pb_get(b,n,1,&v);mic_request(v);}             /* the phone starts (1) or stops (0) listening */
 else if(id==0x8004&&ch==7)mic_acked++;
 else if(id==0x0000||id==0x0001){
  media_msgs[ch]++;
  if(ch==3){
   if(id==0x0001){live_config(b,n);car_config(b,n);media_ack(3,1);}
   else{
    if(n>8&&!ch_trunc[3]){tm_in(TM_VIDEO);live_au(b+8,n-8);tm_out(TM_VIDEO);if(!vid_first_ms)vid_first_ms=GetTickCount()-aa_t0+1;}
    if(!vid_owed++)vid_owed_t=GetTickCount();
    vid_ack();
   }
   return;
  }
  if(id==0x0000&&ch>=4&&ch<=6&&n>8&&!ch_trunc[ch]){tm_in(TM_SOUND);au_play(ch-4,b+8,n-8);tm_out(TM_SOUND);}
  media_ack(ch,1);
 }
 else unknown(ch,id,fl,n);
}
static void aa_message(DWORD ch,DWORD fl){
 BYTE*b=ch==3?vid_msg:ch_msg[ch];DWORD n=ch_len[ch],id,v=0;
 aa_rx_msgs++;
 if(n<2){aa_short++;return;}
 id=((DWORD)b[0]<<8)|b[1];b+=2;n-=2;
 if(ch&&id==0x0007){open_req++;if(send_status(ch,AA_CONTROL,0x0008,1,0))open_mask|=1UL<<ch;return;}
 if(ch==0)control_msg(id,b,n);
 else if(ch==1&&id==0x8002){input_bind++;send_status(1,0,0x8003,1,0);}
 else if(ch==2&&id==0x8001){sensor_req++;pb_get(b,n,1,&v);send_status(2,0,0x8002,1,0);sensor_event(v);}
 else if(ch>=3)av_msg(ch,id,b,n,fl);
 else unknown(ch,id,fl,n);
}
/* A message whose content did not arrive whole (rare: only when a word in the middle was wrong). Answered like any other, so that
 * the phone goes on. Sound is played anyway: four wrong bytes are a click, a gap is worse. */
static void aa_damaged(DWORD ch,DWORD fl){
 dmg_msgs++;
 if(ch==3){media_ack(3,1);if(live_idr_seen)live_need_idr=1;return;}                  /* pictures go on with the next key frame */
 if(ch>=4&&ch<=6&&ch_len[ch]>2&&!ch_msg[ch][0]&&ch_msg[ch][1]<2){aa_message(ch,fl);return;}
}
static void aa_frame(DWORD ch,DWORD fl,const BYTE*p,DWORD n){
 DWORD t=fl&3,cap,room,bad=tls_damage[1];BYTE*b;int r;
 aa_rx_frames++;
 if(ch>=AA_CHANNELS){aa_bad_channel++;b=NULL;cap=0;}
 else{
  b=ch==3?vid_msg:ch_msg[ch];cap=ch==3?VID_CAP:sizeof(ch_msg[0]);
  if(t==AA_FIRST||t==AA_BULK)ch_len[ch]=ch_trunc[ch]=ch_bad[ch]=0;
 }
 if(fl&AA_ENC){
  /* every encrypted frame, any channel, in order: keeps the TLS sequence. Decrypted straight to its place. */
  if(tls_feed(p,n)!=n){aa_dec_err++;aa_stop_reason=8;return;}
  for(;;){
   room=b?cap-ch_len[ch]:0;if(room>16384)room=16384;                      /* the most HYTLS_Read takes, and the longest record */
   tm_in(TM_TLS);r=room?tls_read(b+ch_len[ch],room):tls_read(plainbuf,sizeof(plainbuf));tm_out(TM_TLS);
   if(r>0){if(room)ch_len[ch]+=(DWORD)r;else if(b)ch_trunc[ch]=1;continue;}
   if(r!=TLS_WANT_READ){aa_dec_err++;aa_dec_rc=(DWORD)r;aa_stop_reason=8;return;}
   break;
  }
  if(tls_damage[1]!=bad){if(b)ch_bad[ch]=1;if(++dmg_run>=DMG_MAX){aa_stop_reason=8;return;}}else dmg_run=0;      /* one after the other: that is no damage, the two sides are apart */
 }else if(b){room=cap-ch_len[ch];if(n>room){ch_trunc[ch]=1;n=room;}mcopy(b+ch_len[ch],p,n);ch_len[ch]+=n;}
 if((t==AA_LAST||t==AA_BULK)&&b){if(ch_bad[ch])aa_damaged(ch,fl);else aa_message(ch,fl);}
}
static void sess_parse(void){
 DWORD off=0,fl,hdr,size;
 while(stream_len-off>=4&&!aa_stop_reason){
  fl=stream[off+1];hdr=((fl&3)==AA_FIRST)?8:4;size=((DWORD)stream[off+2]<<8)|stream[off+3];
  if(hdr+size>sizeof(stream)-16384){aa_desync=1;aa_stop_reason=9;break;}
  if(stream_len-off<hdr+size)break;
  aa_frame(stream[off],fl,stream+off+hdr,size);
  off+=hdr+size;
 }
 if(off){if(off<stream_len)memmove(stream,stream+off,stream_len-off);stream_len-=off;}
}

static void tln_snap(void){
 DWORD*e;if(tln_n>=TLN_MAX)return;
 e=tln[tln_n++];e[0]=GetTickCount()-aa_t0;e[1]=aa_rx_bytes;e[2]=media_msgs[3];e[3]=acks;e[4]=live_behind();e[5]=vid_held;e[6]=tls_damage[0]-dmg_base[0];e[7]=dmg_msgs;
 e[8]=tm_ms[TM_RECV];e[9]=tm_ms[TM_SEND];e[10]=tm_ms[TM_TLS];e[11]=tm_ms[TM_VIDEO];e[12]=tm_ms[TM_SLEEP];
}
static void aa_session(void){
 DWORD t0=GetTickCount(),now,r,last_rx=t0,before,i,k,work_t=t0,miss=0;aa_t0=t0;bye_ack=0;tm_reset();
 add(L"\r\n=== AA SESSION ===\r\n");
 live_geom=1;for(i=0;i<3;i++)dmg_base[i]=tls_damage[i];                       /* full screen 800x480 */
 log_hold=1;car_session_begin();
 sess_parse();tx_flush();
 while(!aa_stop_reason){
  now=GetTickCount();
  if((DWORD)(now-last_rx)>(vid_first_ms?AA_QUIET_MS:sd_resp?AA_QUIET_FIRST_MS:AA_QUIET_ASK_MS)){aa_stop_reason=11;break;}
  car_tick();if(aa_stop_reason)break;
  if(sd_resp&&(DWORD)(now-ping_last)>=1000){BYTE o[16];DWORD lo,hi,p;ping_last=now;mul64(now,1000,&lo,&hi);
   o[0]=0x08;p=pv64(o,1,lo,hi);if(sess_send(0,0,0x000b,o,p))ping_sent++;}
  if((DWORD)(now-tln_last)>=5000){tln_last=now;tln_snap();}
  live_pump();vid_ack();tx_flush();if(aa_stop_reason)break;
  before=us_delivered;r=us_pump();
  if(r==0xffffffffUL||r==163){aa_stop_reason=7;break;}
  if(r==168){aa_detached=1;aa_stop_reason=5;}
  if(r==161&&++rx_lost>=100){aa_stop_reason=12;break;}      /* accessory no longer bound */
  if(us_delivered!=before){aa_rx_bytes+=us_delivered-before;last_rx=rx_seen=GetTickCount();miss=0;}
  /* always look: bytes may also have come in while something was being sent */
  if(stream_len>=4&&!aa_stop_reason){sess_parse();tx_flush();}
  if(us_delivered!=before){
   /* above the player's priority a busy stretch must end: the other programs get their turn every 15 ms */
   if((DWORD)(GetTickCount()-work_t)>=15){tm_in(TM_SLEEP);Sleep(1);tm_out(TM_SLEEP);work_t=GetTickCount();}else Sleep(0);
  }else{tm_in(TM_SLEEP);Sleep((DWORD)(now-last_rx)>1000?5:++miss<=4?1:2);tm_out(TM_SLEEP);work_t=GetTickCount();}
 }
 /* ended by us, or something went wrong while the link is still there: say goodbye as a factory unit does (an abruptly closed
  * session can hang the phone's server) */
 if(sd_resp&&(aa_stop_reason==8||aa_stop_reason==9||aa_stop_reason==11||aa_stop_reason==15||aa_stop_reason==16)){
  BYTE o[4];DWORD why=aa_stop_reason,w0=GetTickCount();
  if(sess_send(0,0,0x000f,o,pf(o,0,1,1))){tx_flush();
   while(!bye_ack&&(DWORD)(GetTickCount()-w0)<500){aa_stop_reason=0;r=us_pump();if(r==140)sess_parse();else if(r!=167)break;else Sleep(2);tx_flush();}}
  aa_stop_reason=why;
 }
 tln_snap();aa_session_ms=GetTickCount()-t0;
 car_session_end();log_hold=0;                                 /* the picture goes away before the report is written */
 field(L"Session stop reason: ",aa_stop_reason);
 add(L"(5=detached 6=shutdown 7=receive error 8=decrypt error 9=frame desync 11=phone quiet 12=accessory lost 13=send stuck 15=ended from the menu 16=picture setting changed)\r\n");
 field(L"Goodbye answered by the phone: ",bye_ack);field(L"Pictures a second asked for: ",sd_30?30:60);
 tm_report();
 field(L"Session ms: ",aa_session_ms);field(L"Bytes received: ",aa_rx_bytes);field(L"First picture at ms: ",vid_first_ms);
 field(L"Frames: ",aa_rx_frames);field(L"Messages: ",aa_rx_msgs);field(L"Decrypt errors: ",aa_dec_err);hf(L"Last decrypt result: ",aa_dec_rc);
 field(L"Frame desync: ",aa_desync);field(L"Bad channel frames: ",aa_bad_channel);field(L"Messages sent: ",aa_tx_msgs);field(L"Send batches: ",tx_batches);
 field(L"Send failures: ",aa_tx_fail);field(L"Priority changes: ",prio_changes);
 field(L"Loops with an answer held back (player behind): ",vid_held);field(L" longest at the end (ms): ",vid_held_max);
 field(L"Service discovery: ",sd_resp);hf(L"Channels opened (bit mask): ",open_mask);hf(L"AV setup answered (mask): ",setup_mask);
 field(L"Video focus requests: ",focus_req);field(L"Video focus sent: ",focus_sent);field(L"Pings sent: ",ping_sent);field(L"Ping answers: ",ping_resp);
 field(L"Audio focus requests: ",audio_focus);field(L"Media ACKs sent: ",acks);field(L"Unknown messages: ",unk_count);
 for(i=0;i<unk_count&&i<16;i++){field(L" channel ",unk_log[i][0]);hf(L" id ",unk_log[i][1]);field(L" length ",unk_log[i][3]);}
 for(i=1;i<AA_CHANNELS;i++)if(media_msgs[i]){add(L"Media messages, channel ");dec(i);field(L": ",media_msgs[i]);}
 checkpoint();
 field(L"Damaged records, only the check value (harmless): ",tls_damage[0]-dmg_base[0]);field(L" wrong bytes in them: ",tls_damage[2]-dmg_base[2]);
 field(L"Damaged records, content: ",tls_damage[1]-dmg_base[1]);field(L" messages: ",dmg_msgs);
 us_report();
 add(L"--- TIMELINE every 5 s (ms, bytes, pictures, ACKs, pictures the player is behind, held loops, damaged check values, damaged messages, ms in receive / send / decrypt / picture / sleep) ---\r\n");
 for(i=0;i<tln_n;i++){for(k=0;k<TLN_N;k++){if(k)add(L" ");dec(tln[i][k]);}nl();if(i%16==15)checkpoint();}
 checkpoint();
 aa_verdict_code=live_fed?7:(start_mask&8)||media_msgs[3]?4:open_mask?3:sd_resp?2:1;
}

/* Next attempt in the same process (driver stays loaded): every per-attempt variable of tls103.c and this file back to its
 * start value; the big buffers need no clearing (their lengths are reset). */
static void session_reset(void){
 DWORD i;
 stream_len=msg_len=msg_total=msg_flags=msg_partial=tls_cap_len=0;
 tls_dll=tls_selftest=tls_creds=tls_open=tls_first_step=tls_hello=tls_steps=tls_last_step=tls_done=0;
 tls_auth_sent=tls_peer_flags=tls_last_error=tls_rx_frames=tls_rx_msgs=tls_rx_tls_msgs=tls_rx_other=0;
 tls_tx_msgs=tls_rx_bytes=tls_polls=tls_detached=tls_fail=tls_after_auth_id=tls_after_auth_flags=tls_after_auth_len=0;
 tls_send_fail=tls_close=tls_verdict_code=0;
 for(i=0;i<AA_CHANNELS;i++){ch_len[i]=ch_trunc[i]=ch_bad[i]=av_session[i]=media_msgs[i]=0;}
 dmg_msgs=dmg_run=tls_flights=tls_flight_odd=0;
 aa_rx_frames=aa_rx_msgs=aa_rx_bytes=aa_dec_err=aa_dec_rc=aa_desync=aa_bad_channel=aa_short=0;
 aa_tx_msgs=aa_tx_fail=aa_write_rc=aa_detached=aa_stop_reason=aa_session_ms=0;
 sd_req=sd_resp=open_req=open_mask=setup_mask=start_mask=focus_req=focus_sent=sensor_req=input_bind=night_asked=0;
 audio_focus=nav_focus=shutdown_req=acks=unk_count=rx_lost=ping_sent=ping_resp=ping_last=0;
 vid_owed=vid_owed_t=vid_held=vid_held_max=vid_first_ms=0;
 txm_n=txm_used=txm_base=tx_batches=0;tls_ov=21;tln_n=tln_last=0;
 aa_verdict_code=aa_t0=0;live_reset();
}

#include "live_aa103.c"
