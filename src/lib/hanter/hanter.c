/* 
 * File:   events.cpp
 * Author: lirein
 *
 * Created on 4 Август 2014 г., 12:56
 */

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <stdarg.h>
#include <pthread.h>
#include <unistd.h>

#include <haoss/hanter.h>
#include <haoss/events.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <net/if.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <netdb.h>
#include <ifaddrs.h>

struct event_fragment_t {
    struct hanter_peer_t* peer;
    uint8_t action;
    uint64_t id;
    uint32_t parentid;
    uint16_t partsize;
    struct timespec dt;
    struct timespec lastcheck;
    struct timespec received;
    char* data;
    uint32_t datalen;
    bool *segmentno;
    struct event_fragment_t* next;
};

struct hanter_server_t {
    int* socketpool; //pool of multicast sockets
 //   pthread_t* threadpool; //pool of reading threads
    int* socketindexes; //socket index for multicast
    in_addr_t* socketaddress;
    pthread_t mcastthread;
    in_addr_t mcastgroup;
    int sockets;
    int socket;
    event_callback_t callback;
    struct event_fragment_t* packet_queue;
    void* data;
};

/*
 * Receive packet, with src/dst information.  It is assumed that necessary
 * setsockopt() have already performed on socket.
 */
DLLLOCAL int recvfromto(int s, void *buf, size_t buflen, int flags, int *ifaceidx, struct sockaddr *from, socklen_t *fromlen, struct sockaddr *to, socklen_t *tolen)
{
         int otolen;
         ssize_t len;
         struct sockaddr_storage ss;
         struct msghdr m;
         struct cmsghdr *cm;
         struct iovec iov[2];
         u_char cmsgbuf[256];
 #if defined(INET6) && defined(INET6_ADVAPI)
         struct in6_pktinfo *pi;
 #endif /*INET6_ADVAPI*/
         struct sockaddr_in *sin4;
         socklen_t sslen;
 #ifdef INET6
         struct sockaddr_in6 *sin6;
 #endif
 
         sslen = sizeof(ss);
         if (getsockname(s, (struct sockaddr *)&ss, &sslen) < 0)
                 return -1;
 
         m.msg_name = (caddr_t)from;
         m.msg_namelen = *fromlen;
         iov[0].iov_base = (caddr_t)buf;
         iov[0].iov_len = buflen;
         m.msg_iov = iov;
         m.msg_iovlen = 1;
         memset(cmsgbuf, 0, sizeof(cmsgbuf));
         cm = (struct cmsghdr *)cmsgbuf;
         m.msg_control = (caddr_t)cm;
         m.msg_controllen = sizeof(cmsgbuf);
         if ((len = recvmsg(s, &m, flags)) <= 0) {
                 return len;
         }
         *fromlen = m.msg_namelen;
 
         otolen = *tolen;
         *tolen = 0;
         for (cm = (struct cmsghdr *)CMSG_FIRSTHDR(&m);
              m.msg_controllen != 0 && cm;
              cm = (struct cmsghdr *)CMSG_NXTHDR(&m, cm)) {
 #if defined(INET6) && defined(INET6_ADVAPI)
                 if (ss.ss_family == AF_INET6
                  && cm->cmsg_level == IPPROTO_IPV6
                  && cm->cmsg_type == IPV6_PKTINFO
                  && otolen >= sizeof(*sin6)) {
                         pi = (struct in6_pktinfo *)(CMSG_DATA(cm));
                         *tolen = sizeof(*sin6);
                         sin6 = (struct sockaddr_in6 *)to;
                         memset(sin6, 0, sizeof(*sin6));
                         sin6->sin6_family = AF_INET6;
 #ifndef __linux__
                         sin6->sin6_len = sizeof(*sin6);
 #endif
                         memcpy(&sin6->sin6_addr, &pi->ipi6_addr,
                                 sizeof(sin6->sin6_addr));
                         /* XXX other cases, such as site-local? */
                         if (IN6_IS_ADDR_LINKLOCAL(&sin6->sin6_addr))
                                 sin6->sin6_scope_id = pi->ipi6_ifindex;
                         else
                                 sin6->sin6_scope_id = 0;
                         sin6->sin6_port =
                                 ((struct sockaddr_in6 *)&ss)->sin6_port;
                         otolen = -1;    /* "to" already set */
                         continue;
                 }
 #endif
 #ifdef __linux__
                 if (ss.ss_family == AF_INET
                  && cm->cmsg_level == IPPROTO_IP
                  && cm->cmsg_type == IP_PKTINFO
                  && otolen >= sizeof(sin4)) {
                         struct in_pktinfo *pi = (struct in_pktinfo *)(CMSG_DATA(cm));
                         *tolen = sizeof(*sin4);
                         sin4 = (struct sockaddr_in *)to;
                         memset(sin4, 0, sizeof(*sin4));
                         sin4->sin_family = AF_INET;
                         *ifaceidx=pi->ipi_ifindex;
                         memcpy(&sin4->sin_addr, &pi->ipi_addr,
                                 sizeof(sin4->sin_addr));
                         sin4->sin_port =
                                 ((struct sockaddr_in *)&ss)->sin_port;
                         otolen = -1;    /* "to" already set */
                         continue;
                 }
 #endif
 #if defined(INET6) && defined(IPV6_RECVDSTADDR)
                 if (ss.ss_family == AF_INET6
                       && cm->cmsg_level == IPPROTO_IPV6
                       && cm->cmsg_type == IPV6_RECVDSTADDR
                       && otolen >= sizeof(*sin6)) {
                         *tolen = sizeof(*sin6);
                         sin6 = (struct sockaddr_in6 *)to;
                         memset(sin6, 0, sizeof(*sin6));
                         sin6->sin6_family = AF_INET6;
                         sin6->sin6_len = sizeof(*sin6);
                         memcpy(&sin6->sin6_addr, CMSG_DATA(cm),
                                 sizeof(sin6->sin6_addr));
                         sin6->sin6_port =
                                 ((struct sockaddr_in6 *)&ss)->sin6_port;
                         otolen = -1;    /* "to" already set */
                         continue;
                 }
 #endif
 #ifndef __linux__
                 if (ss.ss_family == AF_INET
                  && cm->cmsg_level == IPPROTO_IP
                  && cm->cmsg_type == IP_RECVDSTADDR
                  && otolen >= sizeof(*sin4)) {
                         *tolen = sizeof(*sin4);
                         sin4 = (struct sockaddr_in *)to;
                         memset(sin4, 0, sizeof(*sin4));
                         sin4->sin_family = AF_INET;
                         sin4->sin_len = sizeof(*sin4);
                         memcpy(&sin4->sin_addr, CMSG_DATA(cm),
                                 sizeof(sin4->sin_addr));
                         sin4->sin_port = ((struct sockaddr_in *)&ss)->sin_port;
                         otolen = -1;    /* "to" already set */
                         continue;
                 }
 #endif
         }
 
         return len;
 }

