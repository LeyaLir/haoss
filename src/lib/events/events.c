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

#include <haoss/events.h>

#define MAX_PROP_DATA_LEN 450

    #pragma pack(1)
    
    struct timespec32 {
        uint32_t tv_sec;
        uint32_t tv_nsec;
    };
    
    struct event_template_field_t {
        uint16_t size;
        uint8_t etype;
        //char* templatename;
        //char* fieldname;
        //uint8_t datatype;
        //uint8_t multiply;
    };
    
    struct event_template_t {
        uint16_t size;
        uint8_t etype;
        uint8_t id;
        //char* name;
        //uint8_t global_flag;
        //char* assoc_template;
        //char* assoc_field;
    };
    
    union event_property_data {
        uint8_t v_int8;
        uint8_t v_boolean;
        uint16_t v_int16;
        uint32_t v_int32;
        float v_float;
        uint64_t v_int64;
        double v_double;
        struct timespec32 v_datetime;
        struct {
            uint16_t value_data_len;
            uint8_t value_data[1];
        };
        struct {
            uint32_t value_partdata_len;
            uint16_t value_part_len;
            uint32_t value_part_no;
            uint8_t value_partdata[1];
        };
        struct {
            uint32_t value_bigdata_len;
            uint8_t value_bigdata[1];
        };
    };
    
    union event_property_bigdata {
        struct {
            uint64_t id16;
            uint32_t parent16;
            struct timespec32 datetime16;
            union event_property_data data16;
        };
        struct {
            uint16_t size32;
            uint64_t id32;
            uint32_t parent32;
            struct timespec32 datetime32;
            union event_property_data data32;
        };
    };

    struct event_property_t {
        uint16_t size;
        uint8_t etype;
        union event_property_bigdata bigdata;
    };

    struct event_localize_t {
        uint16_t size;
        uint8_t etype;
        char language[5]; //ru-RU, en-US and so on
        //char* name;
        //char* locale string;
    };
    #pragma pack()

DLLLOCAL uint32_t crc_table[16] = {
    0x00000000, 0x1db71064, 0x3b6e20c8, 0x26d930ac,
    0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
    0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c,
    0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c
};

DLLLOCAL uint32_t crc32next(uint32_t crc, uint8_t data)
{
    uint8_t tbl_idx;
    tbl_idx = crc ^ (data);
    crc = crc_table[tbl_idx & 0x0f] ^ (crc >> 4);
    tbl_idx = crc ^ (data >> sizeof(crc_table[0]));
    crc = crc_table[tbl_idx & 0x0] ^ (crc >> 4);
    return crc;
}

DLLLOCAL uint32_t crc32(const char s[], uint16_t len)
{
  uint32_t crc = (uint32_t)~0L;
  while(len)
    crc = crc32next(crc, s[-1+(size_t)len--]);
  crc = ~crc;
  return crc;
}

DLLLOCAL size_t PropValueSize(uint8_t datatype, const void* data, const uint32_t datalen) {
    if(data==NULL) return 0;
    switch(datatype) {
        case vt_boolean:
        case vt_int8: {
            return sizeof(uint8_t);
        } break;
        case vt_int16: {
            return sizeof(uint16_t);
        } break;
        case vt_int32:
        case vt_float: {
            return sizeof(uint32_t);
        } break;
        case vt_int64:
        case vt_double: {
            return sizeof(double);
        } break;
        case vt_datetime: {
            return sizeof(struct timespec32);
        } break;
        case vt_string:
        case vt_file:    
        case vt_image:    
        case vt_rawdata:
        case vt_stream: {
            return sizeof(uint16_t)+(size_t)datalen;
        } break;
    }
    return 0;
}

