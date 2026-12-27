/* i40 Maps variant, changed 2026-12-27 from Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0, (C) kvonloraque): see README.txt */
/* Spoken guidance on the radio. Included into HyundaiDiag103.c after aa103.c.
 *
 * The radio has two wave devices (from its own programs): 0 = where Blue.exe plays Bluetooth music (stereo; heard
 * while Lisa's audio source is Bluetooth), 1 = where the navigation speaks (mono), laid over ANY source by the MICOM
 * after the navigation asked Lisa for the voice channel: LISA 0x8321 cmd 0x21 (request) / 0x22 (release).
 * Spoken guidance (channel 5, 16 kHz mono) -> device 1 with the voice channel, as the factory navigation does.
 * Music (4, 48 kHz stereo) -> device 0, system sounds (6) -> device 1.
 *
 * No threads: data is queued as it arrives, a short silence first (after each gap) is the cushion against a busy loop. */
#define AU_SLOTS 32
#define AU_SLOT_BYTES 16384UL
typedef struct {
 HWAVEOUT h;DWORD dev,irate,ichans,orate,ochans,next,last,bad_tick,phase;long prev;
 DWORD msgs,bytes,starts,dropped,werr,open_rc,queue_max;
 WAVEHDR hdr[AU_SLOTS];
} AU;
static AU au[3];static BYTE au_buf[3][AU_SLOTS][AU_SLOT_BYTES];
static DWORD au_mode,au_voice_on,au_voice_req,au_trim;

/* ---- the radio's audio source and Android Auto's audio focus ----
 * Lisa publishes the current source as byte 0 of "StatusBarSharedMemory": 0 FM, 1 AM, 2 CD, 3 USB, 4 iPod, 5 Bluetooth, 6 AUX. Read only.
 * The phone's music is heard on 5 only. When it starts while the radio plays FM, AM or AUX, the launcher is asked to switch to 5; a CD, a USB
 * stick or an iPod would go on underneath, so there the phone is told to pause and the launcher shows a note. When the source leaves 5 (RADIO
 * pressed) the phone loses the focus and pauses; coming back returns it.
 * Decided by the sound itself, not by the request for focus: phones ask for that without playing anything. */
#define SRC_EARLY_MS 10000UL                                /* music this soon after connecting, before any touch: the phone has started it, not the user */
static const volatile BYTE*src_mem;static DWORD src_now=99,src_cand=99,src_tick,src_count,car_assist_n,foc_music,foc_taken,foc_lost_t,foc_again,mus_t,mus_run,ask_t,ask_n,ask_refused,foc_logged;
static void src_open(void){
 HANDLE h;if(src_mem)return;
 h=CreateFileMappingW(INVALID_HANDLE_VALUE,NULL,PAGE_READWRITE,0,0,L"StatusBarSharedMemory");   /* size 0: only if Lisa made it */
 if(h){src_mem=(const volatile BYTE*)MapViewOfFile(h,FILE_MAP_READ,0,0,0);if(!src_mem)CloseHandle(h);}
}
static void foc_send(DWORD state){BYTE b[8];DWORD p=pf(b,0,1,state);p=pf(b,p,2,1);sess_send(0,0,0x0013,b,p);}   /* unsolicited */
static void foc_note(const WCHAR*what,DWORD v){
 if(foc_logged++>=80)return;
 add(what);dec(v);add(L", radio source ");dec(src_now);field(L", ms ",GetTickCount()-aa_t0);
}
static void foc_lose(const WCHAR*why){foc_send(3);foc_taken=1;foc_lost_t=GetTickCount();ask_t=0;foc_note(why,ask_n);}
/* A request from the phone: 1 = music, 2 = something short, 3 = guidance, 4 = done. Returns the answer: 1 granted, 3 lost; while the radio
 * has the sound, 2 and 7 = only for this moment, only guidance - so that the paused music does not take it for its own. */