DLLLOCAL uint32_t crc_table[16] = {
    0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac,
    0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
    0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
    0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c
};

DLLLOCAL uint32_t crc32next(uint32_t crc, uint8_t data)
{
    uint8_t tbl_idx;
    tbl_idx = crc ^ (data >> (0 * 4));
    crc = crc_table[tbl_idx & 0x0f] ^ (crc >> 4);
    tbl_idx = crc ^ (data >> (1 * 4));
    crc = crc_table[tbl_idx & 0x0] ^ (crc >> 4);
    return crc;
}

DLLLOCAL uint32_t crc32(char s[], uint16_t len)
{
  uint32_t crc = ~0L;
  while(len)
    crc = crc32next(crc, s[-1+len--]);
  crc = ~crc;
  return crc;
}

struct hanter_peer_t {
    struct sockaddr_storage address;
    int ifaceidx;
    bool multicast;
};

//accummulate shortprop into big prop
DLLLOCAL void accum_event(struct hanter_server_t* server, struct hanter_peer_t* peer, struct event_item_t* event) {
    uint8_t action;
    uint64_t id;
    uint32_t parentid;
    struct timespec ts;
    void* data;
    uint32_t datalen;
    uint16_t partlen;
    uint32_t partno;
    if(RestorePropertyEvent(event, &action, &id, &parentid, &ts, &data, &datalen, &partlen, &partno))
    switch(GET_TYPE(id)) {
        case vt_string:
        case vt_file:    
        case vt_image:    
        case vt_rawdata: {
            struct event_fragment_t* fragment=NULL;
            for(fragment=server->packet_queue; fragment!=NULL; fragment=fragment->next) {
                if((fragment->segmentno!=NULL)&&(memcmp(peer,fragment->peer,sizeof(struct hanter_peer_t))==0)&&(fragment->id==id)&&(memcpy(&fragment->dt,&ts,sizeof(struct timespec))==0)) { //fragment from valid peer
                    break;
                }
            }
            if(fragment!=NULL) { //found valid fragment data
                memcpy(&fragment->data[(partno&~EVENT_LAST_PART)*fragment->partsize],data,partlen);
                fragment->segmentno[partno&~EVENT_LAST_PART]=true;
                clock_gettime(CLOCK_REALTIME, &fragment->received);
            } else { //new fragment found
                if(partno&EVENT_LAST_PART) { //if new but last packet
                    if((partno==EVENT_LAST_PART)&&(partlen==datalen)) { //if first packet is the last packet (single)
                         event=CreatePropertyEvent(action, id, parentid, &ts, data, datalen, 0, 0);
                         if(event) {
                             if(server->socket) (*server->callback)(server, peer, event, server->data);
                             free(event);
                         }
                    } //if we receive only last package - ignore whole data transmission 
                } else { //not last part
                    fragment=(struct event_fragment_t*)malloc(sizeof(struct event_fragment_t));
                    if(fragment) {
                        fragment->data=malloc(datalen);
                        if(fragment->data) {
                            fragment->peer=(struct hanter_peer_t*)malloc(sizeof(struct hanter_peer_t));
                            if(fragment->peer) {
                                fragment->segmentno=calloc(sizeof(bool),datalen/partlen+((datalen%partlen)>0));
                                if(fragment->segmentno) {
                                    fragment->id=id;
                                    fragment->parentid=parentid;
                                    fragment->action=action;
                                    fragment->partsize=partlen;
                                    fragment->datalen=datalen;
                                    memcpy(&fragment->dt,&ts,sizeof(struct timespec));
                                    clock_gettime(CLOCK_REALTIME, &fragment->received);
                                    clock_gettime(CLOCK_REALTIME, &fragment->lastcheck);
                                    memcpy(fragment->peer,peer,sizeof(struct hanter_peer_t));
                                    memcpy(&fragment->data[partno*fragment->partsize],data,partlen);
                                    fragment->segmentno[partno]=true;
                                    fragment->next=server->packet_queue;
                                    server->packet_queue=fragment;
                                } else {
                                    free(fragment->peer);
                                    free(fragment->data);
                                    free(fragment);
                                }
                            } else {
                                free(fragment->data);
                                free(fragment);
                            }
                        } else {
                            free(fragment);
                        }
                    } 
                }
            }
        } break;
        default: { //transparent convert to e_prop
             event=CreatePropertyEvent(action, id, parentid, &ts, data, datalen, 0, 0);
             if(event) {
                 if(server->socket) (*server->callback)(server, peer, event, server->data);
                 free(event);
             }
        } break;
    }
}