EXTERN DLLEXPORT struct event_item_t* CreateTemplateEvent(const uint8_t id, const char* name, const enum global_flag_t global_flag, const char* assoc_template, const char* assoc_field) {
    uint8_t* res_buf=NULL;
    struct event_template_t* res=NULL;
    uint16_t len=12;
    uint16_t offset=sizeof(uint32_t);
    uint32_t *evtcrc;
    if(name==NULL) return (struct event_item_t*)res;
    if((assoc_field!=NULL)&&(assoc_template==NULL)) return (struct event_item_t*)res;
    len+=strlen(name);
    if(assoc_template) len+=strlen(assoc_template);
    if(assoc_field) len+=strlen(assoc_field);
    res_buf=(uint8_t*)malloc(len);
    res=(struct event_template_t*)res_buf;
    res->etype=(e_template<<4)|a_write;
    res->size=htole16(len-sizeof(uint32_t)); //without CRC32
    res->id=id;
    memcpy(&res_buf[offset],name,strlen(name));
    offset+=strlen(name);
    res_buf[offset++]=0;
    res_buf[offset++]=global_flag; //global flag
    if(assoc_template) {
        memcpy(&res_buf[offset],assoc_template,strlen(assoc_template));
        offset+=strlen(assoc_template);
    }
    res_buf[offset++]=0;
    if(assoc_field) {
        memcpy(&res_buf[offset],assoc_field,strlen(assoc_field));
        offset+=strlen(assoc_field);
    }
    res_buf[offset++]=0;
    evtcrc=(uint32_t*)&res_buf[offset];
    *evtcrc=htole32(crc32((char*)res_buf,offset)); offset+=sizeof(uint32_t);
    return (struct event_item_t*)res;
}

EXTERN DLLEXPORT struct event_item_t* CreateTemplateFieldEvent(const char* templatename, const uint8_t id, const char* fieldname, const uint8_t datatype, const bool multiply) {
    uint8_t* res_buf=NULL;
    struct event_template_field_t* res=NULL;
    uint16_t len=12;
    uint16_t offset=sizeof(uint32_t)-sizeof(uint8_t);
    uint32_t *evtcrc;
    if(templatename==NULL) return (struct event_item_t*)res;
    if(fieldname==NULL) return (struct event_item_t*)res;
    len+=strlen(templatename)+strlen(fieldname);
    res_buf=(uint8_t*)malloc(len);
    res=(struct event_template_field_t*)res_buf;
    res->etype=(e_templatefield<<4)|a_write;
    res->size=htole16(len-sizeof(uint32_t)); //without CRC32
    res_buf[offset++]=id;
    memcpy(&res_buf[offset],templatename,strlen(templatename));
    offset+=strlen(templatename);
    res_buf[offset++]=0;
    memcpy(&res_buf[offset],fieldname,strlen(fieldname));
    offset+=strlen(fieldname);
    res_buf[offset++]=0;
    res_buf[offset++]=datatype; //global flag
    res_buf[offset++]=multiply?1:0;
    evtcrc=(uint32_t*)&res_buf[offset];
    *evtcrc=htole32(crc32((char*)res_buf,offset)); offset+=sizeof(uint32_t);
    return (struct event_item_t*)res;
}

EXTERN DLLEXPORT uint32_t GetEventSize(struct event_item_t* event) {
    uint32_t res=0;
    if(event==NULL) return 0;
    res=event->size;
    if(GET_EVENT(event->etype)==e_prop) res+=((struct event_property_t*)event)->bigdata.size32<<16;
    if(GET_ACTION(event->etype)==a_answer) res+=sizeof(uint16_t);
    return res;
}

