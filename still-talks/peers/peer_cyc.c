// usage: peer_cyc pub|sub size count
#include "dds/dds.h"
#include "Msg.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c,char**v){ int size=atoi(v[2]),n=atoi(v[3]); 
 dds_entity_t p=dds_create_participant(0,NULL,NULL),t=dds_create_topic(p,&UnboundedHelloWorld_desc,"interop",NULL,NULL);
 dds_qos_t*q=dds_create_qos(); dds_qset_reliability(q,DDS_RELIABILITY_RELIABLE,DDS_SECS(10)); dds_qset_history(q,DDS_HISTORY_KEEP_ALL,0); dds_qset_durability(q,DDS_DURABILITY_VOLATILE);
 dds_data_representation_id_t rep[1]={DDS_DATA_REPRESENTATION_XCDR1}; dds_qset_data_representation(q,1,rep);
 int late=!strcmp(v[1],"latepub"), old=c>4?atoi(v[4]):0;   // latepub: write `old` samples before any reader exists; argv[5]=1: after a first reader has matched
 if(late) dds_qset_history(q,DDS_HISTORY_KEEP_LAST,old+30);
 if(late||!strcmp(v[1],"pub")){ dds_entity_t w=dds_create_writer(p,t,q,NULL); dds_publication_matched_status_t m={0}; uint32_t need=1; if(c>5){for(int i=0;i<1000&&!m.current_count;i++){dds_get_publication_matched_status(w,&m);dds_sleepfor(DDS_MSECS(10));} need=2;}
  for(int i=0;i<old;i++){UnboundedHelloWorld x={65535,"old"}; dds_write(w,&x);}
  for(int i=0;i<1000&&m.current_count<need;i++){dds_get_publication_matched_status(w,&m);dds_sleepfor(DDS_MSECS(10));}
  if(m.current_count<need){puts("cyc pub: NO MATCH");return 2;} dds_sleepfor(DDS_MSECS(300));
  if(!late){UnboundedHelloWorld x={65535,"warm-up!!!"}; dds_write(w,&x); dds_wait_for_acks(w,DDS_SECS(10));} char*s=malloc(size+1); for(int i=0;i<n;i++){ for(int k=0;k<size;k++)s[k]='a'+(k*7+i)%26; s[size]=0; UnboundedHelloWorld x={i,s}; if(dds_write(w,&x)<0){puts("cyc pub: WRITE FAIL");return 3;} }
  int r=dds_wait_for_acks(w,DDS_SECS(10)); dds_sleepfor(DDS_MSECS(300)); printf("cyc pub: sent %d acked=%s\n",n,r==0?"yes":"NO"); return r?4:0; }
 dds_entity_t r=dds_create_reader(p,t,q,NULL); int got=0,bad=0; dds_time_t end=dds_time()+DDS_SECS(20);
 while(got<n&&dds_time()<end){ void*s[1]={NULL}; dds_sample_info_t in[1]; int k=dds_take(r,s,in,1,1); if(k<=0){dds_sleepfor(DDS_MSECS(2));continue;}
  if(in[0].valid_data&&((UnboundedHelloWorld*)s[0])->index!=65535){UnboundedHelloWorld*x=s[0]; int ok=x->index==got&&(int)strlen(x->message)==size; for(int j=0;ok&&j<size;j++)ok=x->message[j]=='a'+(j*7+got)%26; if(!ok){bad++; if(bad==1)printf("first unexpected: want %d got index %d\n",got,x->index);} got++;} dds_return_loan(r,s,k);}
 dds_sleepfor(DDS_MSECS(300)); printf("cyc sub: got %d/%d bad=%d\n",got,n,bad); return got==n&&!bad?0:1; }