EXTERN DLLEXPORT uint64_t diff_nsec(struct timespec *last, struct timespec *next) {
    uint64_t result = (next->tv_sec-last->tv_sec)*1000000000L; //secs to nsecs
    if(next->tv_nsec<last->tv_nsec) {
	result += (next->tv_nsec+1000000000L-last->tv_nsec%1000000000L)/1000000000L+((next->tv_nsec+1000000000L-last->tv_nsec%1000000000L)%1000000000L);
    } else {
	result += (next->tv_nsec-last->tv_nsec)/1000000000L+((next->tv_nsec-last->tv_nsec)%1000000000L);
    }
    return result;
}

DLLLOCAL struct event_item_t* FindCachedEvent(struct hanter_server_t* server, uint64_t id, struct timespec *ts, uint32_t partno) {
    struct event_fragment_t* fragment=NULL;
    for(fragment=server->packet_queue; fragment!=NULL; fragment=fragment->next) {
        if((fragment->segmentno!=NULL)&&(fragment->id==id)&&(memcpy(&fragment->dt,ts,sizeof(struct timespec))==0)) { //fragment from valid peer
            clock_gettime(CLOCK_REALTIME, &fragment->lastcheck);
            return CreatePropertyEvent((e_shortprop<<4)|a_write, fragment->id, fragment->parentid, &fragment->dt, &fragment->data[(partno&~EVENT_LAST_PART)*fragment->partsize], fragment->datalen, fragment->partsize, partno);
        }
    }
    return NULL;
}