EXTERN DLLEXPORT struct event_item_t* CreatePropertyEvent(const uint8_t action, const uint64_t id, const uint32_t parentid, const struct timespec* datetime, const void* data, const uint32_t datalen, const uint16_t partlen, const uint32_t partno) {
    uint8_t* res_buf=NULL;
    struct event_property_t* res=NULL;
    size_t len=sizeof(struct event_property_t)-sizeof(union event_property_data)+sizeof(uint32_t);
    size_t offset=0;
    if((GET_ACTION(action)!=a_read)&&(GET_TYPE(id)!=vt_empty)&&(data==NULL)) return (struct event_item_t*)res;
    if((GET_TYPE(id)==vt_string)&&(datalen>MAX_PROP_DATA_LEN)) return (struct event_item_t*)res;
    len+=PropValueSize(GET_TYPE(id), data, datalen);
    if((action>>4)!=e_shortprop) len+=sizeof(uint16_t);
    if((GET_TYPE(id)>=vt_image)&&((action>>4)!=e_shortprop)) len+=sizeof(uint16_t);
    res_buf=(uint8_t*)malloc(len);
    offset=len-sizeof(uint32_t);
    res=(struct event_property_t*)res_buf;
    res->etype=(((GET_EVENT(action)==e_shortprop)?e_shortprop:e_prop)<<4)|(GET_ACTION(action));
    res->size=htole16((len-sizeof(uint32_t))&0xFFFF); //without CRC32 last 4 bytes
    struct timespec ts;
    if(datetime==NULL) {
        clock_gettime(CLOCK_REALTIME, &ts);
    }
    if(GET_EVENT(action)==e_shortprop) {
        res->bigdata.id16=htole64(id);
        if(datetime==NULL) {
            res->bigdata.datetime16.tv_sec=htole32((uint32_t)ts.tv_sec);
            res->bigdata.datetime16.tv_nsec=htole32((uint32_t)ts.tv_nsec);
        } else {
            res->bigdata.datetime16.tv_sec=htole32((uint32_t)datetime->tv_sec);
            res->bigdata.datetime16.tv_nsec=htole32((uint32_t)datetime->tv_nsec);
        }
        res->bigdata.parent16=htole32(parentid);
        if(data) {
            switch(GET_TYPE(id)) {
                case vt_boolean: {
                    res->bigdata.data16.v_int8=(*(bool*)data)?1:0;
                } break;
                case vt_int8: {
                    res->bigdata.data16.v_int8=*(uint8_t*)data;
                } break;
                case vt_int16: {
                    res->bigdata.data16.v_int16=htole16(*(uint16_t*)data);
                } break;
                case vt_float:
                case vt_int32: {
                    res->bigdata.data16.v_int32=htole32(*(uint32_t*)data);
                } break;
                case vt_double:
                case vt_int64: {
                    res->bigdata.data16.v_int64=htole64(*(uint64_t*)data);
                } break;
                case vt_datetime: {
                    struct timespec *ts = (struct timespec*)data;
                    res->bigdata.data16.v_datetime.tv_sec=htole32((uint32_t)ts->tv_sec);
                    res->bigdata.data16.v_datetime.tv_nsec=htole32((uint32_t)ts->tv_nsec);
                } break;
                case vt_string:
                case vt_file:    
                case vt_image:    
                case vt_rawdata: {
                    res->bigdata.data16.value_partdata_len=htole32(datalen);
                    res->bigdata.data16.value_part_len=htole16(partlen);
                    res->bigdata.data16.value_part_no=htole32(partno);
                    memcpy(res->bigdata.data16.value_partdata,data,datalen);
                } break;
            }
        } else if(GET_ACTION(action)==a_read) {
            switch(GET_TYPE(id)) {
                case vt_string:
                case vt_file:    
                case vt_image:    
                case vt_rawdata: {
                    res->bigdata.data16.value_partdata_len=htole32(datalen);
                    res->bigdata.data16.value_part_len=htole16(partlen);
                    res->bigdata.data16.value_part_no=htole32(partno);
                } break;
            }
        }
    } else {
        res->bigdata.size32=htole16((len-sizeof(uint32_t))>>16);
        res->bigdata.id32=htole64(id);
        if(datetime==NULL) {
            res->bigdata.datetime32.tv_sec=htole32((uint32_t)ts.tv_sec);
            res->bigdata.datetime32.tv_nsec=htole32((uint32_t)ts.tv_nsec);
        } else {
            res->bigdata.datetime32.tv_sec=htole32((uint32_t)datetime->tv_sec);
            res->bigdata.datetime32.tv_nsec=htole32((uint32_t)datetime->tv_nsec);
        }
        res->bigdata.parent32=htole32(parentid);
        if(data) {
            switch(GET_TYPE(id)) {
                case vt_boolean: {
                    res->bigdata.data32.v_int8=(*(bool*)data)?1:0;
                } break;
                case vt_int8: {
                    res->bigdata.data32.v_int8=*(uint8_t*)data;
                } break;
                case vt_int16: {
                    res->bigdata.data32.v_int16=htole16(*(uint16_t*)data);
                } break;
                case vt_float:
                case vt_int32: {
                    res->bigdata.data32.v_int32=htole32(*(uint32_t*)data);
                } break;
                case vt_double:
                case vt_int64: {
                    res->bigdata.data32.v_int64=htole64(*(uint64_t*)data);
                } break;
                case vt_string: {
                    res->bigdata.data32.value_data_len=htole16(datalen);
                    memcpy(res->bigdata.data32.value_data,data,datalen);
                } break;
                case vt_datetime: {
                    struct timespec *ts = (struct timespec*)data;
                    res->bigdata.data32.v_datetime.tv_sec=htole32((uint32_t)ts->tv_sec);
                    res->bigdata.data32.v_datetime.tv_nsec=htole32((uint32_t)ts->tv_nsec);
                } break;
                case vt_file:    
                case vt_image:    
                case vt_rawdata: {
                    res->bigdata.data32.value_bigdata_len=htole32(datalen);
                    memcpy(res->bigdata.data32.value_bigdata,data,datalen);
                } break;
            }
        }
    }
    uint32_t fcrc32=htole32(crc32((char*)res_buf,offset));
    memcpy(&res_buf[offset],&fcrc32,sizeof(uint32_t)); offset+=sizeof(uint32_t);
    int i;
    return (struct event_item_t*)res;
}

