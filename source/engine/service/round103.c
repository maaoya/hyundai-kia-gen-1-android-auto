/* i40 Maps variant, changed 2026-12-27 from Hyundai-Gen15-AA-Mod 0.7.1 (GPL-3.0, (C) kvonloraque): see README.txt */
/* USB103 v3: several attempts with one driver load, a verdict per attempt,
 * and an optional copy of the reports to a USB stick at the end.
 * Included into HyundaiDiag103.c after aa103.c. gen0 and round_no are
 * declared before bound_sample(). */
static DWORD reg,pin,node,t0,aoa_version,steps_sent,steps_ok;
static BOOL attempted,stable,accessory,acc_bound,acc_sent,aa_reply;
static DWORD aa_major,aa_minor,aa_status;
static DWORD summarized=0xffffffffUL,best_rank,best_steps,best_round;

/* Same order as the USB100 verdict chain: higher is further. */
static DWORD verdict_rank(void){
 if(aa_verdict_code)return 20+aa_verdict_code;
 if(tls_verdict_code)return 10+tls_verdict_code;
 if(aa_reply&&tls_hello)return 9;
 if(aa_reply)return 8;
 if(acc_sent)return 7;
 if(accessory&&!acc_bound)return 6;
 if(accessory)return 5;
 if(steps_sent==S98_STEPS)return 4;
 if(steps_sent)return 3;
 return 1;
}
static void verdict_line(const WCHAR*prefix,DWORD rank,DWORD steps){
 static const WCHAR*const aa[]={L"",L"AA_SESSION_NO_DISCOVERY",L"AA_SERVICE_DISCOVERY_DONE",L"AA_CHANNELS_OPEN",
  L"AA_VIDEO_STARTED_NOT_CAPTURED",L"AA_VIDEO_CAPTURED",L"AA_VIDEO_PLAYED",L"AA_LIVE_VIDEO",L"AA_LIVE_VIDEO_AND_TOUCH"};
 static const WCHAR*const tl[]={L"",L"TLS_SERVER_HELLO",L"TLS_PHONE_CERTIFICATE_CAPTURED",L"TLS_HANDSHAKE_DONE",L"AA_AUTH_COMPLETE_SENT"};
 add(prefix);
 if(rank>20&&rank<=28)add(aa[rank-20]);
 else if(rank>10&&rank<=14)add(tl[rank-10]);
 else if(rank==9)add(L"TLS_CLIENT_HELLO_NO_REPLY");
 else if(rank==8)add(L"AA_VERSION_RESPONSE");
 else if(rank==7)add(L"AA_REQUEST_NO_RESPONSE");
 else if(rank==6)add(L"ACCESSORY_NOT_BOUND");
 else if(rank==5)add(L"ACCESSORY_MODE");
 else if(rank==4)add(L"START_SENT_NO_ACCESSORY");
 else if(rank==3){add(L"HANDSHAKE_STOPPED_AT_STEP_");dec(steps?steps-1:0);}
 else add(L"AOA_NOT_SENT");
 nl();
}
static void attempt_summary(void){
 DWORD rank=verdict_rank();
 summarized=round_no;
 add(L"\r\n--- ATTEMPT ");dec(round_no);add(L" SUMMARY ---\r\n");
 field(L"Stable samples: ",stable);
 field(L"AOA protocol version: ",aoa_version);field(L"Steps sent: ",steps_sent);field(L"Steps completed OK: ",steps_ok);
 hf(L"Accessory VID: ",packet.aoa.other_vid);hf(L"Accessory PID: ",packet.aoa.other_pid);
 field(L"ACC bound: ",acc_bound);field(L"AA request sent: ",acc_sent);field(L"AA reply valid: ",aa_reply);
 field(L"AA phone major: ",aa_major);field(L"AA phone minor: ",aa_minor);hf(L"AA version status: ",aa_status);
 add(L"Attempt ");dec(round_no);verdict_line(L" verdict: ",rank,steps_sent);
 if(rank>best_rank){best_rank=rank;best_steps=steps_sent;best_round=round_no;}
 checkpoint();
}