static DWORD au_focus(DWORD type){
 foc_note(L"Audio focus asked for: ",type);
 if(type==4){foc_music=foc_taken=0;return 3;}
 if(type==1){foc_music=1;foc_taken=foc_again=ask_t=0;return 1;}
 return !foc_taken?1:type==2?2:type==3?7:1;
}
static void src_poll(void){
 DWORD s,was,now=GetTickCount(),flows;
 if(!src_mem||(DWORD)(now-src_tick)<100)return;
 src_tick=now;s=src_mem[0];
 if(s!=src_cand){src_cand=s;src_count=0;return;}
 if(src_count<3){src_count++;return;}
 was=src_now;src_now=s;flows=mus_run>=3&&(DWORD)(now-mus_t)<400;
 if(au_mode||s>6||sd_nomus)return;                                       /* music not offered: what the phone plays itself is not our business */
 if(s==5){ask_t=0;if(foc_taken){foc_send(1);foc_taken=0;foc_note(L"Audio focus given back ",foc_music);}return;}
 if(was==5){if(foc_music||flows)foc_lose(L"The radio plays again, the phone pauses ");return;}
 if(!flows||(!foc_music&&mus_run<60))return;                          /* not for a beep: without the request for music, only after a while */
 if(foc_taken){if((DWORD)(now-foc_lost_t)>2000&&foc_again<5){foc_again++;foc_lose(L"The phone still plays ");}return;}
 if(ask_t){if((DWORD)(now-ask_t)>2500){ask_refused++;foc_lose(L"The radio did not switch ");if(ctl->want_visible)ctl->hint++;}return;}
 if((DWORD)(now-sd_t0)<SRC_EARLY_MS&&!live_touch_sent&&!car_assist_n&&!ctl->phone_first){foc_lose(L"Music right after connecting, the radio stays ");return;}
 if(s>=2&&s<=4){ask_refused++;foc_lose(L"The radio plays a disc or a USB stick ");if(ctl->want_visible)ctl->hint++;return;}
 ask_t=now|1;ask_n++;ctl->play++;foc_note(L"Music from the phone, switch asked for ",ask_n);
}