EXTERN DLLEXPORT struct event_item_t* CreateLocalizeEvent(const char* language, const char* name, const char* localizedstr) {
    uint8_t* res_buf = NULL;
    struct event_localize_t* res = NULL;
    size_t len=13;
    size_t offset=len-sizeof(uint32_t);
    if(language==NULL) return (struct event_item_t*)res;
    if(name==NULL) return (struct event_item_t*)res;
    len+=strlen(name);
    if(localizedstr!=NULL) {
        len+=1+strlen(localizedstr);
    }
    res_buf=(uint8_t*)malloc(len);
    res=(struct event_localize_t*)res_buf;
    res->etype=(e_localize<<4)+((localizedstr==NULL)?a_read:a_write);
    res->size=htole16(len-sizeof(uint32_t)); //without CRC32
    strncpy(res->language, language, 5);
    strcpy((char*)&res[1], name);
    strcpy(((char*)&res[1])+strlen(name)+1, localizedstr);
    *(uint32_t*)&res_buf[offset]=htole32(crc32((char*)res_buf,offset)); offset+=sizeof(uint32_t);
    return (struct event_item_t*)res;
}

EXTERN DLLEXPORT bool RestoreTemplateEvent(const struct event_item_t* aevent, uint8_t* id, char** name, enum global_flag_t *global_flag, char** assoc_template, char** assoc_field) {
    uint16_t len=0, offset=sizeof(uint32_t);
    struct event_template_t* event=(struct event_template_t*)aevent;
    char* buf=(char*)event;
    if(aevent==NULL) return false;
    if(id==NULL) return false;
    if(name==NULL) return false;
    if(global_flag==NULL) return false;
    if(assoc_template==NULL) return false;
    if(assoc_field==NULL) return false;
    len=le16toh(event->size);
    if(le32toh(*(uint32_t*)&buf[len])!=crc32(buf,len)) return false;
    *id=event->id;
    *name=strdup(&buf[offset]);
    offset+=strlen(*name)+1;
    *global_flag=buf[offset++];
    if(buf[offset]!=0) {
        *assoc_template = strdup(&buf[offset]);
        offset+=strlen(*assoc_template);
    } else {
        *assoc_template = NULL;
    }
    offset++;
    if(buf[offset]!=0) {
        *assoc_field = strdup(&buf[offset]);
        offset+=strlen(*assoc_field);
    } else {
        *assoc_field = NULL;
    }
    offset++;
    return true;
}

