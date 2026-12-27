/* i40 Maps variant of Hyundai-Gen15-AA-Mod (GPL-3.0): how a wrong check value at the end of a TLS record is treated.
 *
 * This radio's USB can damage the first byte of the last, incomplete word of a transfer (HyundaiCapture103.c). A transfer from the
 * phone ends with a TLS record, and a TLS record ends with 16 bytes of check value: so the damage hits one of the last three bytes of
 * the check value and never the content. TLS would end the connection for that, several times a minute. Here
 *  - up to 4 wrong bytes in the check value are let through and counted: 12 right ones already prove that the content is right;
 *  - after the handshake a record whose content is wrong is let through too, but counted apart: the service leaves that one message
 *    out, and the connection lives on. Before the handshake is over it ends the connection, as usual.
 * This gives up TLS's protection against somebody who changes the data on the way. The way is the USB cable between phone and radio,
 * and the phone still checks everything the radio sends. Nothing of this applies to the phone's side.
 * cipher.c is compiled with these two functions in place of the library's own (build_tls.py); the self-test uses both. */
#include "hy_tls.h"
#include "mbedtls/gcm.h"
#include "mbedtls/chachapoly.h"
#include <string.h>
T32 hy_tolerant;             /* 0 = strict, 1 = during the handshake, 2 = after it */
T32 hy_damage[3];            /* records with a wrong check value only, records with wrong content, wrong check bytes altogether */
static int judge(const T8*want,const T8*got,T32 n,T8*out,size_t length,int refused){
 T32 i,bad=0;for(i=0;i<n;i++)bad+=want[i]!=got[i];
 if(!bad)return 0;
 if(hy_tolerant&&bad<=4){hy_damage[0]++;hy_damage[2]+=bad;return 0;}
 if(hy_tolerant>1){hy_damage[1]++;return 0;}
 memset(out,0,length);return refused;
}
int hy_gcm_auth_decrypt(mbedtls_gcm_context*c,size_t length,const T8*iv,size_t iv_len,const T8*add,size_t add_len,const T8*tag,size_t tag_len,const T8*in,T8*out){
 T8 own[16];int rc=tag_len>16?MBEDTLS_ERR_GCM_BAD_INPUT:mbedtls_gcm_crypt_and_tag(c,MBEDTLS_GCM_DECRYPT,length,iv,iv_len,add,add_len,in,out,tag_len,own);
 return rc?rc:judge(tag,own,(T32)tag_len,out,length,MBEDTLS_ERR_GCM_AUTH_FAILED);
}
int hy_chachapoly_auth_decrypt(mbedtls_chachapoly_context*c,size_t length,const T8 nonce[12],const T8*aad,size_t aad_len,const T8 tag[16],const T8*in,T8*out){
 T8 own[16];int rc=mbedtls_chachapoly_starts(c,nonce,MBEDTLS_CHACHAPOLY_DECRYPT);
 if(!rc)rc=mbedtls_chachapoly_update_aad(c,aad,aad_len);
 if(!rc)rc=mbedtls_chachapoly_update(c,length,in,out);
 if(!rc)rc=mbedtls_chachapoly_finish(c,own);
 return rc?rc:judge(tag,own,16,out,length,MBEDTLS_ERR_CHACHAPOLY_AUTH_FAILED);
}
