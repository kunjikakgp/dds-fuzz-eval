// usage: gap_fast pub|sub N   see gap_cyc.c
#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include <fastdds/dds/domain/DomainParticipant.hpp>
#include <fastdds/dds/publisher/Publisher.hpp>
#include <fastdds/dds/publisher/DataWriter.hpp>
#include <fastdds/dds/subscriber/Subscriber.hpp>
#include <fastdds/dds/subscriber/DataReader.hpp>
#include <fastdds/dds/subscriber/SampleInfo.hpp>
#include <fastdds/dds/topic/TypeSupport.hpp>
#include "KeyedHelloWorldPubSubTypes.hpp"
#include <thread>
#include <cstdio>
using namespace eprosima::fastdds::dds; using ms=std::chrono::milliseconds;
int main(int,char**v){ int n=atoi(v[2]); auto*p=DomainParticipantFactory::get_instance()->create_participant(0,PARTICIPANT_QOS_DEFAULT);
 TypeSupport ts(new KeyedHelloWorldPubSubType()); ts.register_type(p,"KeyedHelloWorld"); auto*t=p->create_topic("gaptest","KeyedHelloWorld",TOPIC_QOS_DEFAULT);
 if(std::string(v[1])=="pub"){ DataWriterQos q; q.reliability().kind=RELIABLE_RELIABILITY_QOS; q.durability().kind=TRANSIENT_LOCAL_DURABILITY_QOS; q.history().kind=KEEP_LAST_HISTORY_QOS; q.history().depth=1;
  auto*w=p->create_publisher(PUBLISHER_QOS_DEFAULT)->create_datawriter(t,q); auto put=[&](int k,int i,const char*m){KeyedHelloWorld x;x.key(k);x.index(i);x.message(m);w->write(&x);};
  put(1,0,"first"); for(int i=0;i<n;i++)put(2,i,"middle"); put(3,0,"last"); PublicationMatchedStatus m; m.current_count=0;
  for(int i=0;i<1500&&!m.current_count;i++){w->get_publication_matched_status(m);std::this_thread::sleep_for(ms(10));}
  if(!m.current_count){puts("NO MATCH");fflush(stdout);_Exit(2);} std::this_thread::sleep_for(ms(6000)); puts("pub done"); fflush(stdout); _Exit(0);}
 DataReaderQos q; q.reliability().kind=RELIABLE_RELIABILITY_QOS; q.durability().kind=TRANSIENT_LOCAL_DURABILITY_QOS; q.history().kind=KEEP_ALL_HISTORY_QOS;
 auto*r=p->create_subscriber(SUBSCRIBER_QOS_DEFAULT)->create_datareader(t,q); int got=0,k1=0,k2=0,k3=0; auto end=std::chrono::steady_clock::now()+std::chrono::seconds(5);
 while(std::chrono::steady_clock::now()<end){KeyedHelloWorld x;SampleInfo in; if(r->take_next_sample(&x,&in)!=RETCODE_OK){std::this_thread::sleep_for(ms(2));continue;} if(in.valid_data){got++; if(x.key()==1)k1++; if(x.key()==2&&x.index()==n-1)k2++; if(x.key()==3)k3++;}}
 printf("late reader got %d/3 (k1=%d k2=%d k3=%d)\n",got,k1,k2,k3); fflush(stdout); _Exit(got==3&&k1==1&&k2==1&&k3==1?0:1);}
