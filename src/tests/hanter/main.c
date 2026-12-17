/* 
 * File:   main.c
 * Author: lirein
 *
 * Created on 11 Апрель 2015 г., 17:30
 */
#include <sys/types.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <hanter.h>
#include <signal.h>
#include <events.h>
#include <time.h>
#include <pthread.h>
#include <net/if.h>

bool fexit = false;

struct hanter_peer_t {
    struct sockaddr_storage address;
    int interface;
    bool multicast;
};

bool new_event(struct hanter_server_t* server, struct hanter_peer_t* peer, struct event_item_t* event) {
    printf("New %s event %u action %u received\n", ispeermulticast(peer)?"multicast":"unicast", GET_EVENT(event->etype),GET_ACTION(event->etype));
}

void sigint(int signo) {
    fexit = true;
}
/*
 * 
 */
int main(int argc, char** argv) {
    struct hanter_server_t *server;
    struct sockaddr_in localbackaddr;
    struct hanter_peer_t dstpeer;
    struct event_item_t *event=NULL;
    struct timespec ts;
    signal(SIGINT, &sigint);
    server=startserver(&new_event, NULL);
    localbackaddr.sin_addr.s_addr = inet_addr("127.0.0.2");
    localbackaddr.sin_family=AF_INET;
    localbackaddr.sin_port=htons(1388);
    dstpeer.interface=if_nametoindex("lo");
    memcpy(&dstpeer.address,&localbackaddr,sizeof(localbackaddr));
    sleep(3);
    event=CreatePropertyEvent(a_write, GEN_SYSPROP(12345,12,vt_empty,1,1), 0, &ts, NULL, 0);
    printf("Send multicast event (write) event %d\n",event->size);
    send_multicast(server,event);
    free(event);
    event=CreatePropertyEvent(a_read, GEN_SYSPROP(12345,12,vt_empty,1,1), 0, &ts, NULL, 0);
    printf("Send unicast event (read)\n");
    send_unicast(server,event,&dstpeer);
    free(event);
    return 0;
    while(!fexit) {
        sleep(1);
    }
    stopserver(server);
    printf("Exit\n");
    return (EXIT_SUCCESS);
}

