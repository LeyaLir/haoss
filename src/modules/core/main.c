#include <pthread.h>
#include <unistd.h>

#include <haoss/haossapi.h>
#include <haoss/logger.h>
#include <haoss/events.h>

#define mainloglevel module->loglevel

struct module_t {
    int loglevel;
    struct config_t *conf;
    struct automationmesh_t *mesh;
    pthread_cond_t execcond;
    pthread_mutex_t execmtx;
    bool terminating;
    struct template_field_t *fld_local;
    struct template_field_t *fld_datetime;
    struct template_field_t *fld_link;
    struct template_field_t *fld_dups;
};

EXTERN DLLEXPORT void* haoss_create(struct automationmesh_t *mesh, struct config_t* config) {
    struct module_t* module=(struct module_t*)malloc(sizeof(struct module_t));
    module->conf=config;
    module->mesh=mesh;
    module->loglevel=getloglev(mesh);
    module->terminating=false;
    module->fld_datetime=NULL;
    module->fld_link=NULL;
    pthread_mutex_init(&module->execmtx, NULL);
    pthread_cond_init(&module->execcond, NULL);
    log(LOG_DEBUG, "Core module create\n");
    return module;
}

EXTERN DLLEXPORT bool haoss_register(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    struct template_t *tpl=NULL;
    tpl=AddTemplate(module->mesh, (char*)"system", 0); //system object info
    if(tpl==NULL) return false;
    if((module->fld_local=AddTemplateField(tpl, vt_empty, "local", false))==NULL) return false;

    tpl=AddTemplate(module->mesh, (char*)"sysprop", 0); //system object info
    if(tpl==NULL) return false;
    if((module->fld_datetime=AddTemplateField(tpl, vt_datetime, "datetime", false))==NULL) return false;

    tpl=AddTemplate(mesh,(char*)"common",0); //all properties
    if(tpl==NULL) return false;
    if((module->fld_link=AddTemplateField(tpl, vt_int64, (char*)"link", 0))==NULL) return false;
    if((module->fld_dups=AddTemplateField(tpl, vt_boolean, (char*)"allow_duplicates", 0))==NULL) return false;

    log(LOG_DEBUG, "Core module registered\n");
    return true;
}

EXTERN DLLEXPORT bool haoss_execute(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    struct timespec ts;
    uint64_t count;
    struct property_t** properties;
    struct value_t* value;
    log(LOG_DEBUG, "Core module execute\n");
    pthread_mutex_lock(&module->execmtx);
    properties = GetSysPropertiesByField(module->mesh, module->fld_datetime, &count);
    if(properties) free(properties);
    if(count==0) {
        ProtectFromAccedentalDeletion(module->mesh);
        properties = GetSysPropertiesByField(module->mesh, module->fld_local, &count);
        if(count==1) {
            clock_gettime(CLOCK_REALTIME, &ts);
            value=CreateValue();
            SetValueAsDateTime(value, &ts);
            AddProperty(properties[0],module->fld_datetime,value,0);
        }
        if(properties) free(properties);
        UnprotectFromAccedentalDeletion(module->mesh);
    }
    while(true) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec+=1;
        pthread_cond_timedwait(&module->execcond, &module->execmtx, &ts);
        if(module->terminating) break;
        clock_gettime(CLOCK_REALTIME, &ts);
        value=CreateValue();
        if(value) {
            uint64_t i=0;
            SetValueAsDateTime(value, &ts);
            ProtectFromAccedentalDeletion(mesh);
            properties = GetSysPropertiesByField(module->mesh, module->fld_datetime, &count);
            if(properties) {
                for(i=0;i<count;i++) {
                    SendPropertyValue(properties[i], value);
                }
                free(properties);
            }
            UnprotectFromAccedentalDeletion(mesh);
            free(value);
        }
    }
    pthread_mutex_unlock(&module->execmtx);
    return true;
}

EXTERN DLLEXPORT bool haoss_event(struct module_t* module, struct event_item_t* event) {
    struct automationmesh_t *mesh=module->mesh;
    bool res=true;
    if((GET_EVENT(event->etype)==e_prop)&&(GET_ACTION(event->etype)==a_write)) {
        EnterCriticalSection(mesh);
        struct timespec ts;
        struct property_t* prop=GetProperty(mesh,GetPropertyIdFromEvent(event));
        if(prop) { //Property found
            struct timespec dt;
            GetPropertyDateFromEvent(event, &ts);
            GetPropertyDate(prop, &dt);
            //if event date is lower or equal as current value - drop event
            if(datecmp(&dt,&ts)>=0) {
                res=false;
            } else {
                struct value_t *fvalue = CreateValue();
                if(fvalue) { //save value
                    if(SetValueFromEvent(fvalue,event)) {
                        struct property_t* dupprop=GetChildPropertyByField(prop, module->fld_dups);
                        if(!(dupprop&&(GetValueAsNumber(GetPropertyValue(dupprop))==1))) {
                            if(valuecmp(fvalue,GetPropertyValue(prop))==0) res=false;
                        }  
                        if(res) {
                            if(GetPropertyField(prop)==module->fld_link) { //link property has been modified
                                        struct property_t *linkprop=GetProperty(mesh, GetValueAsNumber(fvalue));
                                        if(linkprop) {
                                            GetPropertyDate(linkprop,&dt);
                                            SendPropertyValueEx(GetParentProperty(prop), GetPropertyValue(linkprop), &dt); //send change from link
                                        }
                            } else {
                                uint64_t count,i,id=GetPropertyId(prop);
                                struct property_t** properties=GetSysPropertiesByField(mesh, module->fld_link, &count);
                                if(properties) {
                                    for(i=0; i<count; i++) {
                                        if(GetValueAsNumber(GetPropertyValue(properties[i]))==id) {
                                            SendPropertyValueEx(GetParentProperty(properties[i]), fvalue, &ts); //send change to the linked parameter
                                        }
                                    }
                                    free(properties);
                                }
                            }
                        }
                    }
                    DestroyValue(fvalue);
                }
            }
        } else { //Property not found
            res=false;
        }
        LeaveCriticalSection(mesh);
    }
    return res;
}

EXTERN DLLEXPORT bool haoss_destroy(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    module->terminating=true;
    log(LOG_DEBUG, "Core module destroy\n");
    pthread_mutex_lock(&module->execmtx);
    pthread_cond_signal(&module->execcond);
    pthread_mutex_unlock(&module->execmtx);
    free(module);
    return true;
}