DLLLOCAL bool SendBigProp(struct hanter_server_t* server, struct event_item_t* event, struct hanter_peer_t* peer) {
    uint8_t action;
    uint64_t id;
    uint32_t parentid;
    struct timespec ts;
    void* data;
    uint32_t datalen;
    uint16_t partlen;
    uint32_t partno;
    if(RestorePropertyEvent(event, &action, &id, &parentid, &ts, &data, &datalen, &partlen, &partno)) {
        struct event_item_t* sevent;
        if((action==a_answer)||(action==a_write)) {
            if(GetEventSize(event)>1400) {
                struct event_fragment_t* fragment=(struct event_fragment_t*)malloc(sizeof(struct event_fragment_t));
                if(fragment) {
                    fragment->data=(char*)data;
                    fragment->peer=NULL;
                    fragment->segmentno=NULL;
                    fragment->id=id;
                    fragment->parentid=parentid;
                    fragment->action=action;
                    fragment->partsize=1300;
                    fragment->datalen=datalen;
                    memcpy(&fragment->dt,&ts,sizeof(struct timespec));
                    clock_gettime(CLOCK_REALTIME, &fragment->received);
                    clock_gettime(CLOCK_REALTIME, &fragment->lastcheck);
                    fragment->next=server->packet_queue;
                    server->packet_queue=fragment;
                    int32_t i, segments=(fragment->datalen/fragment->partsize+((fragment->datalen%fragment->partsize)>0));
                    for(i=0; i<segments; i++) {
                        sevent=CreatePropertyEvent((e_shortprop<<4)|fragment->action, fragment->id, fragment->parentid, &fragment->dt, &fragment->data[i*fragment->partsize], fragment->datalen, fragment->partsize, i); 
                        if(sevent) {
                            if(peer) {
                                send_unicast(server, sevent, peer);
                            } else {
                                send_multicast(server, sevent);
                            }
                            free(sevent);
                        }
                    }
                    return true;
                }
            } else {
                sevent=CreatePropertyEvent((e_shortprop<<4)|action, id, parentid, &ts, &data, datalen, partlen, partno);
                if(sevent) {
                    if(peer) {
                        send_unicast(server, sevent, peer);
                    } else {
                        send_multicast(server, sevent);
                    }
                    free(sevent);
                    return true;
                }
            }
        } else {
            sevent=CreatePropertyEvent((e_shortprop<<4)|action, id, parentid, &ts, &data, datalen, partlen, partno);
            if(sevent) {
                if(peer) {
                    send_unicast(server, sevent, peer);
                } else {
                    send_multicast(server, sevent);
                }
                free(sevent);
                return true;
            }
        }
    }
    return false;    
}

