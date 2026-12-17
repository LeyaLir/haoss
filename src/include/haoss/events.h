/* 
 * File:   events.h
 * Author: lirein
 *
 * Created on 4 Август 2014 г., 13:03
 */

#ifndef HAOSSEVENTS_H
#define	HAOSSEVENTS_H

#include <sys/types.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <time.h>

#ifdef	__cplusplus
extern "C" {
#define EXTERN extern "C"
#else
#define EXTERN
#endif


#if defined _WIN32 || defined __CYGWIN__
  #define DLLIMPORT __declspec(dllimport)
  #define DLLEXPORT __declspec(EXTERN DLLEXPORT)
  #define DLLLOCAL
#else
  #if __GNUC__ >= 4
    #define DLLIMPORT __attribute__ ((visibility ("default")))
    #define DLLEXPORT __attribute__ ((visibility ("default")))
    #define DLLLOCAL  __attribute__ ((visibility ("hidden")))
  #else
    #define DLLIMPORT
    #define DLLEXPORT
    #define DLLLOCAL
  #endif
#endif

    // type        id   size   
#ifndef def_value_type_t
#define def_value_type_t
enum value_type_t {
 vt_empty,     //0
 vt_int8,      //1
 vt_int16,     //2
 vt_int32,     //4
 vt_int64,     //8
 vt_float,     //4
 vt_double,    //8
 vt_datetime,  //8
 vt_string,    //-1
 vt_boolean,   //1
 vt_image,     //-1
 vt_file,      //-1
 vt_rawdata,   //-1
 vt_stream     //-1
};
#endif

#ifndef def_global_flag_t
#define def_global_flag_t
enum global_flag_t {
 gf_none,
 gf_child,
 gf_children
};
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

#ifndef def_event_type_t
#define def_event_type_t
enum event_type_t {
    e_template,
    e_templatefield,
    e_shortprop,
    e_localize,
    e_prop
};
#endif

#ifndef def_action_type_t
#define def_action_type_t
enum action_type_t {
    a_read,
    a_write,
    a_answer,
    a_delete
};
#endif

//property methods
#ifndef SYSID
#define SYSID (((uint32_t)mymac[2]<<24)|((uint32_t)mymac[3]<<16)|((uint32_t)mymac[4]<<8)|(uint32_t)mymac[5])
#define GEN_PROP(tplid, valuetype, fldnum, propnum) (((uint32_t)tplid<<24)|((uint32_t)valuetype<<20)|((uint32_t)fldnum<<15)|(uint32_t)propnum)
#define GEN_SYSPROP(sysid, tplid, valuetype, fldnum, propnum) (((uint64_t)sysid<<32)|((uint32_t)tplid<<24)|((uint32_t)valuetype<<20)|((uint32_t)fldnum<<15)|(uint32_t)propnum)
#define SET_SYSID(propid, sysid) (((uint64_t)sysid<<32)|((uint32_t)propid&0xFFFFFFFF))
#define GET_SYSID(propid) (propid>>32)
#define SET_TPLID(propid, tplid) ((propid&0xFFFFFFFF00FFFFFF)|((uint32_t)tplid<<24))
#define GET_TPLID(propid) ((propid&0xFF000000)>>24)
#define SET_TYPE(propid, valuetype) ((propid&0xFFFFFFFFFF0FFFFF)|((uint32_t)valuetype<<20))
#define GET_TYPE(propid) ((propid&0x00F00000)>>20)
#define SET_FLDNUM(propid, fldnum) ((propid&0xFFFFFFFFFFF07FFF)|((uint32_t)fldnum<<15))
#define GET_FLDNUM(propid) ((propid&0x000F8000)>>15)
#define SET_PROPNUM(propid, propnum) ((propid&0xFFFFFFFFFFFF8000)|(uint32_t)propnum)
#define GET_PROPNUM(propid) (propid&0x0007FFF)

#define GET_EVENT(etype) ((etype>>4)&0x0F)
#define GET_ACTION(etype) (etype&0x0F)
#endif

#define EVENT_LAST_PART 0x80000000
    
extern struct event_item_t* CreateTemplateEvent(const uint8_t id, const char* name, const enum global_flag_t global_flag, const char* assoc_template, const char* assoc_field);
extern struct event_item_t* CreateTemplateFieldEvent(const char* templatename, const uint8_t id, const char* fieldname, const uint8_t datatype, const bool multiply);
extern struct event_item_t* CreatePropertyEvent(const uint8_t action, const uint64_t id, const uint32_t parentid, const struct timespec* datetime, const void* data, const uint32_t datalen, const uint16_t partlen, const uint32_t partno);
extern struct event_item_t* CreateLocalizeEvent(const char* language, const char* name, const char* localizedstr);

extern int64_t GetPropertyIdFromEvent(const struct event_item_t* aevent);
extern int64_t GetParentPropertyFromEvent(const struct event_item_t* aevent);
extern bool GetPropertyDateFromEvent(const struct event_item_t* aevent, struct timespec *datetime);

extern bool RestoreTemplateEvent(const struct event_item_t* aevent, uint8_t* id, char** name, enum global_flag_t *global_flag, char** assoc_template, char** assoc_field);
extern bool RestoreTemplateFieldEvent(const struct event_item_t* aevent, uint8_t* id, char** templatename, char** fieldname, uint8_t* datatype, bool* multiply);
extern bool RestorePropertyEvent(const struct event_item_t* aevent, uint8_t* action, uint64_t* id, uint32_t* parentid, struct timespec* datetime, void** data, uint32_t *datalen, uint16_t* partlen, uint32_t* partno);
extern bool RestoreLocalizeEvent(const struct event_item_t* aevent, char* language, char** name, char** localizedstr);

extern uint32_t GetEventSize(struct event_item_t* event);
extern struct event_item_t* CloneEvent(struct event_item_t* event);

#ifdef	__cplusplus
 }
#endif

#endif	/* HAOSSEVENTS_H */

