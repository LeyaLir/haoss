#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
#include <stdarg.h>

#include <haoss/haossapi.h>
#include "haoss_mesh.h"
#include <haoss/events.h>

EXTERN DLLEXPORT void* GetIndexLink(struct index_t* index, const int64_t id) {
    if(index) return NULL;
    return index[id].link;
}

EXTERN DLLEXPORT void* GetIndexLinkS(struct stringindex_t* index, const int64_t id) {
    if(index) return NULL;
    return index[id].link;
}

EXTERN DLLEXPORT void SetIndexLink(struct index_t* index, const int64_t id, const void* link) {
    if(index) return;
    index[id].link=(void*)link;
}

EXTERN DLLEXPORT void SetIndexLinkS(struct stringindex_t* index, const int64_t id, const void* link) {
    if(index) return;
    index[id].link=(void*)link;
}

EXTERN DLLEXPORT int64_t FindIndexS(struct stringindex_t* index, uint64_t count, char* search) {
    int64_t res=-1;
    uint64_t first=0;
    uint64_t last=count;
    uint64_t current=0;
    int cmpres;
    if(index==NULL) return res;
    if(count==0) return res;
    while(first<last) {
        current=first+((last-first)>>1);
        cmpres=strcmp(index[current].string,search);
        if(cmpres==0) {
            res=current;
            break;
        } else if(cmpres<0) {
            first=current+1;
        } else {
            last=current;
        }
    }
    return res;
}

EXTERN DLLEXPORT int64_t FindIndex(struct index_t* index, uint64_t count, uint64_t search) {
    int64_t res=-1;
    uint64_t first=0;
    uint64_t last=count;
    uint64_t current=0;
    if(index==NULL) return res;
    if(count==0) return res;
    while(first<last) {
        current=first+((last-first)>>1);
        if(index[current].id==search) {
            res=current;
            break;
        } else if(index[current].id<search) {
            first=current+1;
        } else {
            last=current;
        }
    }
    return res;
}

EXTERN DLLEXPORT uint16_t FindLikeIndex(struct index_t* index, uint64_t count, uint64_t search) {
    uint16_t res=0;
    uint64_t first=0;
    uint64_t last=count;
    uint64_t current=0;
    if(index==NULL) return res;
    if(count==0) return res;
    while(first<last) {
        current=first+((last-first)>>1);
        if((index[current].id&0xFFFFFFFFFFFF8000)<=search) {
            first=current+1;
        } else {
            last=current;
        }
    }
    current=first+((last-first)>>1);
    if(current>0) if((index[current-1].id&0xFFFFFFFFFFFF8000)==search) {
        first=current-1;
        last=first;
        current=GET_PROPNUM(index[last].id);
        while((first>0)&&((index[first].id&0xFFFFFFFFFFFF8000)==search)) {
            if(current==GET_PROPNUM(index[first].id)) {
                current--;
            } else {
                last=first;
                break;
            };
            first--;
        }
        res=GET_PROPNUM(index[last].id)+1;
        if(((first==0)&&((index[first].id)>search))||(               
                (first!=0)&&((index[first].id&0xFFFFFFFFFFFF8000)<search))) {
            res=search;
        }
    }
    return res;
}

EXTERN DLLEXPORT void *FindIndexLinkS(struct stringindex_t* index, uint64_t count, char* search) {
    void *res=NULL;
    int64_t searchres=FindIndexS(index,count,search);
    if(searchres>=0) {
        res=index[searchres].link;
    }
    return res;
}

EXTERN DLLEXPORT void *FindIndexLink(struct index_t* index, uint64_t count, uint64_t search) {
    void *res=NULL;
    int64_t searchres=FindIndex(index,count,search);
    if(searchres>=0) {
        res=index[searchres].link;
    }
    return res;
}

EXTERN DLLEXPORT void AddIndexS(struct stringindex_t** index, uint64_t count, char* name, void* link) {
    uint64_t first=0;
    uint64_t last=count;
    uint64_t current=0;
    int cmpres=0;
    if(index==NULL) return;
    if(last>0) {
        cmpres=strcmp((*index)[first].string,name);
        if(cmpres>0) {
            current=first;
        } else {
            cmpres=strcmp((*index)[last-1].string,name);
            if(cmpres<=0) {
                current=last-1;
            } else {
                while(first<last) {
                    current=first+((last-first)>>1);
                    cmpres=strcmp((*index)[current].string,name);
                    if(cmpres<=0) {
                        first=current+1;
                    } else {
                        last=current;
                    }
                }
            }
        }
    }
    *index=(struct stringindex_t*)realloc(*index, sizeof(struct stringindex_t)*(count+1));
    uint64_t cnt=count-current;
    if(cmpres>0) {
        if(cnt!=0) {
            struct stringindex_t* tmpindex=(struct stringindex_t*)malloc(sizeof(struct stringindex_t)*cnt);
            memcpy(tmpindex,&(*index)[current],sizeof(struct stringindex_t)*cnt);
            memcpy(&(*index)[current+1],tmpindex,sizeof(struct stringindex_t)*cnt);
            free(tmpindex);
        }
    } else {
        if(cnt!=0) {
            if((cnt-1)!=0) {
                struct stringindex_t* tmpindex=(struct stringindex_t*)malloc(sizeof(struct stringindex_t)*(cnt-1));
                memcpy(tmpindex,&(*index)[current+1],sizeof(struct stringindex_t)*(cnt-1));
                memcpy(&(*index)[current+2],tmpindex,sizeof(struct stringindex_t)*(cnt-1));
                free(tmpindex);
            }
            current++;
        }
    }
    (*index)[current].link=link;
    (*index)[current].string=name;
}

EXTERN DLLEXPORT void AddIndex(struct index_t** index, uint64_t count, uint64_t id, void* link) {
    uint64_t first=0;
    uint64_t last=count;
    uint64_t current=0;
    if(index==NULL) return;
    if(last>0) {
        if((*index)[first].id>id) {
            current=first;
        } else {
            if((*index)[last-1].id<=id) {
                current=last-1;
            } else {
                while(first<last) {
                    current=first+((last-first)>>1);
                    if((*index)[current].id<=id) {
                        first=current+1;
                    } else {
                        last=current;
                    }
                }
            }
        }
    }
    if(*index==NULL) {
        *index=(struct index_t*)malloc(sizeof(struct index_t)*(count+1));
    } else {
        *index=(struct index_t*)realloc(*index, sizeof(struct index_t)*(count+1));
    }
    uint64_t cnt=count-current;
    if((*index)[current].id>id) {
        if(cnt!=0) {
            struct index_t* tmpindex=(struct index_t*)malloc(sizeof(struct index_t)*cnt);
            memcpy(tmpindex,&(*index)[current],sizeof(struct index_t)*cnt);
            memcpy(&(*index)[current+1],tmpindex,sizeof(struct index_t)*cnt);
            free(tmpindex);
        }
    } else {
        if(cnt!=0) {
            if((cnt-1)!=0) {
                struct index_t* tmpindex=(struct index_t*)malloc(sizeof(struct index_t)*(cnt-1));
                memcpy(tmpindex,&(*index)[current+1],sizeof(struct index_t)*(cnt-1));
                memcpy(&(*index)[current+2],tmpindex,sizeof(struct index_t)*(cnt-1));
                free(tmpindex);
            }
            current++;
        }
    }
    (*index)[current].link=link;
    (*index)[current].id=id;
}

EXTERN DLLEXPORT bool DelIndex(struct index_t** index, uint64_t count, uint64_t id) {
    int64_t searchres=FindIndex(*index, count, id);
    if(searchres>=0) {
        struct index_t* tmpindex=(struct index_t*)malloc(sizeof(struct index_t)*(count-searchres-1));
        memcpy(tmpindex,&(*index)[searchres+1],sizeof(struct index_t)*(count-searchres-1));
        memcpy(&(*index)[searchres],tmpindex,sizeof(struct index_t)*(count-searchres-1));
        free(tmpindex);
        *index=(struct index_t*)realloc(*index,sizeof(struct index_t)*(count-1));
        return true;
    } else return false;
}