//test all accumulated events in cache, clean nonreceived, request parts, process bigdata
DLLLOCAL void test_accum(struct hanter_server_t* server) {
    struct event_fragment_t* fragment=NULL, *lastfragment=NULL;
    struct timespec currtime;
    clock_gettime(CLOCK_REALTIME, &currtime);
    for(fragment=server->packet_queue; fragment!=NULL; lastfragment=fragment, fragment=fragment->next) {
        int32_t i, segments=(fragment->datalen/fragment->partsize+((fragment->datalen%fragment->partsize)>0));
        if(fragment->segmentno!=NULL) { //received big property
            uint64_t dt=diff_nsec(&fragment->received,&currtime);
            if(dt>500000000L) {//if <dt> more than 500ms free request
                if(lastfragment==NULL) {
                    server->packet_queue=fragment->next;
                } else {
                    lastfragment->next=fragment->next;
                }
                free(fragment->data);
                free(fragment->peer);
                free(fragment->segmentno);
                free(fragment);
            }
            dt=diff_nsec(&fragment->lastcheck,&currtime);
            if(fragment->segmentno[segments-1]||(dt>200000000L)) { //has last package or <dt> more than 200msec
                bool requested=false; 
                bool lastseg=fragment->segmentno[segments-1];            
                for(i=segments-2; i>=0; i--) { //for each fragment
                    if((dt>200000000L)&&(!fragment->segmentno[i])&&(lastseg)) { //request missing at 200ms timeout
                        struct event_item_t* event = CreatePropertyEvent(a_read|(e_shortprop<<4),fragment->id,fragment->parentid,&fragment->dt,NULL,fragment->datalen,fragment->partsize,i-1);
                        if(event) {
                            send_unicast(server, event, fragment->peer);
                            requested=true;
                            free(event);
                        }
                    }
                    lastseg|=fragment->segmentno[i];
                }
                if(requested) clock_gettime(CLOCK_REALTIME, &fragment->lastcheck); else { //if none requested
                    if(fragment->segmentno[segments-1]) { //have all fragments
                        if(lastfragment==NULL) {
                            server->packet_queue=fragment->next;
                        } else {
                            lastfragment->next=fragment->next;
                        }
                        struct event_item_t* event=CreatePropertyEvent(fragment->action, fragment->id, fragment->parentid, &fragment->dt, fragment->data, fragment->datalen, 0, 0);
                        free(fragment->data);
                        free(fragment->peer);
                        free(fragment->segmentno);
                        free(fragment);
                        if(event) {
                            if(server->socket) (*server->callback)(server, fragment->peer, event, server->data);
                            free(event);
                        }
                    } else { //timeout but have no any of last segment
                        bool lastseg=fragment->segmentno[segments-1];            
                        for(i=segments-1; i>=0; i--) { //for each missing fragment
                            if(!fragment->segmentno[i]) { //request it
                                struct event_item_t* event = CreatePropertyEvent(a_read|(e_shortprop<<4),fragment->id,fragment->parentid,&fragment->dt,NULL,fragment->datalen,fragment->partsize,i-1);
                                if(event) {
                                    send_unicast(server, event, fragment->peer);
                                    free(event);
                                }
                            }
                            lastseg|=fragment->segmentno[i];
                            if(lastseg) break;
                        }
                        clock_gettime(CLOCK_REALTIME, &fragment->lastcheck);
                    }
                }
            }
        } else { //sended big property
            uint64_t dt=diff_nsec(&fragment->lastcheck,&currtime);
            if(dt>1500000000) { //last requested more than 1.5s old
                if(lastfragment==NULL) {
                    server->packet_queue=fragment->next;
                } else {
                    lastfragment->next=fragment->next;
                }
                free(fragment->data);
                free(fragment->peer);
                free(fragment->segmentno);
                free(fragment);
            }
        }
    }
}