static DWORD au_inflight(AU*a){
 DWORD i,n=0;for(i=0;i<AU_SLOTS;i++)if(a->hdr[i].dwFlags&&!(a->hdr[i].dwFlags&WHDR_DONE))n++;return n;
}
static void au_close(AU*a){
 DWORD i;
 if(!a->h)return;
 waveOutReset(a->h);
 for(i=0;i<AU_SLOTS;i++){if(a->hdr[i].dwFlags)waveOutUnprepareHeader(a->h,&a->hdr[i],sizeof(WAVEHDR));a->hdr[i].dwFlags=0;}
 waveOutClose(a->h);a->h=NULL;
}
/* The stream's own format first; the formats the radio's programs use as a fallback (converted below). */
static BOOL au_open(AU*a){
 DWORD f[4][2],i;WAVEFORMATEX w;
 f[0][0]=a->irate;f[0][1]=a->ichans;f[1][0]=44100;f[1][1]=a->ichans;f[2][0]=44100;f[2][1]=1;f[3][0]=22050;f[3][1]=1;
 for(i=0;i<4;i++){
  w.wFormatTag=WAVE_FORMAT_PCM;w.nChannels=(WORD)f[i][1];w.nSamplesPerSec=f[i][0];w.wBitsPerSample=16;
  w.nBlockAlign=(WORD)(2*f[i][1]);w.nAvgBytesPerSec=f[i][0]*w.nBlockAlign;w.cbSize=0;
  a->h=NULL;a->open_rc=waveOutOpen(&a->h,a->dev,&w,0,0,CALLBACK_NULL);
  if(!a->open_rc&&a->h){
   a->orate=f[i][0];a->ochans=f[i][1];a->next=a->phase=0;
   add(L"Sound: channel ");dec((DWORD)(a-au)+4);add(L" -> device ");dec(a->dev);add(L", ");dec(a->orate);field(L" Hz, channels ",a->ochans);checkpoint();
   return TRUE;
  }
  a->h=NULL;
 }
 a->bad_tick=GetTickCount();add(L"Sound: no format accepted, channel ");dec((DWORD)(a-au)+4);field(L", last error ",a->open_rc);checkpoint();
 return FALSE;
}
static void au_submit(AU*a,DWORD slot,DWORD bytes){
 WAVEHDR*h=&a->hdr[slot];
 if(h->dwFlags)waveOutUnprepareHeader(a->h,h,sizeof(*h));
 memset(h,0,sizeof(*h));
 h->lpData=(LPSTR)au_buf[a-au][slot];h->dwBufferLength=bytes;
 if(waveOutPrepareHeader(a->h,h,sizeof(*h))||waveOutWrite(a->h,h,sizeof(*h))){a->werr++;h->dwFlags=0;return;}
 a->next=(slot+1)%AU_SLOTS;
}
static BOOL au_free(AU*a){DWORD f=a->hdr[a->next].dwFlags;return !f||(f&WHDR_DONE);}
static void au_silence(AU*a,DWORD ms){
 DWORD left=a->orate*ms/1000*2*a->ochans,k,was;
 while(left&&au_free(a)){k=left>AU_SLOT_BYTES?AU_SLOT_BYTES:left;memset(au_buf[a-au][a->next],0,k);left-=k;was=a->werr;au_submit(a,a->next,k);if(a->werr!=was)return;}
}
static void au_voice(DWORD on){
 HWND l;
 if(au_voice_on==on)return;
 l=FindWindowW(L"LISA",NULL);if(l)PostMessageW(l,0x8321,on?0x21:0x22,0);
 au_voice_on=on;if(on)au_voice_req++;
}
/* One message of PCM from the phone. */
static void au_play(DWORD k,const BYTE*p,DWORD n){
 AU*a=&au[k];DWORD now=GetTickCount(),q,frames,i,o,fi,den=1,step,avail,was;short*out;const short*in=(const short*)p;
 if(!n)return;
 a->msgs++;a->bytes+=n;
 if(!k){mus_run=(DWORD)(now-mus_t)<500?mus_run+1:1;mus_t=now;}
 if(!a->h){if(a->bad_tick&&(DWORD)(now-a->bad_tick)<3000)return;if(!au_open(a))return;}
 q=au_inflight(a);if(q>a->queue_max)a->queue_max=q;
 /* after a stall the phone sends the music backlog at once: drop down to 11 blocks, or the sound stays behind the picture */
 if(k==0){if(q>=18)au_trim=1;else if(q<=11)au_trim=0;if(au_trim){a->dropped++;return;}}
 if(a->dev==1)au_voice(1);
 if(!q){a->starts++;a->prev=0;a->phase=0;au_silence(a,k?200:400);}        /* first data or after a gap: cushion (and channel switch) */
 a->last=now;
 if(k==0&&au[1].last&&(DWORD)(now-au[1].last)<900)den=au_mode?3:2;        /* music steps back while the phone speaks */
 frames=n/(2*a->ichans);if(!frames)return;
 step=(((a->irate<<12)/a->orate)<<4)+((((a->irate<<12)%a->orate)<<4)/a->orate);   /* 16.16 input frames per output frame */
 if(a->irate==a->orate)step=0x10000UL;
 fi=a->phase;
 while((fi>>16)<frames){
  if(!au_free(a)){a->dropped++;a->phase=0;return;}                    /* queue full: the radio plays slower than the phone sends */
  out=(short*)au_buf[k][a->next];avail=AU_SLOT_BYTES/(2*a->ochans);
  if(step==0x10000UL&&a->ichans==a->ochans&&den==1){                  /* same format: just copy */
   i=fi>>16;o=frames-i<avail?frames-i:avail;memcpy(out,in+i*a->ichans,o*2*a->ichans);fi+=o<<16;
  }else for(o=0;o<avail&&(fi>>16)<frames;o++,fi+=step){
   i=fi>>16;
   if(a->ichans==2){long l=in[2*i],r=in[2*i+1];
    if(a->ochans==2){out[2*o]=(short)(l/(long)den);out[2*o+1]=(short)(r/(long)den);}
    else out[o]=(short)((l+r)/2/(long)den);}
   else{long s=in[i];if(step!=0x10000UL){long s0=i?in[i-1]:a->prev;s=s0+(((s-s0)*(long)((fi>>4)&0xfff))>>12);}   /* one sample late: no seam between messages */
    if(a->ochans==2)out[2*o]=out[2*o+1]=(short)s;else out[o]=(short)s;}
  }
  was=a->werr;au_submit(a,a->next,o*2*a->ochans);if(a->werr!=was)return;
 }
 a->phase=fi-(frames<<16);a->prev=in[frames*a->ichans-1];
}
static void au_setup(void){
 static const DWORD rate[3]={48000,16000,16000},ch[3]={2,1,1};DWORD k;
 for(k=0;k<3;k++){au[k].irate=rate[k];au[k].ichans=ch[k];au[k].dev=k||au_mode?1:0;}
}
static void au_begin(void){
 memset(au,0,sizeof(au));
 au_voice_on=au_voice_req=0;au_mode=ctl->audio_mode?1:0;au_trim=0;au_setup();
 src_open();src_now=src_cand=99;src_count=0;foc_music=foc_taken=foc_again=mus_t=mus_run=ask_t=ask_n=ask_refused=foc_logged=car_assist_n=0;mic_opens=0;
}
/* ---- the car's microphone for the Assistant (channel 7), from the original project ----
 * As the radio's own voice program records (Snowball.exe): wave input device 1, 16 kHz, 16 bit, mono - the format announced to the
 * phone. The phone says when to listen; blocks of 32 ms are sent as they fill.
 * A sound block must not be the last message of a transfer: tx_flush() pads that one, and the padding would be heard. So a ping goes
 * right behind each block, in the same transfer. */