EXTERN DLLEXPORT bool DelIndexS(struct stringindex_t** index, uint64_t count, char* name) {
    int64_t searchres=FindIndexS(*index, count, name);
    if(searchres>=0) {
        struct stringindex_t* tmpindex=(struct stringindex_t*)malloc(sizeof(struct stringindex_t)*(count-searchres-1));
        memcpy(tmpindex,&(*index)[searchres+1],sizeof(struct stringindex_t)*(count-searchres-1));
        memcpy(&(*index)[searchres],tmpindex,sizeof(struct stringindex_t)*(count-searchres-1));
        free(tmpindex);
        *index=(struct stringindex_t*)realloc(*index,sizeof(struct stringindex_t)*(count-1));
        return true;
    } else return false;
}

DLLLOCAL struct template_t **GetSupportedTemplates(struct template_t *atemplate, struct template_field_t *afield, uint8_t *count) {
    if(count==NULL) return NULL;
    if((atemplate==NULL)&&(afield==NULL)) return NULL;
    if(afield!=NULL) {
        if(atemplate==NULL) atemplate=afield->owner;
        if(afield->owner!=atemplate) return NULL;
    }
    struct automationmesh_t *mesh=atemplate->mesh;
    struct template_t **res=NULL;

    if(atemplate->parent_template) {
        uint8_t fcount=0,lowlvlcount;
        struct template_t **lowlevel=GetSupportedTemplates(atemplate->parent_template,atemplate->parent_field,&lowlvlcount);
        uint64_t i;
        struct template_t *tpl;
        for(i=0;i<lowlvlcount;i++) {
           if((lowlevel[i]->global_flag==gf_children)||
              ((lowlevel[i]->global_flag==gf_child)&&(lowlevel[i]->parent_field==afield))||
              ((lowlevel[i]->global_flag==gf_child)&&(lowlevel[i]->parent_template==atemplate))||
              ((lowlevel[i]->parent_field!=NULL)&&(lowlevel[i]->global_flag==gf_child)&&(lowlevel[i]->parent_field==afield))) {
               fcount++;
           }
        }
        for(tpl=mesh->templates.first; tpl!=NULL; tpl=tpl->next) {
           if(tpl->parent_template==atemplate) {
               fcount++;
           }
        }
        res=(struct template_t**)malloc(sizeof(struct template_t*)*fcount);
        fcount=0;
        for(i=0;i<lowlvlcount;i++) {
           if((lowlevel[i]->global_flag==gf_children)||
              ((lowlevel[i]->global_flag==gf_child)&&(lowlevel[i]->parent_field==afield))||
              ((lowlevel[i]->global_flag==gf_child)&&(lowlevel[i]->parent_template==atemplate))||
              ((lowlevel[i]->parent_field!=NULL)&&(lowlevel[i]->global_flag==gf_child)&&(lowlevel[i]->parent_field==afield))) {
               res[fcount]=lowlevel[i];
               fcount++;   
           }
        }
        if(lowlevel) free(lowlevel);
        for(tpl=mesh->templates.first; tpl!=NULL; tpl=tpl->next) {
           if(tpl->parent_template==atemplate) {
               res[fcount]=tpl;
               fcount++;
           }
        }
        *count=fcount;
    } else {
        uint64_t fcount=(afield==NULL)?1:0;
        struct template_t *tpl;
        for(tpl=mesh->templates.first; tpl!=NULL; tpl=tpl->next) {
           if((((tpl->parent_template==NULL)&&(tpl->global_flag==gf_children))|| 
             (tpl->parent_template==atemplate))&&(!((afield!=NULL)&&(tpl==afield->owner)&&(tpl->global_flag!=gf_children)))) {
               fcount++;
           }
        }
        res=(struct template_t**)malloc(sizeof(struct template_t*)*fcount);
        fcount=(afield==NULL)?1:0;
        if(afield==NULL) res[0]=atemplate;
        for(tpl=mesh->templates.first; tpl!=NULL; tpl=tpl->next) {
           if((((tpl->parent_template==NULL)&&(tpl->global_flag==gf_children))||((tpl->parent_template==NULL)&&(tpl->global_flag==gf_child)&&(atemplate->global_flag==gf_none)&&(atemplate->parent_template==NULL))|| 
             (tpl->parent_template==atemplate))&&(!((afield!=NULL)&&(tpl==afield->owner)&&(tpl->global_flag!=gf_children)))) {
               res[fcount]=tpl;
               fcount++;
           }
        }
        *count=fcount;
    }
    return res;
}

EXTERN DLLEXPORT struct template_field_t **GetSupportedFields(struct automationmesh_t *mesh, struct template_t *atemplate, struct template_field_t *afield, uint64_t *count) {
    if(count==NULL) return NULL;
    uint8_t sptcount;
    struct template_t **supptpls;
    if(atemplate&&afield) {
       supptpls=GetSupportedTemplates(atemplate,afield,&sptcount); 
    } else {
       supptpls=GetSystemTemplates(mesh,&sptcount);
    }
    if(supptpls==NULL) return NULL;
    uint64_t fcount=0;
    uint64_t i;
    for(i=0; i<sptcount; i++) {
        if((supptpls[i]==atemplate)||((afield==NULL)&&(supptpls[i]->global_flag==gf_none)&&((supptpls[i]->parent_template==NULL)||((supptpls[i]->parent_template==atemplate))))||
                ((supptpls[i]->global_flag==gf_children)&&
                 (((supptpls[i]->parent_template==NULL)&&(afield!=NULL))||
                  ((supptpls[i]->parent_template!=NULL))
                 )
                )||
                ((supptpls[i]->global_flag==gf_child)&&
                 (((supptpls[i]->parent_template==NULL)&&(afield!=NULL)&&(atemplate->parent_template==NULL))||
                  ((supptpls[i]->parent_template!=NULL)&&(supptpls[i]->parent_field==NULL)&&(afield!=NULL)&&(supptpls[i]->parent_template==atemplate))||
                  ((supptpls[i]->parent_template!=NULL)&&(supptpls[i]->parent_field!=NULL)&&(supptpls[i]->parent_field==afield))
                 )
                )
        ) {
            fcount+=supptpls[i]->fields.count;
        }
    }
    struct template_field_t **res = (struct template_field_t**)malloc(sizeof(struct template_field_t*)*fcount);
    fcount=0;
    for(i=0; i<sptcount; i++) {
        if((supptpls[i]==atemplate)||((afield==NULL)&&(supptpls[i]->global_flag==gf_none)&&((supptpls[i]->parent_template==NULL)||((supptpls[i]->parent_template==atemplate))))||
                ((supptpls[i]->global_flag==gf_children)&&
                 (((supptpls[i]->parent_template==NULL)&&(afield!=NULL))||
                  ((supptpls[i]->parent_template!=NULL))
                 )
                )||
                ((supptpls[i]->global_flag==gf_child)&&
                 (((supptpls[i]->parent_template==NULL)&&(afield!=NULL)&&(atemplate->parent_template==NULL))||
                  ((supptpls[i]->parent_template!=NULL)&&(supptpls[i]->parent_field==NULL)&&(afield!=NULL)&&(supptpls[i]->parent_template==atemplate))||
                  ((supptpls[i]->parent_template!=NULL)&&(supptpls[i]->parent_field!=NULL)&&(supptpls[i]->parent_field==afield))
                 )
                )
        ) {
            struct template_field_t *tpl;
            for(tpl=supptpls[i]->fields.first; tpl!=NULL; tpl=tpl->next) {
                res[fcount]=tpl;
                fcount++;
            }
        }
    }
    *count=fcount;
    return res;
}

EXTERN DLLEXPORT bool PushQueueEvent(struct eventqueue_t *queue, struct event_item_t *event) {
    pthread_mutex_lock(&queue->mtx);
    struct eventqueue_item_t* item=(struct eventqueue_item_t*)calloc(1,sizeof(struct eventqueue_item_t));
    item->head=event;
    if(queue->last) {
        queue->last->next=item;
        queue->last=item;
    } else {
        queue->first=item;
        queue->last=item;
    }
    pthread_cond_signal(&queue->cond);
    pthread_mutex_unlock(&queue->mtx);
    return true;  
}

EXTERN DLLEXPORT bool PushEvent(struct automationmesh_t *mesh, struct event_item_t *event) {
    if(mesh==NULL) return false;
    return PushQueueEvent(&mesh->events, event);
}