EXTERN DLLEXPORT bool RestoreTemplateFieldEvent(const struct event_item_t* aevent, uint8_t* id, char** templatename, char** fieldname, uint8_t* datatype, bool* multiply) {
    uint16_t len=0, offset=3;
    struct event_template_field_t* event=(struct event_template_field_t*)aevent;
    char* buf=(char*)event;
    if(aevent==NULL) return false;
    if(id==NULL) return false;
    if(templatename==NULL) return false;
    if(fieldname==NULL) return false;
    if(datatype==NULL) return false;
    if(multiply==NULL) return false;
    len=le16toh(event->size);
    if(le32toh(*(uint32_t*)&buf[len])!=crc32(buf,len)) return false;
    *id=buf[offset++];
    *templatename=strdup(&buf[offset]);
    offset+=strlen(*templatename)+1;
    *fieldname=strdup(&buf[offset]);
    offset+=strlen(*fieldname)+1;
    *datatype=buf[offset++];
    *multiply=buf[offset++]>0;
    return true;
}

EXTERN DLLEXPORT int64_t GetPropertyIdFromEvent(const struct event_item_t* aevent) {
    struct event_property_t* event=(struct event_property_t*)aevent;
    if(event==NULL) return 0;
    if((event->etype>>4)==e_shortprop) {
        return le64toh(event->bigdata.id16);
    } else {
        return le64toh(event->bigdata.id32);
    }
}

EXTERN DLLEXPORT int64_t GetParentPropertyFromEvent(const struct event_item_t* aevent) {
    struct event_property_t* event=(struct event_property_t*)aevent;
    if(event==NULL) return 0;
    if((event->etype>>4)==e_shortprop) {
        return SET_SYSID(le32toh(event->bigdata.parent16), GET_SYSID(le64toh(event->bigdata.id16)));
    } else {
        return SET_SYSID(le32toh(event->bigdata.parent32), GET_SYSID(le64toh(event->bigdata.id32)));
    }
}

EXTERN DLLEXPORT bool GetPropertyDateFromEvent(const struct event_item_t* aevent, struct timespec *datetime) {
    struct timespec32 ts;
    uint32_t len=0;
    struct event_property_t* event=(struct event_property_t*)aevent;
    if(datetime==NULL) return false;
    if((event->etype>>4)==e_shortprop) {       
        memcpy(&ts,&event->bigdata.datetime16,sizeof(struct timespec32));
        datetime->tv_sec=le32toh(ts.tv_sec);
        datetime->tv_nsec=le32toh(ts.tv_nsec);
    } else {
        memcpy(&ts,&event->bigdata.datetime32,sizeof(struct timespec32));
        datetime->tv_sec=le32toh(ts.tv_sec);
        datetime->tv_nsec=le32toh(ts.tv_nsec);
    }
}