#define MIC_SLOTS 16
#define MIC_BYTES 1024
static HWAVEIN mic_h;static WAVEHDR mic_hdr[MIC_SLOTS];static BYTE mic_buf[MIC_SLOTS][MIC_BYTES];
static DWORD mic_next,mic_sent,mic_rc,mic_dev,mic_peak,mic_drop;
static void mic_close(void){
 DWORD i;if(!mic_h)return;
 waveInStop(mic_h);waveInReset(mic_h);
 for(i=0;i<MIC_SLOTS;i++)if(mic_hdr[i].dwFlags)waveInUnprepareHeader(mic_h,&mic_hdr[i],sizeof(WAVEHDR));
 waveInClose(mic_h);mic_h=NULL;
 add(L"Microphone closed: blocks ");dec(mic_sent);add(L", acknowledged ");dec(mic_acked);add(L", dropped ");dec(mic_drop);field(L", loudest sample ",mic_peak);checkpoint();
}
static void mic_give(DWORD i){
 WAVEHDR*h=&mic_hdr[i];memset(h,0,sizeof(*h));h->lpData=(LPSTR)mic_buf[i];h->dwBufferLength=MIC_BYTES;
 if(waveInPrepareHeader(mic_h,h,sizeof(*h))||waveInAddBuffer(mic_h,h,sizeof(*h)))h->dwFlags=0;
}
static void mic_start(void){
 WAVEFORMATEX w;DWORD i,k;static const DWORD dev[2]={1,0};
 mic_close();
 w.wFormatTag=WAVE_FORMAT_PCM;w.nChannels=1;w.nSamplesPerSec=16000;w.wBitsPerSample=16;w.nBlockAlign=2;w.nAvgBytesPerSec=32000;w.cbSize=0;
 for(k=0;k<2;k++){mic_h=NULL;mic_dev=dev[k];mic_rc=waveInOpen(&mic_h,dev[k],&w,0,0,CALLBACK_NULL);if(!mic_rc&&mic_h)break;mic_h=NULL;}
 mic_opens++;mic_next=mic_sent=mic_acked=mic_peak=mic_drop=0;
 add(L"Microphone open: result ");dec(mic_rc);field(L", device ",mic_dev);checkpoint();
 if(!mic_h)return;
 for(i=0;i<MIC_SLOTS;i++)mic_give(i);
 waveInStart(mic_h);
}
static void mic_request(DWORD open){                     /* accepted even without a device: silence, not a broken session */
 BYTE o[8];DWORD p;
 if(open)mic_start();else mic_close();
 p=pf(o,0,1,0);p=pf(o,p,2,0);sess_send(7,0,0x8006,o,p);
}
static void mic_tick(void){
 static BYTE m[8+MIC_BYTES];BYTE o[16];DWORD n,i,lo,hi;
 while(mic_h&&(mic_hdr[mic_next].dwFlags&WHDR_DONE)){
  n=mic_hdr[mic_next].dwBytesRecorded;if(n>MIC_BYTES)n=MIC_BYTES;n&=~1UL;
  if(n){
   for(i=0;i<n;i+=2){long s=*(short*)(mic_buf[mic_next]+i);DWORD a=(DWORD)(s<0?-s:s);if(a>mic_peak)mic_peak=a;}
   if(mic_sent-mic_acked<40){
    if(txm_n>TXM_MAX-4||txm_base+MIC_BYTES+200>3400)tx_flush();             /* room for both, so that nothing is sent between them */
    mul64(GetTickCount(),1000,&lo,&hi);
    for(i=0;i<4;i++){m[i]=(BYTE)(hi>>(24-8*i));m[4+i]=(BYTE)(lo>>(24-8*i));}
    mcopy(m+8,mic_buf[mic_next],n);if(sess_send(7,0,0x0000,m,8+n))mic_sent++;
    o[0]=0x08;if(sess_send(0,0,0x000b,o,pv64(o,1,lo,hi)))ping_sent++;
   }else mic_drop++;
  }
  waveInUnprepareHeader(mic_h,&mic_hdr[mic_next],sizeof(WAVEHDR));mic_give(mic_next);
  mic_next=(mic_next+1)%MIC_SLOTS;
 }
}
/* Every session loop: give the voice channel back ~1 s after the last spoken data. */
static void au_tick(void){
 DWORD k,now,busy=0;
 mic_tick();
 src_poll();
 if(!au_voice_on)return;
 now=GetTickCount();
 for(k=0;k<3;k++)if(au[k].dev==1&&au[k].h&&(au_inflight(&au[k])||(DWORD)(now-au[k].last)<1000))busy=1;
 if(!busy)au_voice(0);
}
static void au_end(void){
 DWORD k;
 for(k=0;k<3;k++)au_close(&au[k]);
 au_voice(0);mic_close();
 add(L"=== SOUND (channel: messages, bytes, starts after a gap, dropped, write errors, longest queue, last open result) ===\r\n");
 for(k=0;k<3;k++){AU*a=&au[k];if(!a->msgs)continue;add(L" ");dec(k+4);add(L": ");dec(a->msgs);add(L" ");dec(a->bytes);add(L" ");dec(a->starts);add(L" ");dec(a->dropped);add(L" ");
  dec(a->werr);add(L" ");dec(a->queue_max);add(L" ");dec(a->open_rc);nl();}
 field(L"Voice channel requested: ",au_voice_req);field(L"Microphone opened: ",mic_opens);
 field(L"Switches to the phone asked for: ",ask_n);field(L" not possible: ",ask_refused);
}