EXTERN DLLEXPORT struct event_item_t *PopQueueEvent(struct eventqueue_t *queue) {
//    pthread_mutex_lock(&queue->mtx);
    struct event_item_t *res=NULL;
    if(queue->first) {
        struct eventqueue_item_t *item=queue->first;
        queue->first=item->next;
        if(item->next==NULL) {
            queue->last=NULL;
        }
        res=item->head;
        free(item);
    }
//    pthread_mutex_unlock(&queue->mtx);
    return res;   
}

EXTERN DLLEXPORT struct event_item_t *PopEvent(struct automationmesh_t *mesh) {
    if(mesh==NULL) return NULL;
    return PopQueueEvent(&mesh->events);
}
 
DLLLOCAL struct property_t *NewProperty(struct automationmesh_t* amesh, struct template_field_t *afield, struct value_t *value, struct timespec *datetime, uint64_t id) {
    if(amesh==NULL) return NULL;
    if(datetime==NULL) return NULL;
    if(afield==NULL) return NULL;
    if(afield->owner==NULL) return NULL;
    if(afield->owner->mesh!=amesh) return NULL;
    bool canprocess=true;
    if(GET_SYSID(id)==0) {
        id=SET_SYSID(id,amesh->system_id);
    } else if((id&0xFFFFFFFF)==0) {
        canprocess=false;
    }
    struct system_t* sys=NULL;
    if(canprocess) {
        sys=(struct system_t*)FindIndexLink(amesh->sysprops.systemindex,amesh->sysprops.systemcount,id>>32);
        if(sys==NULL) {
            sys=(struct system_t*)calloc(1,sizeof(struct system_t));
            sys->id=GET_SYSID(id);
            if(amesh->sysprops.lastsystem) {
                sys->last=amesh->sysprops.lastsystem;
                amesh->sysprops.lastsystem->next=sys;
                amesh->sysprops.lastsystem=sys;
            } else {
                amesh->sysprops.firstsystem=sys;
                amesh->sysprops.lastsystem=sys;
            }
            AddIndex(&amesh->sysprops.systemindex,amesh->sysprops.systemcount, sys->id, sys);
            amesh->sysprops.systemcount++;
        }
    }
    if((GET_SYSID(id)==amesh->system_id)&&((id&0xFFFFFFFF)==0)) { //new property for current system
        id = GEN_SYSPROP(amesh->system_id, afield->owner->id, afield->type, afield->id, 0);
        id = SET_PROPNUM(id, FindLikeIndex(sys->index, sys->count, id));
    } else {
        if(FindIndex(sys->index,sys->count,id)!=-1) canprocess=false; //duplicate
    }
    struct property_t *res = NULL;
    if(canprocess) {
        res = (struct property_t*)calloc(1,sizeof(struct property_t));
        res->field = afield;
        res->value = CreateValue();
        SetValue(value, res->value);
        res->id=id;
        memcpy(&res->datetime, datetime, sizeof(struct timespec));
        AddIndex(&sys->index, sys->count, res->id, res);
        sys->count++;
    }
    return res;
}

DLLLOCAL uint32_t PropValueSize(struct value_t* value, uint8_t type) {
    if(value==NULL) return 0;
    switch(type) {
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
        case vt_string: {
            switch(value->type) {
                case vt_double: {
                    char* tmpstr=(char*)malloc(sizeof(char*)*64);
                    sprintf(tmpstr,"%f",value->numeric);
                    uint32_t len=strlen(tmpstr);
                    free(tmpstr);
                    return len;
                } break;
                case vt_datetime: {
                    char* tmpstr=(char*)malloc(sizeof(char*)*64);
                    struct tm tmptm;
                    localtime_r(&value->datetime.tv_sec, &tmptm);
                    sprintf(tmpstr, "%02u:%02u:%02u.%03u %02u.%02u.%04u", tmptm.tm_hour, tmptm.tm_min, tmptm.tm_sec, (uint16_t)(value->datetime.tv_nsec/1000000), tmptm.tm_mday, tmptm.tm_mon, tmptm.tm_year+1900);
                    uint32_t len=strlen(tmpstr);
                    free(tmpstr);
                    return len;
                } break;
                case vt_rawdata: {
                    return strnlen((char*)value->data,value->datalen);
                } break;
            }
        } break;
        case vt_datetime: {
            return sizeof(uint32_t)*2;
        } break;
        case vt_file:    
        case vt_image:    
        case vt_rawdata:
        case vt_stream: {
            switch(value->type) {
                case vt_double: {
                    return sizeof(double);
                } break;
                case vt_datetime: {
                    return sizeof(uint32_t)*2;
                } break;
                case vt_file:
                case vt_image: 
                case vt_rawdata: 
                case vt_stream: {
                    return value->datalen;
                } break;
            }
        } break;
    }
    return 0;
}

EXTERN DLLEXPORT char *translate(struct automationmesh_t* mesh, const char* lang, const char* name) {
    if(mesh==NULL) return NULL;
    if(lang==NULL) return NULL;
    if(name==NULL) return NULL;
    return mesh->translate_callback(lang, name);
}

EXTERN DLLEXPORT struct event_item_t *translate_event(struct automationmesh_t* mesh, const char* lang, const char* name) {
    char* localisedstr=translate(mesh, lang, name);
    struct event_item_t* event = (struct event_item_t*)CreateLocalizeEvent(lang, name, localisedstr);
    free(localisedstr);
    return event;
}

EXTERN DLLEXPORT bool EnterCriticalSection(struct automationmesh_t *amesh) {
    if(amesh==NULL) return false;
    pthread_mutex_lock(&amesh->mtx);
    return true;
}

EXTERN DLLEXPORT bool ProtectFromAccedentalDeletion(struct automationmesh_t *amesh) {
    if(amesh==NULL) return false;
    pthread_rwlock_rdlock(&amesh->dellock);
    return true;
}

EXTERN DLLEXPORT bool LeaveCriticalSection(struct automationmesh_t *amesh) {
    if(amesh==NULL) return false;
    pthread_mutex_unlock(&amesh->mtx);
    return true;
}

EXTERN DLLEXPORT bool UnprotectFromAccedentalDeletion(struct automationmesh_t *amesh) {
    if(amesh==NULL) return false;
    pthread_rwlock_unlock(&amesh->dellock);
    return true;
}

EXTERN DLLEXPORT const char* GetTypeName(uint8_t atype) {
    switch(atype) {
        case vt_empty: return "empty";
        case vt_int8: return "int8";
        case vt_int16: return "int16";
        case vt_int32: return "int32";
        case vt_int64: return "int64";
        case vt_float: return "float";
        case vt_double: return "double";
        case vt_datetime: return "datetime";
        case vt_string: return "string";
        case vt_boolean: return "boolean";
        case vt_image: return "image";
        case vt_file: return "file";
        case vt_rawdata: return "rawdata";
        case vt_stream: return "stream";
        default: return "unknown";
    }
}

EXTERN DLLEXPORT int8_t GetTypeSize(uint8_t atype) {
    switch(atype) {
        case vt_empty: return 0;
        case vt_int8: return 1;
        case vt_int16: return 2;
        case vt_int32: return 4;
        case vt_int64: return 8;
        case vt_float: return 4;
        case vt_double: return 8;
        case vt_datetime: return 8;
        case vt_string: return -1;
        case vt_boolean: return 1;
        case vt_image: return -1;
        case vt_file: return -1;
        case vt_rawdata: return -1;
        case vt_stream: return -1;
        default: return 0;
    }
}

