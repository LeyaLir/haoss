/* 
 * File:   events.h
 * Author: lirein
 *
 * Created on 4 Август 2014 г., 13:03
 */

#ifndef HANTER_H
#define	HANTER_H

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>

#ifdef	__cplusplus
extern "C" {
#endif
    
    
#ifndef def_event_item_t
#define def_event_item_t
    #pragma pack(1)
    struct event_item_t {
        uint16_t size;
        uint8_t etype;
    };
    #pragma pack()
#endif

struct hanter_peer_t;
struct hanter_server_t;
    
typedef bool (*event_callback_t)(struct hanter_server_t* server, struct hanter_peer_t* peer, struct event_item_t* event, void* data);   

extern bool ispeermulticast(struct hanter_peer_t* peer);
extern struct hanter_server_t* startserver(event_callback_t callback, const char** ifaces, void* data);
extern bool stopserver(struct hanter_server_t* server);
extern bool send_multicast(struct hanter_server_t* server, struct event_item_t* event);
extern bool send_unicast(struct hanter_server_t* server, struct event_item_t* event, struct hanter_peer_t* peer);
extern bool send_answer(struct hanter_server_t* server, struct event_item_t* event, uint16_t errorcode, struct hanter_peer_t* peer);   

extern struct hanter_peer_t* dumppeer(struct hanter_peer_t* peer);
extern int peercmp(struct hanter_peer_t* leftpeer, struct hanter_peer_t* rightpeer);
extern char* GetPeerAddress(struct hanter_peer_t* peer);
extern uint32_t GetPeerAddressN(struct hanter_peer_t* peer);

extern uint32_t GetLocalAddress(void);
extern uint64_t diff_nsec(struct timespec *last, struct timespec *next);

#ifdef	__cplusplus
 }
#endif

#endif	/* HANTER_H */

