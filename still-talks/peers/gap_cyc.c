// usage: gap_cyc pub|sub N   Writer keeps key 1 (seq 1), then overwrites key 2 N times, then key 3.
// A late reader must receive exactly 3 samples, with GAPs announced for the overwritten ones.
#include "dds/dds.h"
#include "Keyed.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c,char**v){ int n=atoi(v[2]); (void)c;
 dds_entity_t p=dds_create_participant(0,NULL,NULL),t=dds_create_topic(p,&KeyedHelloWorld_desc,"gaptest",NULL,NULL);
 dds_qos_t*q=dds_create_qos(); dds_qset_reliability(q,DDS_RELIABILITY_RELIABLE,DDS_SECS(10)); dds_qset_durability(q,DDS_DURABILITY_TRANSIENT_LOCAL);
 dds_data_representation_id_t rep[1]={DDS_DATA_REPRESENTATION_XCDR1}; dds_qset_data_representation(q,1,rep);
 if(!strcmp(v[1],"pub")){ dds_qset_history(q,DDS_HISTORY_KEEP_LAST,1); dds_qset_durability_service(q,0,DDS_HISTORY_KEEP_LAST,1,-1,-1,-1);
  dds_entity_t w=dds_create_writer(p,t,q,NULL); KeyedHelloWorld x={1,0,"first"}; dds_write(w,&x);
  for(int i=0;i<n;i++){KeyedHelloWorld y={2,(uint16_t)i,"middle"}; dds_write(w,&y);} KeyedHelloWorld z={3,0,"last"}; dds_write(w,&z);
  dds_publication_matched_status_t m={0}; for(int i=0;i<1500&&!m.current_count;i++){dds_get_publication_matched_status(w,&m);dds_sleepfor(DDS_MSECS(10));}
  if(!m.current_count){puts("NO MATCH");return 2;} dds_sleepfor(DDS_SECS(6)); puts("pub done"); return 0; }
 dds_qset_history(q,DDS_HISTORY_KEEP_ALL,0); dds_entity_t r=dds_create_reader(p,t,q,NULL); int got=0,k1=0,k2=0,k3=0; dds_time_t end=dds_time()+DDS_SECS(5);
 while(dds_time()<end){void*s[1]={NULL}; dds_sample_info_t in[1]; int k=dds_take(r,s,in,1,1); if(k<=0){dds_sleepfor(DDS_MSECS(2));continue;}
  if(in[0].valid_data){KeyedHelloWorld*x=s[0]; got++; if(x->key==1)k1++; if(x->key==2&&x->index==n-1)k2++; if(x->key==3)k3++;} dds_return_loan(r,s,k);}
 printf("late reader got %d/3 (k1=%d k2=%d k3=%d)\n",got,k1,k2,k3); return got==3&&k1==1&&k2==1&&k3==1?0:1; }