//Templates manipulation functions
EXTERN DLLEXPORT struct template_t *AddTemplate(struct automationmesh_t* amesh, char* aname, uint8_t id) {
    if(amesh==NULL) return NULL;
    if(aname==NULL) return NULL;
    struct template_t* res=NULL;
    bool canprocess=true;
    pthread_mutex_lock(&amesh->mtx);
    if(aname) res=(struct template_t*)FindIndexLinkS(amesh->templates.nameindex,amesh->templates.count,aname);
    if(id!=0) {
        if(res==NULL) {
            res=(struct template_t*)FindIndexLink(amesh->templates.index,amesh->templates.count,id);
        }
        if((res!=NULL)&&((strcmp(aname,res->name)!=0)||(id!=res->id))) {
            res=NULL;
            canprocess=false;
        }
    }
    if(canprocess&&(res==NULL)) {
        res = (struct template_t*)calloc(1,sizeof(struct template_t));
        res->name = strdup(aname);
        if(amesh->templates.count>0) {
            res->id = amesh->templates.index[amesh->templates.count-1].id+1;
        } else {
            res->id = 1;
        }
        res->mesh=amesh;
        res->global_flag=gf_none;
        if(amesh->templates.last) {
            amesh->templates.last->next=res;
            amesh->templates.last=res;
        } else {
            amesh->templates.first=res;
            amesh->templates.last=res;
        }
        AddIndex(&amesh->templates.index,amesh->templates.count, res->id, res);
        AddIndexS(&amesh->templates.nameindex,amesh->templates.count, res->name, res);
        amesh->templates.count++;
    }
    pthread_mutex_unlock(&amesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct template_t **GetTemplates(struct automationmesh_t* amesh, uint8_t *count) {
    struct template_t** res=NULL;
    if(amesh==NULL) return NULL;
    if(count==NULL) return NULL;
    pthread_mutex_lock(&amesh->mtx);
    *count=amesh->templates.count;
    if(amesh->templates.count>0) {
        res=(struct template_t**)malloc(amesh->templates.count*sizeof(struct template_t*));
        uint64_t i=0;
        struct template_t* ftpl;
        for(ftpl=amesh->templates.first; ftpl!=NULL; ftpl=ftpl->next) {
            res[i++]=ftpl;
        }
    }
    pthread_mutex_unlock(&amesh->mtx);
    return res;
}

//Getting template list of root system
EXTERN DLLEXPORT struct template_t **GetSystemTemplates(struct automationmesh_t* amesh, uint8_t *count) {
    struct template_t** res=NULL;
    if(amesh==NULL) return NULL;
    if(count==NULL) return NULL;
    pthread_mutex_lock(&amesh->mtx);
    uint32_t fcount=0;
    struct template_t* ftpl;
    for(ftpl=amesh->templates.first; ftpl!=NULL; ftpl=ftpl->next) {
        if((ftpl->global_flag==gf_none)&&(ftpl->parent_template==NULL)&&(ftpl->parent_field==NULL)) {
            fcount++;
        }
    }
    *count=fcount;
    if(fcount>0) {
        res=(struct template_t**)malloc(fcount*sizeof(struct template_t*));
        uint64_t i=0;
        for(ftpl=amesh->templates.first; ftpl!=NULL; ftpl=ftpl->next) {
            if((ftpl->global_flag==gf_none)&&(ftpl->parent_template==NULL)&&(ftpl->parent_field==NULL)) {
                res[i++]=ftpl;
            }
        }
    }
    pthread_mutex_unlock(&amesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct event_item_t* GetTemplateAsEvent(struct template_t* atemplate) {
    if(atemplate==NULL) return NULL;
    if(atemplate->mesh==NULL) return NULL;
    pthread_mutex_lock(&atemplate->mesh->mtx);
    struct event_item_t* res = (struct event_item_t*)CreateTemplateEvent(atemplate->id, atemplate->name, atemplate->global_flag, atemplate->parent_template?atemplate->parent_template->name:NULL, atemplate->parent_field?atemplate->parent_field->name:NULL);
    pthread_mutex_unlock(&atemplate->mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct event_item_t* GetTemplateFieldAsEvent(struct template_field_t* atemplatefield) {
    if(atemplatefield==NULL) return NULL;
    if(atemplatefield->owner==NULL) return NULL;
    if(atemplatefield->owner->mesh==NULL) return NULL;
    pthread_mutex_lock(&atemplatefield->owner->mesh->mtx);
    struct event_item_t* res = (struct event_item_t*)CreateTemplateFieldEvent(atemplatefield->owner->name, atemplatefield->id, atemplatefield->name, atemplatefield->type, atemplatefield->multiply);
    pthread_mutex_unlock(&atemplatefield->owner->mesh->mtx);
    return res;
}

EXTERN DLLEXPORT char* GetTemplateName(struct template_t* atemplate) {
    if(atemplate==NULL) return NULL;
    return strdup(atemplate->name);
}

EXTERN DLLEXPORT uint8_t GetTemplateId(struct template_t* atemplate) {
    if(atemplate==NULL) return 0;
    return atemplate->id;
}
    
EXTERN DLLEXPORT struct template_field_t *AddTemplateField(struct template_t* stemplate, uint8_t atype, char* aname, bool amultiple) {
    if(stemplate==NULL) return NULL;
    if(stemplate->mesh==NULL) return NULL;
    struct template_field_t *res=NULL;
    pthread_mutex_lock(&stemplate->mesh->mtx);
    res=(struct template_field_t*)FindIndexLinkS(stemplate->fields.nameindex,stemplate->fields.count,aname);
    if(res!=NULL) {
        if((res->type!=atype)||(res->multiply!=amultiple)) res=NULL;
    } else {
        res=(struct template_field_t*)calloc(1,sizeof(struct template_field_t));
        if((stemplate->name==aname)&&(amultiple)&&(atype==vt_empty)) {
            res->id = 0;
        } else {
            uint16_t id=1;
            struct template_field_t* tf;
            for(tf=stemplate->fields.first; tf!=NULL; tf=tf->next) {
                if(tf->type==atype) id++;
            }
            res->id = id;
        }
        res->name = strdup(aname);
        res->owner=stemplate;
        res->type=atype;
        res->multiply=amultiple;
        if(stemplate->fields.last) {
            stemplate->fields.last->next=res;
            stemplate->fields.last=res;
        } else {
            stemplate->fields.first=res;
            stemplate->fields.last=res;
        }
        AddIndexS(&stemplate->fields.nameindex,stemplate->fields.count, res->name, res);
        stemplate->fields.count++;
    }
    pthread_mutex_unlock(&stemplate->mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct template_field_t **GetTemplateFields(struct template_t* stemplate, uint32_t *count) {
    if(stemplate==NULL) return NULL;
    if(stemplate->mesh==NULL) return NULL;
    struct template_field_t **res=NULL;
    pthread_mutex_lock(&stemplate->mesh->mtx);
    *count=stemplate->fields.count;
    if(stemplate->fields.count>0) {
        res=(struct template_field_t**)malloc(stemplate->fields.count*sizeof(struct template_field_t*));
        uint64_t i=0;
        struct template_field_t* ftpl;
        for(ftpl=stemplate->fields.first; ftpl!=NULL; ftpl=ftpl->next) {
            res[i++]=ftpl;
        }
    }
    pthread_mutex_unlock(&stemplate->mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct template_field_t *GetTemplateField(struct template_t* stemplate, char* name) {
    if(stemplate==NULL) return NULL;
    if(stemplate->mesh==NULL) return NULL;
    if(name==NULL) return NULL;
    struct template_field_t *res=NULL;
    pthread_mutex_lock(&stemplate->mesh->mtx);
    res=(struct template_field_t*)FindIndexLinkS(stemplate->fields.nameindex,stemplate->fields.count,name);
    pthread_mutex_unlock(&stemplate->mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct template_field_t *GetTemplateFieldById(struct template_t* stemplate, uint8_t atype, uint32_t id) {
    if(stemplate==NULL) return NULL;
    if(stemplate->mesh==NULL) return NULL;
    struct template_field_t *res=NULL;
    struct template_field_t* tf;
    pthread_mutex_lock(&stemplate->mesh->mtx);
    for(tf=stemplate->fields.first; tf!=NULL; tf=tf->next) {
        if((tf->type==atype)&&(tf->id==id)) res=tf;
    };
    pthread_mutex_unlock(&stemplate->mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct template_t *GetFieldTemplate(struct template_field_t* afield) {
    if(afield==NULL) return NULL;
    return afield->owner;
}

EXTERN DLLEXPORT uint8_t GetFieldType(struct template_field_t* afield) {
    if(afield==NULL) return vt_empty;
    return afield->type;
}

EXTERN DLLEXPORT bool GetFieldMultiple(struct template_field_t* afield) {
    if(afield==NULL) return false;
    return afield->multiply;
}

EXTERN DLLEXPORT char* GetFieldName(struct template_field_t* afield) {
    if(afield==NULL) return NULL;
    return strdup(afield->name);
}

EXTERN DLLEXPORT uint32_t GetFieldId(struct template_field_t* afield) {
    if(afield==NULL) return 0;
    return afield->id;
}

EXTERN DLLEXPORT bool AssocTemplate(struct template_t* stemplate, uint8_t dglobal_flag, struct template_t* dtemplate, struct template_field_t* dfield) {
    if(stemplate==NULL) return false;
    if(stemplate->mesh==NULL) return false;
    if((dtemplate==NULL)&&(dfield!=NULL)) dtemplate=dfield->owner;
    if((dtemplate!=NULL)&&(dtemplate->mesh!=stemplate->mesh)) return false;
    if((dtemplate==NULL)&&(dfield!=NULL)) return false;
    if((dtemplate!=NULL)&&(dfield!=NULL)&&(dfield->owner!=dtemplate)) return false;
    pthread_mutex_lock(&stemplate->mesh->mtx);
    stemplate->global_flag=dglobal_flag;
    stemplate->parent_template=dtemplate;
    stemplate->parent_field=dfield;
    if((dglobal_flag==gf_none)&&(dtemplate==NULL)&&(dfield==NULL)) AddTemplateField(stemplate, vt_empty, stemplate->name, true);
    pthread_mutex_unlock(&stemplate->mesh->mtx);
    return true;
}

EXTERN DLLEXPORT bool GetTemplateAssoc(struct template_t* stemplate, uint8_t *dglobal_flag, struct template_t** dtemplate, struct template_field_t** dfield) {
    if(stemplate==NULL) return false;
    if(stemplate->mesh==NULL) return false;
    if((dglobal_flag==NULL)||(dtemplate==NULL)||(dfield==NULL)) return false;
    pthread_mutex_lock(&stemplate->mesh->mtx);
    *dglobal_flag=stemplate->global_flag;
    *dtemplate=stemplate->parent_template;
    *dfield=stemplate->parent_field;
    pthread_mutex_unlock(&stemplate->mesh->mtx);
    return true;
}

EXTERN DLLEXPORT struct property_t **GetProperties(struct automationmesh_t* smesh, uint64_t *count) {
    if(smesh==NULL) return NULL;
    if(count==NULL) return NULL;
    struct property_t **res = NULL;
    pthread_mutex_lock(&smesh->mtx);
    uint64_t fcount=0;
    struct system_t* sys;
    for(sys=smesh->sysprops.firstsystem; sys!=NULL; sys=sys->next) {
        fcount+=sys->count;
    }
    res=(struct property_t**)malloc(sizeof(struct property_t*)*fcount);
    fcount=0;
    for(sys=smesh->sysprops.firstsystem; sys!=NULL; sys=sys->next) {
        uint64_t i;
        for(i=0;i<sys->count;i++) {
            res[fcount]=(struct property_t*)sys->index[i].link;
            fcount++;
        }
    }
    *count=fcount;
    pthread_mutex_unlock(&smesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t **GetSysProperties(struct automationmesh_t* smesh, uint64_t *count) {
    if(smesh==NULL) return NULL;
    if(count==NULL) return NULL;
    struct property_t **res = NULL;
    pthread_mutex_lock(&smesh->mtx);
    uint64_t fcount=0;
    struct system_t* sys;
    for(sys=smesh->sysprops.firstsystem; sys!=NULL; sys=sys->next) {
        if(sys->id==smesh->system_id) fcount+=sys->count;
    }
    res=(struct property_t**)malloc(sizeof(struct property_t*)*fcount);
    fcount=0;
    for(sys=smesh->sysprops.firstsystem; sys!=NULL; sys=sys->next) {
        uint64_t i;
        if(sys->id==smesh->system_id) for(i=0;i<sys->count;i++) {
            res[fcount]=(struct property_t*)sys->index[i].link;
            fcount++;
        }
    }
    *count=fcount;
    pthread_mutex_unlock(&smesh->mtx);
    return res;
}

EXTERN DLLEXPORT uint32_t GetLocalSystemId(struct automationmesh_t* smesh) {
    if(smesh==NULL) return 0;
    return smesh->system_id;
}

EXTERN DLLEXPORT struct property_t **GetSysPropertiesByField(struct automationmesh_t* smesh, struct template_field_t* field, uint64_t *count) {
    if(smesh==NULL) return NULL;
    if(count==NULL) return NULL;
    struct property_t **res = NULL;
    pthread_mutex_lock(&smesh->mtx);
    uint64_t fcount=0;
    struct system_t* sys;
    for(sys=smesh->sysprops.firstsystem; sys!=NULL; sys=sys->next) {
        uint64_t i;
        if(sys->id==smesh->system_id) for(i=0;i<sys->count;i++) {
            if(((struct property_t*)sys->index[i].link)->field==field) fcount+=sys->count;
        }
    }
    res=(struct property_t**)malloc(sizeof(struct property_t*)*fcount);
    fcount=0;
    for(sys=smesh->sysprops.firstsystem; sys!=NULL; sys=sys->next) {
        uint64_t i;
        if(sys->id==smesh->system_id) for(i=0;i<sys->count;i++) {
            if(((struct property_t*)sys->index[i].link)->field==field) { res[fcount]=(struct property_t*)sys->index[i].link; fcount++; }
        }
    }
    *count=fcount;
    pthread_mutex_unlock(&smesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t **GetChildPropertiesByField(struct property_t* sproperty, struct template_field_t* field, uint64_t *count) {
    if(sproperty==NULL) return NULL;
    if(count==NULL) return NULL;
    if(sproperty->field==NULL) return NULL;
    if(sproperty->field->owner==NULL) return NULL;
    if(!field->multiply) return NULL;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return NULL;
    struct property_t **res = NULL;
    pthread_mutex_lock(&mesh->mtx);
    if(sproperty->properties.count>0) {
        uint64_t i,fcount=0;
        struct index_t* index=sproperty->properties.index;
        for(i=0;i<sproperty->properties.count;i++) {
            if(((struct property_t*)index[i].link)->field==field) fcount++;
        }
        res=(struct property_t**)malloc(sizeof(struct property_t*)*fcount);
        for(i=0;i<sproperty->properties.count;i++) {
            if(((struct property_t*)index[i].link)->field==field) res[i]=(struct property_t*)index[i].link;
        }
        *count=fcount;
    }
    pthread_mutex_unlock(&mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t *GetChildPropertyByField(struct property_t* sproperty, struct template_field_t* field) {
    if(sproperty==NULL) return NULL;
    if(field==NULL) return NULL;
    if(field->multiply) return NULL;
    struct property_t* res=NULL;
    uint64_t i,count;
    struct property_t** properties = GetChildPropertiesByField(sproperty, field, &count);
    if(properties) {
        for(i=0; i<count; i++) {
            if(properties[i]->field==field) {
                res=properties[i];
                break;
            }
        }
        free(properties);
    }
    return res;
}

EXTERN DLLEXPORT struct property_t **GetChildProperties(struct property_t* sproperty, uint64_t *count) {
    if(sproperty==NULL) return NULL;
    if(count==NULL) return NULL;
    if(sproperty->field==NULL) return NULL;
    if(sproperty->field->owner==NULL) return NULL;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return NULL;
    struct property_t **res = NULL;
    pthread_mutex_lock(&mesh->mtx);
    *count=sproperty->properties.count;
    if(sproperty->properties.count>0) {
        res=(struct property_t**)malloc(sizeof(struct property_t*)*sproperty->properties.count);
        struct index_t* index=sproperty->properties.index;
        uint64_t i;
        for(i=0;i<sproperty->properties.count;i++) {
            res[i]=(struct property_t*)index[i].link;
        }
    }
    pthread_mutex_unlock(&mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t *GetProperty(struct automationmesh_t* smesh, uint64_t aid) {
    if(smesh==NULL) return NULL;
    pthread_mutex_lock(&smesh->mtx);
    struct property_t *res=NULL;
    struct system_t* sys=(struct system_t*)FindIndexLink(smesh->sysprops.systemindex,smesh->sysprops.systemcount,GET_SYSID(aid));
    if(sys!=NULL) {
        res=(struct property_t*)FindIndexLink(sys->index,sys->count,aid);
    }
    pthread_mutex_unlock(&smesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t *GetChildProperty(struct property_t* sproperty, uint64_t aid) {
    if(sproperty==NULL) return NULL;
    if(sproperty->field==NULL) return NULL;
    if(sproperty->field->owner==NULL) return NULL;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return NULL;
    pthread_mutex_lock(&mesh->mtx);
    struct property_t *res = (struct property_t*)FindIndexLink(sproperty->properties.index,sproperty->properties.count,aid);
    pthread_mutex_unlock(&mesh->mtx);
    return res;
}

DLLLOCAL struct template_field_t **GetPropertyFieldsAllowedEx(struct automationmesh_t* mesh, struct property_t* sproperty, uint64_t *count, uint64_t id) {
    if(sproperty) {
        if(sproperty->field==NULL) return NULL;
        if(sproperty->field->owner==NULL) return NULL;
    }
    if(count==NULL) return NULL;
    struct template_field_t **res=NULL;
    if(mesh==NULL) return NULL;
    if((sproperty)&&(mesh!=sproperty->field->owner->mesh)) return NULL;
    pthread_mutex_lock(&mesh->mtx);
    uint64_t tmpcount;
    struct template_field_t **tmpres;
    tmpres=GetSupportedFields(mesh,sproperty?sproperty->field->owner:NULL,sproperty?sproperty->field:NULL,&tmpcount);
    if(tmpres!=NULL) {
        res=(struct template_field_t**)calloc(tmpcount,sizeof(struct template_field_t*));
        uint64_t i=0,r;
        for(r=0; r<tmpcount; r++) {
            bool canadd=true;
            if(!tmpres[r]->multiply) {
                if(sproperty) { //child
                    struct property_t *prop;
                    for(prop=sproperty->properties.first; prop!=NULL; prop=prop->next) {
                        if(prop->field==tmpres[r]) {
                            canadd=false;
                            break;
                        }
                    }
                } else { //system
                    uint32_t sysid=GET_SYSID(id);
                    uint64_t i,fcount=0;
                    if(sysid==0) sysid=mesh->system_id;
                    struct property_t** properties=GetProperties(mesh, &fcount);
                    if(properties) {
                        for(i=0; i<fcount; i++) {
                            if((GET_SYSID(properties[i]->id)==sysid)&&(properties[i]->field==tmpres[r])) {
                                canadd=false;
                                break;
                            }
                        }
                        free(properties);
                    }
                }
            }
            if(canadd) {
                res[i]=tmpres[r];
                i++;
            }
        }
        if(i==0) {
            free(res);
            res=NULL;
        } else {
            res=(struct template_field_t**)realloc(res,i*sizeof(struct template_field_t*));
        }
        *count=i;
        free(tmpres);
    }
    pthread_mutex_unlock(&mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t *AddPropertyEx(struct property_t* sproperty, struct template_field_t* afield, struct value_t* value, struct timespec* datetime, uint64_t id) {
    if(afield==NULL) return NULL;
    if(afield->owner==NULL) return NULL;
    if(sproperty!=NULL) {
        if(sproperty->field==NULL) return NULL;
        if(sproperty->field->owner==NULL) return NULL;
        if(sproperty->field->owner->mesh!=afield->owner->mesh) return NULL;
    }
    struct automationmesh_t *mesh=afield->owner->mesh;
    if(mesh==NULL) return NULL;
    pthread_mutex_lock(&mesh->mtx);
    bool canadd=false;
    uint64_t tmpcount=0, i;
    struct template_field_t** tmpfields=GetPropertyFieldsAllowedEx(mesh,sproperty,&tmpcount,GetPropertyId(sproperty));
    for(i=0; i<tmpcount; i++) {
        if(afield==tmpfields[i]) {
            canadd=true;
            break;
        }
    }
    if(tmpfields) free(tmpfields);
    struct property_t *res = NULL;
    if(canadd) {
        if((datetime==NULL)||((datetime->tv_sec==0)&&(datetime->tv_nsec==0))) {//if date not set
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME,&ts);
            res = NewProperty(mesh, afield, value, &ts, id);
        } else {
            res = NewProperty(mesh, afield, value, datetime, id);
        }
        if(res!=NULL) {
            if(sproperty) {
                res->property=sproperty;
                if(sproperty->properties.last) {
                    res->last=sproperty->properties.last;
                    sproperty->properties.last->next=res;
                    sproperty->properties.last=res;
                } else {
                    sproperty->properties.first=res;
                    sproperty->properties.last=res;
                }
                AddIndex(&sproperty->properties.index, sproperty->properties.count, res->id, res);
                sproperty->properties.count++;
                
            }
            struct event_item_t* prope=GetPropertyAsEvent(res);
            if(prope) {
                if(!PushEvent(mesh,prope)) {
                    free(prope);
                }
            }
        }
    }
    pthread_mutex_unlock(&mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t *AddProperty(struct property_t* sproperty, struct template_field_t* afield, struct value_t* value, uint64_t id) {
    return AddPropertyEx(sproperty, afield, value, NULL, id);
}

EXTERN DLLEXPORT bool DeleteProperty(struct property_t* aproperty) {
    bool res=true;
    if(aproperty==NULL) return false;
    if(aproperty->field==NULL) return false;
    if(aproperty->field->owner==NULL) return false;
    struct automationmesh_t* mesh=aproperty->field->owner->mesh;
    if(mesh==NULL) return false;
    struct event_item_t *prope=(struct event_item_t*)GetPropertyAsEventEx(aproperty, NULL, NULL);
    pthread_mutex_lock(&mesh->mtx);
    pthread_rwlock_wrlock(&mesh->dellock);
    while(aproperty->properties.first!=NULL) {
        pthread_rwlock_unlock(&mesh->dellock);
        pthread_mutex_unlock(&mesh->mtx);
        DeleteProperty(aproperty->properties.first);
        pthread_mutex_lock(&mesh->mtx);
        pthread_rwlock_wrlock(&mesh->dellock);
    }
    struct system_t* sys=(struct system_t*)FindIndexLink(mesh->sysprops.systemindex,mesh->sysprops.systemcount,aproperty->id>>32);
    struct properties_t *props = NULL;
    if(aproperty->property) props=&aproperty->property->properties;
    if(sys!=NULL) {
        DelIndex(&sys->index,sys->count,aproperty->id);
        sys->count--;
        if(props) {
            DelIndex(&props->index,props->count,aproperty->id);
            props->count--;
        }
        if(aproperty->last) {
            aproperty->last->next=aproperty->next;
        }
        if(aproperty->next) {
            aproperty->next->last=aproperty->last;
        }
        if(props) {
            if(aproperty->last==NULL) {
                props->first=aproperty->next;
            }
            if(aproperty->next==NULL) {
                props->last=aproperty->last;
            }
        }
        DestroyValue(aproperty->value);
        free(aproperty);
        if(sys->count==0) {
            DelIndex(&mesh->sysprops.systemindex,mesh->sysprops.systemcount,sys->id);
            mesh->sysprops.systemcount--;
            if(sys->last) {
                sys->last->next=sys->next;
            }
            if(sys->next) {
                sys->next->last=sys->last;
            }
            if(sys->last==NULL) {
                mesh->sysprops.firstsystem=sys->next;
            }
            if(sys->next==NULL) {
                mesh->sysprops.lastsystem=sys->last;
            }
            free(sys);
        }
    } else res=false;
    if(!(res&&PushEvent(mesh,prope))) {
        free(prope);
    }
    pthread_rwlock_unlock(&mesh->dellock);
    pthread_mutex_unlock(&mesh->mtx);
    return res;
}

EXTERN DLLEXPORT struct property_t *GetParentProperty(struct property_t* aproperty) {
    if(aproperty==NULL) return NULL;
    return aproperty->property;
}

EXTERN DLLEXPORT struct template_field_t *GetPropertyField(struct property_t* aproperty) {
    if(aproperty==NULL) return NULL;
    return aproperty->field;
}

EXTERN DLLEXPORT uint64_t GetPropertyId(struct property_t* aproperty) {
    if(aproperty==NULL) return 0;
    return aproperty->id;
}

EXTERN DLLEXPORT struct value_t *GetPropertyValue(struct property_t* aproperty) {
    if(aproperty==NULL) return NULL;
    if(aproperty->field==NULL) return NULL;
    if(aproperty->property==NULL) return NULL;
    if(aproperty->field->owner==NULL) return NULL;
    struct automationmesh_t *mesh=aproperty->field->owner->mesh;
    if(mesh==NULL) return false;
    pthread_mutex_lock(&mesh->mtx);
    struct value_t* fvalue = CreateValue();
    if(fvalue&&!SetValue(aproperty->value,fvalue)) {
        DestroyValue(fvalue);
        fvalue=false;
    };
    pthread_mutex_unlock(&mesh->mtx);
    return fvalue;
}

EXTERN DLLEXPORT bool SendPropertyValue(struct property_t* sproperty, struct value_t* value) {
    bool res=true;
    if(sproperty==NULL) return false;
    if(value==NULL) return false;
    if(sproperty->field==NULL) return false;
    if(sproperty->field->owner==NULL) return false;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return false;
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct event_item_t* prope=(struct event_item_t*)GetPropertyAsEventEx(sproperty, value, &ts);
    if(!PushEvent(mesh,prope)) {
        free(prope);
        res=false;
    }
    return res;    
}

EXTERN DLLEXPORT bool SendPropertyValueEx(struct property_t* sproperty, struct value_t* value, struct timespec* datetime) {
    bool res=true;
    if(sproperty==NULL) return false;
    if(value==NULL) return false;
    if(sproperty->field==NULL) return false;
    if(sproperty->field->owner==NULL) return false;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return false;
    struct event_item_t* prope=(struct event_item_t*)GetPropertyAsEventEx(sproperty, value, datetime);
    if(!PushEvent(mesh,prope)) {
        free(prope);
        res=false;
    }
    return res;    
}

EXTERN DLLEXPORT bool SetPropertyValueEx(struct property_t* sproperty, struct value_t* value, struct timespec* datetime) {
    if(sproperty==NULL) return false;
    if(value==NULL) return false;
    if(datetime==NULL) return false;
    if(sproperty->field==NULL) return false;
    if(sproperty->property==NULL) return false;
    if(sproperty->field->owner==NULL) return false;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return false;
    pthread_mutex_lock(&mesh->mtx);
    SetValue(value,sproperty->value);
    memcpy(&sproperty->datetime, datetime, sizeof(struct timespec));
    pthread_mutex_unlock(&mesh->mtx);
    return true;
}

EXTERN DLLEXPORT bool SetPropertyValue(struct property_t* sproperty, struct value_t* value) {
    if(sproperty==NULL) return false;
    if(value==NULL) return false;
    if(sproperty->field==NULL) return false;
    if(sproperty->property==NULL) return false;
    if(sproperty->field->owner==NULL) return false;
    struct automationmesh_t *mesh=sproperty->field->owner->mesh;
    if(mesh==NULL) return false;
    pthread_mutex_lock(&mesh->mtx);
    SetValue(value,sproperty->value);
    clock_gettime(CLOCK_REALTIME,&sproperty->datetime);
    pthread_mutex_unlock(&mesh->mtx);
    return true;
}

EXTERN DLLEXPORT bool GetPropertyDate(struct property_t* sproperty, struct timespec *date) {
    if(sproperty==NULL) return false;
    if(date==NULL) return false;
    memcpy(date, &sproperty->datetime, sizeof(struct timespec));
    return true;
}

EXTERN DLLEXPORT struct template_field_t **GetPropertyFieldsAllowed(struct automationmesh_t* mesh, struct property_t* sproperty, uint64_t *count) {
    return GetPropertyFieldsAllowedEx(mesh, sproperty, count, 0);
}

EXTERN DLLEXPORT struct event_item_t *GetPropertyAsEventEx(struct property_t* aproperty, struct value_t* value, struct timespec *datetime) {
    if(aproperty==NULL) return NULL;
    if(aproperty->field==NULL) return NULL;
    if(aproperty->field->owner==NULL) return NULL;
    struct automationmesh_t *mesh=aproperty->field->owner->mesh;
    if(mesh==NULL) return NULL;
    pthread_mutex_lock(&mesh->mtx);
    void* data = NULL;
    uint32_t datalen = 0;
    struct timespec ts;
    if(!value) value=aproperty->value;
    if(value) {
        switch(GET_TYPE(aproperty->id)) {
            case vt_int8:
            case vt_boolean: {
                datalen=1;
                data=malloc(datalen);
                *(uint8_t*)data=GetValueAsNumber(value);
            } break;
            case vt_int16: {
                datalen=2;
                data=malloc(datalen);
                *(uint16_t*)data=GetValueAsNumber(value);
            } break;
            case vt_int32: {
                datalen=4;
                data=malloc(datalen);
                *(uint32_t*)data=GetValueAsNumber(value);
            } break;
            case vt_float: {
                datalen=4;
                data=malloc(datalen);
                *(float*)data=GetValueAsNumber(value);
            } break;
            case vt_int64: {
                datalen=8;
                data=malloc(datalen);
                *(uint64_t*)data=GetValueAsNumber(value);
            } break;
            case vt_double: {
                datalen=8;
                data=malloc(datalen);
                *(double*)data=GetValueAsNumber(value);
            } break;
            case vt_string: {
                data=GetValueAsString(value);
                datalen=strlen((char*)data);
            } break;
            case vt_datetime: {
                datalen=sizeof(struct timespec);
                data = GetValueAsDateTime(value);
            } break;
            case vt_file:    
            case vt_image:    
            case vt_rawdata: {
                data = GetValueAsBlob(value,&datalen);
            } break;
        }
    } else clock_gettime(CLOCK_REALTIME, &ts);
    struct event_item_t *prope=(struct event_item_t*)CreatePropertyEvent((value==NULL)?a_delete:a_write, aproperty->id, aproperty->property?(uint32_t)aproperty->property->id:0, (value==NULL)?&ts:((datetime==NULL)?&aproperty->datetime:datetime), data, datalen, 0, 0);
    if(data) free(data);
    pthread_mutex_unlock(&mesh->mtx);
    return prope;
}

EXTERN DLLEXPORT struct event_item_t *GetPropertyAsEvent(struct property_t* aproperty) {
    if(aproperty==NULL) return NULL;
    return GetPropertyAsEventEx(aproperty, aproperty->value, NULL);
}

EXTERN DLLEXPORT struct event_item_t** GetArchive(struct property_t* sproperty, struct timespec *firstdate, struct timespec *lastdate, uint64_t *count) {
    if(sproperty==NULL) return NULL;
    if(sproperty->field==NULL) return NULL;
    if(sproperty->field->owner==NULL) return NULL;
    if(sproperty->field->owner->mesh==NULL) return NULL;
    if(sproperty->field->owner->mesh->history_callback==NULL) return NULL;
    return sproperty->field->owner->mesh->history_callback(sproperty, firstdate, lastdate, count);
}

EXTERN DLLEXPORT struct value_t* CreateValue(void) {
    return (struct value_t*)calloc(1,sizeof(struct value_t));
}

EXTERN DLLEXPORT bool DestroyValue(struct value_t* avalue) {
    if(avalue==NULL) return false;
    switch(avalue->type) {
        case vt_rawdata: {
            free(avalue->data);
        }; break;
    }
    free(avalue);
    return true;
}

EXTERN DLLEXPORT bool SetValue(struct value_t* svalue, struct value_t *dvalue) {
    if(dvalue==NULL) return false;
    if(svalue==NULL) {
        dvalue->type=vt_empty;
        return true;
    }
    switch(dvalue->type) {
        case vt_rawdata: {
            free(svalue->data);
        }; break;
    }
    dvalue->type=svalue->type;
    switch(svalue->type) {
        case vt_double: {
            dvalue->numeric = svalue->numeric;
        } break;
        case vt_datetime: {
            memcpy(&dvalue->datetime,&svalue->datetime,sizeof(struct timespec));
        } break;
        case vt_rawdata: {
            dvalue->data = GetValueAsBlob(svalue,&dvalue->datalen);
        } break;
    }
    return true;
}

EXTERN DLLEXPORT bool SetValueAsNumber(struct value_t* svalue, double anumber) {
    if(svalue==NULL) return false;
    switch(svalue->type) {
        case vt_rawdata: {
            free(svalue->data);
            svalue->type=vt_double;
        } break;
        case vt_empty:
        case vt_datetime: {
            svalue->type=vt_double;
        } break;
    }
    svalue->numeric=anumber;
    return true;
}

EXTERN DLLEXPORT bool SetValueAsDateTime(struct value_t* svalue, struct timespec *adate) {
    if((svalue==NULL)||(adate==NULL)) return false;
    switch(svalue->type) {
        case vt_rawdata: {
            free(svalue->data);
            svalue->type=vt_datetime;
        } break;
        case vt_empty:
        case vt_double: {
            svalue->type=vt_datetime;
        } break;
    }
    memcpy(&svalue->datetime, adate, sizeof(struct timespec));
    return true;
}

EXTERN DLLEXPORT bool SetValueAsString(struct value_t* svalue, char *astring) {
    bool ret=false;
    if(astring==NULL) return false;
    ret=SetValueAsBLOB(svalue, (uint8_t*) astring, strlen(astring));
    svalue->type=vt_string;
    return ret;
}

EXTERN DLLEXPORT bool SetValueAsBLOB(struct value_t* svalue, uint8_t* adata, uint32_t adatalen) {
    if((svalue==NULL)||(adata==NULL)) return false;
    switch(svalue->type) {
        case vt_rawdata: {
            free(svalue->data);
            svalue->type=vt_rawdata;
        } break;
        case vt_empty:
        case vt_datetime: 
        case vt_double: {
            svalue->type=vt_rawdata;
        } break;
    }
    svalue->datalen=adatalen;
    if(adatalen>0) {
        svalue->data=(uint8_t*)malloc(adatalen);
        memcpy(svalue->data,adata,adatalen);
    } else {
        svalue->data=NULL;
    }
    return true;
}

EXTERN DLLEXPORT bool SetValueFromEvent(struct value_t* avalue, struct event_item_t *sproperty) {
    uint8_t action;
    uint64_t id;
    uint32_t parentid;
    struct timespec ts;
    void* data;
    uint32_t datalen;
    if((avalue==NULL)||(sproperty==NULL)) return false;
    if(RestorePropertyEvent(sproperty, &action, &id, &parentid, &ts, &data, &datalen, NULL, NULL)) {
        switch(GET_TYPE(id)) {
            case vt_boolean:
            case vt_int8: {
                return SetValueAsNumber(avalue, *(uint8_t*)data);
            } break;
            case vt_int16: {
                return SetValueAsNumber(avalue, *(uint16_t*)data);
            } break;
            case vt_int32: {
                return SetValueAsNumber(avalue, *(uint32_t*)data);
            } break;
            case vt_int64: {
                return SetValueAsNumber(avalue, *(uint64_t*)data);
            } break;
            case vt_float: {
                return SetValueAsNumber(avalue, *(float*)data);
            } break;
            case vt_double: {
                return SetValueAsNumber(avalue, *(double*)data);
            } break;
            case vt_file:    
            case vt_image:    
            case vt_rawdata: 
            case vt_string: {
                return SetValueAsBLOB(avalue, (uint8_t*)data, datalen);
            } break;
            case vt_datetime: {
                return SetValueAsDateTime(avalue, (struct timespec*)data);
            } break;
        }
    }
}

EXTERN DLLEXPORT double GetValueAsNumber(struct value_t *avalue) {
    if(avalue==NULL) return 0;    
    double res=0;
    switch(avalue->type) {
        case vt_datetime: {
            uint32_t tmpsec=avalue->datetime.tv_sec;
            res=tmpsec;
        } break;
        default: {
            res=avalue->numeric;
        } break;
    }
    return res;
}

EXTERN DLLEXPORT struct timespec *GetValueAsDateTime(struct value_t *avalue) {
    if(avalue==NULL) return NULL;    
    struct timespec *res=(struct timespec*)calloc(1,sizeof(struct timespec));
    switch(avalue->type) {
        case vt_double: {
            res->tv_sec=avalue->numeric;
        } break;
        case vt_datetime: {
            memcpy(res,&avalue->datetime, sizeof(struct timespec));
        } break;
    }
    return res;
}

EXTERN DLLEXPORT char *GetValueAsString(struct value_t *avalue) {
    if(avalue==NULL) return NULL;
    char *str;
    switch(avalue->type) {
        case vt_double: {
            char* tmpstr=(char*)malloc(sizeof(char*)*64);
            sprintf(tmpstr,"%f",avalue->numeric);
            str=tmpstr;
        } break;
        case vt_datetime: {
            char* tmpstr=(char*)malloc(sizeof(char*)*64);
            time_t tmptime=avalue->datetime.tv_sec;
            ctime_r(&tmptime,tmpstr);
            str=tmpstr;
        } break;
        case vt_rawdata: {
            uint32_t len=strnlen((char*)avalue->data, avalue->datalen);
            str=(char*)calloc(len+1, sizeof(char));
            memcpy(str, avalue->data, len);
        } break;
        default: {
            str=(char*)calloc(1,sizeof(char));
        }
    }
    return str;
}

EXTERN DLLEXPORT uint8_t *GetValueAsBlob(struct value_t *avalue, uint32_t *adatalen) {
    if((avalue==NULL)||(adatalen==NULL)) return NULL;    
    uint8_t *res;
    switch(avalue->type) {
        case vt_double: {
            res=(uint8_t*)malloc(sizeof(double));
            memcpy(res,&avalue->numeric,sizeof(double));
        } break;
        case vt_datetime: {
            res=(uint8_t*)malloc(sizeof(uint32_t)*2);
            uint32_t tmpval=avalue->datetime.tv_sec;
            memcpy(res,&tmpval,sizeof(uint32_t));
            tmpval=avalue->datetime.tv_nsec;
            memcpy(&res[sizeof(uint32_t)],&tmpval,sizeof(uint32_t));
        } break;
        case vt_rawdata: {
            *adatalen=avalue->datalen;
            if(avalue->datalen>0) {
                res=(uint8_t*)malloc(avalue->datalen);
                memcpy(res, avalue->data, avalue->datalen);
            } else {
                res=NULL;
            }
        } break;
        default: {
            res=NULL;
        }
    }
    return res;
}

EXTERN DLLEXPORT void logger(struct automationmesh_t *mesh, int pri, const char* format, ...) {
    if(mesh) {
        va_list  args;
        va_start(args, format);
        mesh->logger(pri,format,args);
        va_end(args);
    }
}

EXTERN DLLEXPORT int getloglev(struct automationmesh_t *mesh) {
    if(mesh) {
        return mesh->loglev;
    }
    return 0;
}

EXTERN DLLEXPORT char** getconfigkeys(struct config_t *config) {
    if(config==NULL) return NULL;
    char** res=(char**)calloc(sizeof(char*),config->count+1);
    uint32_t i;
    for(i=0;i<config->count;i++) {
        res[i]=config->items[i].key;
    }    
    return res;
}

EXTERN DLLEXPORT char* getconfigvalue(struct config_t *config, const char* key, const char* defvalue) {
    if(config==NULL) return (char*)defvalue;
    if(key==NULL) return (char*)defvalue;
    uint32_t i;
    for(i=0; i<config->count; i++) {
        if(strcasecmp(key,config->items[i].key)==0) {
            return (char*)config->items[i].value;
        }
    }
    return (char*)defvalue;
}

EXTERN DLLEXPORT int datecmp(const struct timespec *leftdt, const struct timespec *rightdt) {
    if((leftdt==NULL)&&(rightdt==NULL)) return 0;
    if((leftdt==NULL)&&(rightdt!=NULL)) return -1;
    if((leftdt!=NULL)&&(rightdt==NULL)) return 1;
    if(leftdt->tv_sec==rightdt->tv_sec) {
        if(leftdt->tv_nsec==rightdt->tv_nsec) return 0;
        if(leftdt->tv_nsec>rightdt->tv_nsec) return 1; else return -1;
    }
    if(leftdt->tv_sec>rightdt->tv_sec) return 1; else return -1;
}

EXTERN DLLEXPORT int valuecmp(const struct value_t *leftval, const struct value_t *rightval) {
    if((leftval==NULL)&&(rightval==NULL)) return 0;
    if((leftval==NULL)&&(rightval!=NULL)) return -1;
    if((leftval!=NULL)&&(rightval==NULL)) return 1;
    if(leftval->type==rightval->type) {
        switch(leftval->type) {
            case vt_double: {
                if(leftval->numeric == rightval->numeric) return 0;
                if(leftval->numeric>rightval->numeric) return 1; else return -1;
            } break;
            case vt_datetime: {
                return datecmp(&leftval->datetime, &rightval->datetime);
            } break;
            case vt_rawdata: {
                if(leftval->datalen == rightval->datalen) return memcmp(leftval->data, rightval->data, leftval->datalen);
                if(leftval->datalen>rightval->datalen) return 1; else return -1;
            } break;
            default: return 0;
        }
    }
    return 0;
}