DLLLOCAL void* mcastthread(void* param) {
    struct hanter_server_t* server=(struct hanter_server_t*)param;
    if(param==NULL) return NULL;
    int datalen, ifaceidx;
    socklen_t dg_len=sizeof(datalen);
    uint8_t* data = NULL;
    int r;
    struct sockaddr_storage dst_addr;
    socklen_t dst_addr_len = sizeof(struct sockaddr_storage);
    socklen_t peer_addr_len = sizeof(struct sockaddr_storage);
    struct hanter_peer_t peer;
    memset(&peer.address,0,sizeof(struct sockaddr_storage));

    datalen=1382;
    data=(uint8_t*)malloc(datalen);
    memset(&dst_addr,0,dst_addr_len);
    while((r=recvfromto(server->socket, data, datalen, 0, &ifaceidx, (struct sockaddr*)&peer.address, &peer_addr_len, (struct sockaddr*)&dst_addr, &dst_addr_len))>=-1) {
        if(r==0) break; //socket destoryed
        if(r==-1) {
            r=errno;
            if((r!=EINTR)&&(r!=EAGAIN)&&(r!=EWOULDBLOCK)) break; //continue if interrupt or timeout
        } else {
            if(((le16toh(((struct event_item_t*)data)->size)+4)==r)&&(crc32((char*)data,r-4)==le32toh(*(uint32_t*)&data[r-4]))) { //correct len and CRC
                peer.multicast = ((struct sockaddr_in*)&dst_addr)->sin_addr.s_addr==server->mcastgroup;
                peer.ifaceidx=ifaceidx;
                if(GET_EVENT(((struct event_item_t*)data)->etype)==e_shortprop) {
                    if((GET_ACTION(((struct event_item_t*)data)->etype)==a_write)||(GET_ACTION(((struct event_item_t*)data)->etype)==a_answer)) {
                        accum_event(server, &peer, (struct event_item_t*)data);
                    } else if(GET_ACTION(((struct event_item_t*)data)->etype)==a_read) {
                        uint8_t action;
                        uint64_t id;
                        uint32_t parentid;
                        struct timespec ts;
                        void* data=NULL;
                        uint32_t datalen;
                        uint16_t partlen;
                        uint32_t partno;
                        if(RestorePropertyEvent((struct event_item_t*)data, &action, &id, &parentid, &ts, &data, &datalen, &partlen, &partno)) {                            
                            if(data) free(data);
                            switch(GET_TYPE(id)) {
                                case vt_string:
                                case vt_file:    
                                case vt_image:    
                                case vt_rawdata: {
                                    if(datalen!=0) {
                                        struct event_item_t* event = FindCachedEvent(server, id, &ts, partno);
                                        if(event) {
                                            send_unicast(server, event, &peer);
                                            free(event);
                                        }
                                    } else {
                                        ((struct event_item_t*)data)->etype=(e_prop<<4)|a_delete;
                                        if(server->socket) (*server->callback)(server, &peer, (struct event_item_t*)data, server->data);
                                    }
                                } break;
                                default: {
                                    ((struct event_item_t*)data)->etype=(e_prop<<4)|a_delete;
                                    if(server->socket) (*server->callback)(server, &peer, (struct event_item_t*)data, server->data);
                                } break;
                            }
                        }
                    } else if(GET_ACTION(((struct event_item_t*)data)->etype)==a_delete) {
                        ((struct event_item_t*)data)->etype=(e_prop<<4)|a_delete;
                        if(server->socket) (*server->callback)(server, &peer, (struct event_item_t*)data, server->data);
                    }
                } else {
                    if(server->socket) (*server->callback)(server, &peer, (struct event_item_t*)data, server->data);
                }
            }
        }
        test_accum(server);
    }
    free(data);
    close(server->socket);
    return param;
}

EXTERN DLLEXPORT bool ispeermulticast(struct hanter_peer_t* peer) {
    if(peer==NULL) return false;
    return peer->multicast;
}

DLLLOCAL bool checkiface(struct ifaddrs* iface, const char** ifaces) {
    int i;
    if(iface==NULL) return true;
    if(iface->ifa_addr->sa_family==AF_INET) {
        if(ifaces==NULL) return true; //if list empty
        for(i=0; ifaces[i]!=NULL; i++) { //for all ifaces in list
            if(strcmp(ifaces[i],"all")==0) return true; //if has "all" modifier - choose any ipv4 interface 
            if(strcmp(ifaces[i],iface->ifa_name)==0) return true;
        }
    }
    return false;
}

DLLLOCAL bool setupsocket(int sd, struct sockaddr* ifaddr, in_addr_t groupaddr, bool any) {
    char loopch = 0;
    char on = 1;
    struct sockaddr_in groupSock,localSock;
    memset((char *) &groupSock, 0, sizeof(groupSock));
    groupSock.sin_family = AF_INET;
    groupSock.sin_addr.s_addr = groupaddr;
    groupSock.sin_port = htons(1388);
    struct ip_mreq group;
    group.imr_multiaddr.s_addr = groupaddr;
    group.imr_interface.s_addr = ((struct sockaddr_in*)(ifaddr))->sin_addr.s_addr;
    memset((char *) &localSock, 0, sizeof(localSock));
    localSock.sin_family = AF_INET;
    localSock.sin_port = groupSock.sin_port;
    localSock.sin_addr.s_addr = ((struct sockaddr_in*)ifaddr)->sin_addr.s_addr;
    int reuse = 1;
    if(setsockopt(sd, SOL_SOCKET, SO_REUSEADDR, (char *)&reuse, sizeof(reuse)) < 0) {
        close(sd);
    } else if(bind(sd, (struct sockaddr*)&localSock, sizeof(struct sockaddr_in))) {
        close(sd);
    } else if(setsockopt(sd, IPPROTO_IP, IP_MULTICAST_LOOP, (char *)&loopch, sizeof(loopch)) < 0) {//disable multicast loop
        close(sd);
    } else if(
#if defined(IP_RECVDSTADDR)
		setsockopt(sd, IPPROTO_IP, IP_RECVDSTADDR, &on, sizeof(on))
#elif defined(IP_RECVPKTINFO)
		setsockopt(sd, IPPROTO_IP, IP_RECVPKTINFO, &on, sizeof(on))
#elif defined(IP_PKTINFO)
		setsockopt(sd, IPPROTO_IP, IP_PKTINFO, &on, sizeof(on))
#else
# warning setsockoptfromto requires IP_RECVDSTADDR, IP_RECVPKTINFO or IP_PKTINFO
#endif
         < 0) {//enable packet info
        close(sd);
    } else if(setsockopt(sd, IPPROTO_IP, IP_MULTICAST_IF, (char*)&((struct sockaddr_in*)ifaddr)->sin_addr, sizeof(struct in_addr)) < 0) {//subscribe multicast group
        close(sd);
    } else if(!any) {
        if(setsockopt(sd, IPPROTO_IP, IP_ADD_MEMBERSHIP, (char *)&group, sizeof(group)) < 0) {
            close(sd);
            return false;
        } else return true;
    } else return true;   
    return false;
}

