// usage: peer_fast pub|sub size count
#include <fastdds/dds/domain/DomainParticipantFactory.hpp>
#include <fastdds/dds/domain/DomainParticipant.hpp>
#include <fastdds/dds/publisher/Publisher.hpp>
#include <fastdds/dds/publisher/DataWriter.hpp>
#include <fastdds/dds/subscriber/Subscriber.hpp>
#include <fastdds/dds/subscriber/DataReader.hpp>
#include <fastdds/dds/subscriber/SampleInfo.hpp>
#include <fastdds/dds/topic/TypeSupport.hpp>
#include "UnboundedHelloWorldPubSubTypes.hpp"
#include <thread>
#include <cstdio>
using namespace eprosima::fastdds::dds; using ms=std::chrono::milliseconds;
static std::string pat(int size,int i){std::string s(size,0);for(int k=0;k<size;k++)s[k]='a'+(k*7+i)%26;return s;}
int main(int c,char**v){ int size=atoi(v[2]),n=atoi(v[3]); DomainParticipantQos pq; auto*p=DomainParticipantFactory::get_instance()->create_participant(0,pq);
 TypeSupport ts(new UnboundedHelloWorldPubSubType()); ts.register_type(p,"UnboundedHelloWorld"); auto*t=p->create_topic("interop","UnboundedHelloWorld",TOPIC_QOS_DEFAULT);
 const bool late=std::string(v[1])=="latepub"; const int old=c>4?atoi(v[4]):0;   // latepub: write `old` samples before any reader exists; argv[5]=1: after a first reader has matched
 if(late||std::string(v[1])=="pub"){ DataWriterQos q; q.reliability().kind=RELIABLE_RELIABILITY_QOS; q.history().kind=KEEP_ALL_HISTORY_QOS; q.durability().kind=VOLATILE_DURABILITY_QOS; if(size>60000)q.publish_mode().kind=ASYNCHRONOUS_PUBLISH_MODE;
  if(late){q.history().kind=KEEP_LAST_HISTORY_QOS;q.history().depth=old+30;}
  auto*w=p->create_publisher(PUBLISHER_QOS_DEFAULT)->create_datawriter(t,q); PublicationMatchedStatus m; m.current_count=0;
  int need=1; if(c>5){for(int i=0;i<1000&&!m.current_count;i++){w->get_publication_matched_status(m);std::this_thread::sleep_for(ms(10));} need=2;}
  for(int i=0;i<old;i++){UnboundedHelloWorld x;x.index(65535);x.message("old");w->write(&x);}
  for(int i=0;i<1000&&m.current_count<need;i++){w->get_publication_matched_status(m);std::this_thread::sleep_for(ms(10));}
  if(m.current_count<need){puts("fast pub: NO MATCH");_Exit(2);} std::this_thread::sleep_for(ms(300));
  if(!late){UnboundedHelloWorld x; x.index(65535); x.message("warm-up!!!"); w->write(&x); w->wait_for_acknowledgments(Duration_t{10,0});}
  for(int i=0;i<n;i++){UnboundedHelloWorld x; x.index(i); x.message(pat(size,i)); if(w->write(&x)!=RETCODE_OK){puts("fast pub: WRITE FAIL");_Exit(3);}}
  auto r=w->wait_for_acknowledgments(Duration_t{10,0}); std::this_thread::sleep_for(ms(300)); printf("fast pub: sent %d acked=%s\n",n,r==RETCODE_OK?"yes":"NO"); fflush(stdout); _Exit(r==RETCODE_OK?0:4);}
 DataReaderQos q; q.reliability().kind=RELIABLE_RELIABILITY_QOS; q.history().kind=KEEP_ALL_HISTORY_QOS; auto*r=p->create_subscriber(SUBSCRIBER_QOS_DEFAULT)->create_datareader(t,q);
 int got=0,bad=0; auto end=std::chrono::steady_clock::now()+std::chrono::seconds(20);
 while(got<n&&std::chrono::steady_clock::now()<end){UnboundedHelloWorld x; SampleInfo in; if(r->take_next_sample(&x,&in)!=RETCODE_OK){std::this_thread::sleep_for(ms(2));continue;} if(in.valid_data&&x.index()!=65535){if(x.index()!=got||x.message()!=pat(size,got))bad++; got++;}}
 std::this_thread::sleep_for(ms(300)); printf("fast sub: got %d/%d bad=%d\n",got,n,bad); fflush(stdout); _Exit(got==n&&!bad?0:1);}