EXTERN DLLEXPORT bool RestorePropertyEvent(const struct event_item_t* aevent, uint8_t* action, uint64_t* id, uint32_t* parentid, struct timespec* datetime, void** data, uint32_t *datalen, uint16_t* partlen, uint32_t* partno) {
    struct timespec32 ts;
    size_t len=0;
    struct event_property_t* event=(struct event_property_t*)aevent;
    char* buf=(char*)event;
    uint64_t fid;
    if(event==NULL) return false;
    if(((event->etype>>4)==e_shortprop)&&(partno==NULL)&&(partlen==NULL)) return false;
    len=le16toh(event->size);
    if(GET_EVENT(event->etype)==e_prop) len=len+(le16toh(event->bigdata.size32)<<16);   
    if(le32toh(*(uint32_t*)&buf[len])!=crc32(buf,len)) return false;
    if(action) *action=GET_ACTION(event->etype);
    if(data) *data=NULL;
    if(datalen) *datalen=0;
    if(GET_EVENT(event->etype)==e_shortprop) {       
        fid=le64toh(event->bigdata.id16);
        if(id) *id=fid;
        if(parentid) *parentid=le32toh(event->bigdata.parent16);
        if(datetime) memcpy(&ts,&event->bigdata.datetime16,sizeof(struct timespec32));
        if(datetime) datetime->tv_sec=le32toh(ts.tv_sec);
        if(datetime) datetime->tv_nsec=le32toh(ts.tv_nsec);
        if(data) {
            if(GET_ACTION(event->etype)==a_read) {
                *data=NULL;
                if(datalen) *datalen=0;
                switch(GET_TYPE(fid)) {
                    case vt_string:
                    case vt_file:    
                    case vt_image:    
                    case vt_rawdata: {
                        if(datalen) *datalen=le32toh(event->bigdata.data16.value_partdata_len);
                        *partno=le32toh(event->bigdata.data16.value_part_no);
                        *partlen=le16toh(event->bigdata.data16.value_part_len);
                    } break;
                }        
            } else
            switch(GET_TYPE(fid)) {
                case vt_boolean: {
                    if(datalen) *datalen=1;
                    *data=malloc(*datalen);
                    *(bool*)(*data)=event->bigdata.data16.v_int8>0;
                } break;
                case vt_int8: {
                    if(datalen) *datalen=1;
                    *data=malloc(*datalen);
                    *(uint8_t*)(*data)=event->bigdata.data16.v_int8;
                } break;
                case vt_int16: {
                    if(datalen) *datalen=2;
                    *data=malloc(*datalen);
                    *(uint16_t*)(*data)=le16toh(event->bigdata.data16.v_int16);
                } break;
                case vt_float:
                case vt_int32: {
                    if(datalen) *datalen=4;
                    *data=malloc(*datalen);
                    *(uint32_t*)(*data)=le32toh(event->bigdata.data16.v_int32);
                } break;
                case vt_double:
                case vt_int64: {
                    if(datalen) *datalen=8;
                    *data=malloc(*datalen);
                    *(uint64_t*)(*data)=le64toh(event->bigdata.data16.v_int64);
                } break;
                case vt_datetime: {
                    if(datalen) *datalen=sizeof(struct timespec);
                    *data=malloc(sizeof(struct timespec));
                    struct timespec *ts = (struct timespec*)(*data);
                    ts->tv_sec=le32toh(event->bigdata.data16.v_datetime.tv_sec);
                    ts->tv_nsec=le32toh(event->bigdata.data16.v_datetime.tv_nsec);
                } break;
                case vt_string:
                case vt_file:    
                case vt_image:    
                case vt_rawdata: {
                    uint32_t fdatalen = le32toh(event->bigdata.data16.value_partdata_len);
                    if(datalen) *datalen=fdatalen;
                    *partno=le32toh(event->bigdata.data16.value_part_no);
                    *partlen=le16toh(event->bigdata.data16.value_part_len);
                    *data=malloc(fdatalen);
                    memcpy(*data,event->bigdata.data16.value_partdata,fdatalen);
                } break;
            }
        }
    } else {
        fid=le64toh(event->bigdata.id32);
        if(id) *id=fid;
        if(parentid) *parentid=le32toh(event->bigdata.parent32);
        if(datetime) memcpy(&ts,&event->bigdata.datetime32,sizeof(struct timespec32));
        if(datetime) datetime->tv_sec=le32toh(ts.tv_sec);
        if(datetime) datetime->tv_nsec=le32toh(ts.tv_nsec);
        if(GET_ACTION(event->etype)==a_read) {
            if(data) *data=NULL;
            if(datalen) *datalen=0;
        } else
        if(data) switch(GET_TYPE(fid)) {
            case vt_boolean: {
                if(datalen) *datalen=1;
                *data=malloc(*datalen);
                *(bool*)(*data)=event->bigdata.data32.v_int8>0;
            } break;
            case vt_int8: {
                if(datalen) *datalen=1;
                *data=malloc(*datalen);
                *(uint8_t*)(*data)=event->bigdata.data32.v_int8;
            } break;
            case vt_int16: {
                if(datalen) *datalen=2;
                *data=malloc(*datalen);
                *(uint16_t*)(*data)=le16toh(event->bigdata.data32.v_int16);
            } break;
            case vt_float:
            case vt_int32: {
                if(datalen) *datalen=4;
                *data=malloc(*datalen);
                *(uint32_t*)(*data)=le32toh(event->bigdata.data32.v_int32);
            } break;
            case vt_double:
            case vt_int64: {
                if(datalen) *datalen=8;
                *data=malloc(*datalen);
                *(uint64_t*)(*data)=le64toh(event->bigdata.data32.v_int64);
            } break;
            case vt_string: {
                uint16_t fdatalen=le16toh(event->bigdata.data32.value_data_len);
                if(datalen) *datalen=fdatalen;
                *data=malloc(fdatalen);
                memcpy(*data,event->bigdata.data32.value_data,fdatalen);
            } break;
            case vt_datetime: {
                if(datalen) *datalen=sizeof(struct timespec);
                *data=malloc(sizeof(struct timespec));
                struct timespec *ts = (struct timespec*)(*data);
                ts->tv_sec=le32toh(event->bigdata.data32.v_datetime.tv_sec);
                ts->tv_nsec=le32toh(event->bigdata.data32.v_datetime.tv_nsec);
            } break;
            case vt_file:    
            case vt_image:    
            case vt_rawdata: {
                uint32_t fdatalen=le32toh(event->bigdata.data32.value_bigdata_len);
                if(datalen) *datalen=fdatalen;
                *data=malloc(fdatalen);
                memcpy(*data,event->bigdata.data32.value_bigdata,fdatalen);
            } break;
        }       
    }
    return true;
}