EXTERN DLLEXPORT struct hanter_server_t* startserver(event_callback_t callback, const char** ifaces, void* data) {
    struct ifaddrs *ifaddr, *ifa;
    int i;
    if(callback==NULL) return NULL;
    if (getifaddrs(&ifaddr) == -1) {
       return NULL;
    }    
    struct hanter_server_t* result=(struct hanter_server_t*)malloc(sizeof(struct hanter_server_t));
    if(result==NULL) {
        freeifaddrs(ifaddr);
        return NULL;
    }
    result->packet_queue=NULL;
    struct sockaddr_in localSock;
 /* Create a datagram socket on which to send. */
    
    result->socket = socket(AF_INET, SOCK_DGRAM, 0);
    if(result->socket < 0) {
        freeifaddrs(ifaddr);
        return NULL;
    }
    result->data=data;
    memset((char *) &localSock, 0, sizeof(localSock));
    localSock.sin_family = AF_INET;
    localSock.sin_addr.s_addr = INADDR_ANY;
    result->mcastgroup=inet_addr("226.10.100.204");
    setupsocket(result->socket, (struct sockaddr*)&localSock, result->mcastgroup, true);
    result->sockets=0;
    for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == NULL) //only for interfaces with address
            continue;
        if(checkiface(ifa,ifaces)) { //count capable interfaces
            result->sockets++; 
        }
    }
    result->socketpool=(int*)calloc(sizeof(int),result->sockets);
    result->socketaddress=(in_addr_t*)malloc(sizeof(in_addr_t)*result->sockets);
    result->socketindexes=(int*)malloc(sizeof(int)*result->sockets);
    i=0;
    for (ifa = ifaddr; ifa != NULL; ifa = ifa->ifa_next) {
        if (ifa->ifa_addr == NULL) //only for interfaces with address
            continue;
        if(checkiface(ifa,ifaces)) { //count capable interfaces
            result->socketindexes[i]=if_nametoindex(ifa->ifa_name);
            result->socketpool[i]=socket(AF_INET, SOCK_DGRAM, 0);
            if(result->socketpool[i]>0) {
                if(setupsocket(result->socketpool[i], ifa->ifa_addr, result->mcastgroup, false)) i++;
            }
        }
    }
    freeifaddrs(ifaddr); //end of multicast subscription pool setup

    result->callback = callback;
    pthread_create(&result->mcastthread, NULL, &mcastthread, result);
    return result;    
}

EXTERN DLLEXPORT bool stopserver(struct hanter_server_t* server) {
    if(server==NULL) return false;
    void* res;
    int i;
    if(server->socket<0) return false;
    pthread_cancel(server->mcastthread);
    pthread_join(server->mcastthread, &res);
    if(server->socket>0) {
        close(server->socket);
    }
    for(i=0;i<server->sockets;i++) {
        if(server->socketpool[i]>0) {
            close(server->socketpool[i]);
        }
    }
    return true;
}