EXTERN DLLEXPORT bool RestoreLocalizeEvent(const struct event_item_t* aevent, char* language, char** name, char** localizedstr) {
    uint16_t len=0, offset=8;
    struct event_localize_t* event=(struct event_localize_t*)event;
    char* buf=(char*)event;
    if(event==NULL) return false;
    if(language==NULL) return false;
    if(name==NULL) return false;
    if((GET_ACTION(event->etype)==a_write)&&(localizedstr==NULL)) return false;
    len=le16toh(event->size);
    if(le32toh(*(uint32_t*)&buf[len])!=crc32(buf,len)) return false;
    strncpy(language,event->language,5);
    *name=strdup(&buf[offset]);
    offset+=strlen(*name)+1;
    if((event->etype&0x0F)==a_write) {
        *localizedstr=strdup(&buf[offset]);
        offset+=strlen(*localizedstr)+1;
    } else if(localizedstr) *localizedstr=NULL;
    return true;
}

EXTERN DLLEXPORT struct event_item_t* CloneEvent(struct event_item_t* event) {
    if(!event) return NULL;
    struct event_item_t* res=(struct event_item_t*)malloc(le16toh(event->size)+sizeof(uint32_t));
    memcpy(res,event,le16toh(event->size)+sizeof(uint32_t));
    return res;
}