EXTERN DLLEXPORT bool send_multicast(struct hanter_server_t* server, struct event_item_t* event) {
    struct sockaddr_in groupSock, localSock;
    int i;
    if(server==NULL) return false;
    if(event==NULL) return false;
    if(GET_EVENT(event->etype)==e_prop) {
        SendBigProp(server, event, NULL);
    }
    memset((char *) &groupSock, 0, sizeof(groupSock));
    groupSock.sin_family = AF_INET;
    groupSock.sin_addr.s_addr = server->mcastgroup;
    groupSock.sin_port = htons(1388);
    memset((char *) &localSock, 0, sizeof(localSock));
    localSock.sin_family = AF_INET;
    localSock.sin_port = htons(1388);
    for(i=0; i<server->sockets; i++) {
        localSock.sin_addr.s_addr = server->socketaddress[i];
        return sendto(server->socketpool[i], event, le16toh(event->size)+4, 0, (struct sockaddr*)&groupSock, sizeof(struct sockaddr_in))>=0;
    }
    return true;
}

EXTERN DLLEXPORT bool send_unicast(struct hanter_server_t* server, struct event_item_t* event, struct hanter_peer_t* peer) {
    struct sockaddr_in localSock;
    if(server==NULL) return false;
    if(event==NULL) return false;
    if(peer==NULL) return false;
    if(GET_EVENT(event->etype)==e_prop) {
        SendBigProp(server, event, peer);
    }
    memset((char *) &localSock, 0, sizeof(localSock));
    localSock.sin_family = AF_INET;
    localSock.sin_port = htons(1388);
    int i;
    for(i=0;i<server->sockets;i++) {
        if(server->socketindexes[i]==peer->ifaceidx) {
            localSock.sin_addr.s_addr = server->socketaddress[i];
            return sendto(server->socketpool[i], event, le16toh(event->size)+4, 0, (struct sockaddr*)&peer->address, sizeof(struct sockaddr_in))>=0;
        }
    }
    return true;
}

EXTERN DLLEXPORT bool send_answer(struct hanter_server_t* server, struct event_item_t* event, uint16_t errorcode, struct hanter_peer_t* peer) {
    if(server==NULL) return false;
    if(event==NULL) return false;
    if(peer==NULL) return false;
    uint32_t len=GetEventSize(event);
    if(GET_ACTION(event->etype)!=a_answer) len+=2;
    struct event_item_t* answer = (struct event_item_t*)malloc(len+4);
    if(answer==NULL) return false;
    char* answerbuff=(char*)answer;
    memcpy(answer,event,len-2);
    answer->etype=(GET_EVENT(answer->etype)<<4)|a_answer;
    *(uint16_t*)&answerbuff[len-2]=errorcode;
    *(uint32_t*)&answerbuff[len]=crc32(answerbuff, len);
    bool res=send_unicast(server, answer, peer);
    free(answer);
    return res;
}

EXTERN DLLEXPORT struct hanter_peer_t* dumppeer(struct hanter_peer_t* peer) {
    if(peer==NULL) return NULL;
    struct hanter_peer_t* res=malloc(sizeof(struct hanter_peer_t));
    if(res) {
        memcpy(res,peer,sizeof(struct hanter_peer_t));
    }
    return res;
}

EXTERN DLLEXPORT int peercmp(struct hanter_peer_t* leftpeer, struct hanter_peer_t* rightpeer) {
    if((leftpeer==NULL)&&(rightpeer==NULL)) return 0;
    if((leftpeer==NULL)&&(rightpeer!=NULL)) return -1;
    if((leftpeer!=NULL)&&(rightpeer==NULL)) return 1;
    return memcmp(&leftpeer->address,&rightpeer->address,sizeof(struct sockaddr_storage));
}

EXTERN DLLEXPORT char* GetPeerAddress(struct hanter_peer_t* peer) {
    if(peer==NULL) return NULL;
    return strdup(inet_ntoa(((struct sockaddr_in*)&peer->address)->sin_addr));
}

EXTERN DLLEXPORT uint32_t GetPeerAddressN(struct hanter_peer_t* peer) {
    if(peer==NULL) return 0;
    return ((struct sockaddr_in*)&peer->address)->sin_addr.s_addr;
}

EXTERN DLLEXPORT uint32_t GetLocalAddress(void) {
    return inet_addr("127.0.0.1");
}