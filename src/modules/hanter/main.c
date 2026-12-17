#include <pthread.h>
#include <unistd.h>
#include <string.h>
#include <inttypes.h>
#include <dlfcn.h>
#include <dirent.h>
#include <stdio.h>

#include <haoss/haossapi.h>
#include <haoss/logger.h>
#include <haoss/hanter.h>
#include <haoss/events.h>
#include <inifiles.h>
#include <common.h>

//map for logger function
#define mainloglevel module->loglevel

//part of path to authentication libraries config files
#define CONF_AUTH "auth"

//structure describes HANTER system requests
struct module_request_quee_t {
    struct hanter_peer_t* peer; //peer, that crete request (copy of struct)
    uint8_t request; //request code (field code)
    struct module_request_quee_t* next;
};

typedef uint8_t (*authenticateuser_t)(char** username, const char* authdata, uint32_t datalen, char** answerdata, uint32_t *answerlen); //return username, auth state where bit 7 - authentication end, bit 6 - authentication success, bits 0-5 authentication sequence (max 64 steps), optional answer data may be returned
typedef bool (*authorizeuser_t)(const char* username, const char* acldata, uint8_t access); //in acl data - pass to library (has separeted values in format (user/group/all:rw;...))
typedef uint8_t (*registermodule_t)(struct inifile_t* conf, char** name); //return auth type code and link to STATIC module name
typedef uint8_t (*changepassword_t)(const char* username, const char* authdata, uint32_t datalen, char** answerdata, uint32_t *answerlen); //return change password state where bit 7 - change password end, bit 6 - change password success, bits 0-5 change password sequence (max 64 steps), optional answer data may be returned

//structure describes authentication library
struct auth_module_t {
    void* handle; //handle to the opened library
    char* name; //internal library name for logger
    uint8_t type; //authentication type code (see authentication library types description)
    //function entry points
    registermodule_t Register; //Register library and return it's name
    authenticateuser_t Authenticate; //Authenticate user (once or in several stages)
    authorizeuser_t Authorize; //Authorize access to the property/action
    changepassword_t ChangePasswd; //Change password of authenticated user
    struct auth_module_t* next;
};

//structure describes single authenticated usser
struct module_user_t {
    struct hanter_peer_t* peer; //authenticated peer info (copy of struct)
    char* username; //username for authorization process
    struct auth_module_t* authmodule; //link to authentication module
    struct timespec lastcheck; //last user action (unicast message)
    struct module_user_t* next;
};

//the next two structures are used in property id correction from foreign systems

//internal structure to store associated indexed array of registered templates of foreign system
struct module_template_t {
    uint32_t tplid; //template id
    struct index_t* fieldidx; //fields index
    uint64_t fieldcount; //total registered filed associations
    struct module_template_t* next; 
};

//internal structure to store sommon foreign system association info
struct module_system_t {
    struct hanter_peer_t* peer; //peer info (copy of struct)
    uint32_t sysid; //foreign system id
    struct module_template_t* templates; //list of templates
    struct index_t* templateidx; //indexed table of templates
    uint64_t templatecount; //total template count
    struct module_system_t* next;
};

//HANTER module info
struct module_t {
    int loglevel; //logging level
    struct config_t *conf; //link to module config (from load)
    struct automationmesh_t *mesh; //link to the HAOSS data
    struct hanter_server_t* server; //handle of started HANTER server instance
    pthread_cond_t execcond; //signal handler for mutual access critical inmodule variables
    pthread_mutex_t execmtx; //inmodule mutex
    bool terminating; //module needs to be terminated flag
    uint32_t localhost; //localhost address (127.0.0.1, from load)
    uint64_t authtimeout; //Configuration value represents authentication of users without no any action expires
    
    struct template_field_t *fld_syslocal; //link to system local template field (faster property search)
    struct template_field_t* fld_address; //link to the address field of remote system
    struct template_field_t* fld_online; //link to the online field of remote system
    struct template_field_t* fld_acl; //link to the common field with user's ACL
    struct template_field_t* fld_audit; //link to the common field with audit info (write audit if property exists)
    
    struct module_user_t* users; //authenticated users index
    
    struct module_system_t* systems; //remote systems registered
    struct index_t* systemidx; //indexed table of remote systems
    uint64_t systemcount; //count of remote systems

    struct auth_module_t* authlibs; //loaded authentication libraries
    
    //request queue links for the first and the last member of queue
    struct module_request_quee_t *firstrequest; 
    struct module_request_quee_t *lastrequest;
};

//Function tryes to load authentication library, and in case in all functions are present - add it to loaded libraryes
DLLLOCAL bool AddAuthModule(struct module_t* module, struct inifile_t* conf, const char *modulename) {
    struct auth_module_t *amodule = (struct auth_module_t*)calloc(1,sizeof(struct auth_module_t));
    amodule->handle = dlopen(modulename, RTLD_LAZY);
    if(amodule->handle) {
        amodule->Register=(registermodule_t)dlsym(amodule->handle, "register"); //constructor
        amodule->Authenticate=(authenticateuser_t)dlsym(amodule->handle, "authenticate"); 
        amodule->Authorize=(authorizeuser_t)dlsym(amodule->handle, "authorize"); 
        amodule->ChangePasswd=(changepassword_t)dlsym(amodule->handle, "passwd");
        if(amodule->Register&&amodule->Authenticate&&amodule->Authorize) {
            amodule->type=amodule->Register(conf, &amodule->name);
            if(amodule->type!=0) {
                amodule->next=module->authlibs;
                module->authlibs=amodule;
                return true;
            }
        }
        dlclose(amodule->handle);
    }
    free(amodule);
    return false;
}

//push request to the end of requests processing queue
DLLLOCAL bool PushRequest(struct module_t *module, struct hanter_peer_t *peer, uint8_t request) {
    if(module==NULL) return false;
    pthread_mutex_lock(&module->execmtx);
    struct module_request_quee_t* item=(struct module_request_quee_t*)calloc(1,sizeof(struct module_request_quee_t));
    item->peer=peer;
    item->request=request;
    if(module->lastrequest) {
        module->lastrequest->next=item;
        module->lastrequest=item;
    } else {
        module->firstrequest=item;
        module->lastrequest=item;
    }
    pthread_cond_signal(&module->execcond);
    pthread_mutex_unlock(&module->execmtx);
    return true;
}

//Get next request from the head of request processing queue
DLLLOCAL bool NextRequest(struct module_t *module, struct hanter_peer_t **peer, uint8_t *request) {
    if(module==NULL) return false;
    if(peer==NULL) return false;
    if(request==NULL) return false;
//    pthread_mutex_lock(&mesh->events.mtx);
    if(module->firstrequest) {
        struct module_request_quee_t *item=module->firstrequest;
        module->firstrequest=item->next;
        if(item->next==NULL) {
            module->lastrequest=NULL;
        }
        *peer=item->peer;
        *request=item->request;
    }
//    pthread_mutex_unlock(&mesh->events.mtx);
    return true;
}

//function searches for the authenticated user
struct module_user_t* FindUser(struct module_t *module, struct hanter_peer_t* peer) {
    if(module==NULL) return NULL;
    if(peer==NULL) return NULL;
    pthread_mutex_lock(&module->execmtx);
    struct module_user_t* res;
    for(res=module->users; res!=NULL; res=res->next) {
        if(peercmp(peer,res->peer)==0) break;
    }
    pthread_mutex_unlock(&module->execmtx);
    return res;
}

//Authentication form localhost must be always granted by module
//Authentication library
//uint8_t AuthenticateUser(char* username, const char* authdata, uint32_t datalen, char* answerdata, uint32_t *answerlen); //return username, auth state where bit 7 - authentication end, bit 6 - authentication success, bits 0-5 authentication sequence (max 64 steps), optional answer data may be returned
//bool AuthorizeUser(const char* username, const char* acldata, uint8_t access); //in acl data - pass to library (has separeted values in format (user/group/all:rwd;...))
//uint8_t RegisterModule(char* name); //return auth type code and link to STATIC module name
//uint8_t ChangePassword(const char* username, const char* authdata, uint32_t datalen, char* answerdata, uint32_t *answerlen); //return change password state where bit 7 - change password end, bit 6 - change password success, bits 0-5 change password sequence (max 64 steps), optional answer data may be returned

//Writes audit to the audit property
DLLLOCAL void WriteAudit(const struct automationmesh_t* mesh, const char* username, struct property_t* auditprop, bool res, uint8_t access) {
    struct value_t* audit=CreateValue();
    if(audit) {
        char *auditstr=(char*)calloc(1,strlen(username)+4); //audit any write if no ACL assigned
        if(auditstr) {
            auditstr[0]=res?'+':'-';
            auditstr[1]=(access==a_read)?'r':'w'; //read or write
            auditstr[2]=':';
            strcat(auditstr,username);
            SetValueAsString(audit,auditstr);
            SendPropertyValue(auditprop, audit);
            free(auditstr);
        }
        DestroyValue(audit);
    }
}

//Check user authorisation for parameter and write audit events
//Grant access if no property, host accessed from localhost, and if parameter has no ACL on read.
//Grant access iin case of no ACL and user authenticated by default
//Grant access if has no any authentication/authorisation library
//Deny remote read/delete access for audit and ACL property
//In all other cases - deny access
DLLLOCAL bool AuthUser(struct module_t* module, struct hanter_peer_t* peer, struct property_t* prop, uint8_t access) {
    if(prop==NULL) return true;
    if(module->authlibs==NULL) return true; //if no auth libs - authenticate all
    uint32_t address=GetPeerAddressN(peer); //get ip address of peer
    bool res=false;
    struct property_t *auditprop = GetChildPropertyByField(prop,module->fld_audit); //Get audit property
    if(address==module->localhost) { //if localhost
        res=true; 
        if(auditprop&&(access!=a_delete)) { //if local action, but delete
            WriteAudit(module->mesh, "system", auditprop, true, access);
        }
    } else { //if auth from localhost - grant it without additional check
        struct property_t *aclprop = GetChildPropertyByField(prop,module->fld_acl); //Get ACL property
        pthread_mutex_lock(&module->execmtx);
        struct module_user_t* user=FindUser(module, peer); //Find authenticated user
        if((aclprop==NULL)&&(access==a_read)) res=true; else //if no acl and read event - grant access
        if(user&&(user->authmodule)) { //if user authenticated with auth library
            clock_gettime(CLOCK_REALTIME,&user->lastcheck); //update user action checkpoint
            if(!((access!=a_read)&&(GetPropertyField(prop)==module->fld_acl)||(GetPropertyField(prop)==module->fld_audit))) { //deny remote modify/deletion of audit and ACL
                if(aclprop==NULL) //if no acl and user authenticated
                    res=true; 
                else 
                    res=user->authmodule->Authorize(user->username, GetValueAsString(GetPropertyValue(aclprop)), access);
                if(auditprop&&(access!=a_delete)) {
                    WriteAudit(module->mesh, user->username, auditprop, res, access);
                }
            }
        }
        pthread_mutex_unlock(&module->execmtx);
    }
    return res;
}

//send unicast messages to the peer, requested authentication modules
DLLLOCAL bool ListAuthModules(struct module_t* module, struct hanter_peer_t* peer, uint8_t fld) {
    struct automationmesh_t* mesh=module->mesh;
    struct auth_module_t* authlib;
    for(authlib=module->authlibs; authlib!=NULL; authlib=authlib->next) {
        if((fld==2)||(authlib->ChangePasswd)) { //auth method or change password present
            struct event_item_t* event=CreatePropertyEvent(a_write,GEN_SYSPROP(GetLocalSystemId(mesh), 0, vt_int8, fld, 0), 0, NULL, &authlib->type, sizeof(uint8_t), 0, 0);
            if(event) {
                send_unicast(module->server, event, peer);
                free(event);
            }
        }
    }
    return true;
}

//try to authenticate user with auth library
DLLLOCAL bool AuthenticateUser(struct module_t* module, struct hanter_peer_t* peer, uint8_t* authdata, uint32_t authdatalen, struct event_item_t** answerdata) {
    if(answerdata==NULL) return false;
    *answerdata=NULL;
    if(module==NULL) return false;
    if(peer==NULL) return false;
    if(authdata==NULL) return false;
    if(authdatalen<1) return false;
    bool res=false;
    if(module->authlibs) res=true; //if no auth modules - authorize all
    struct auth_module_t* authlib=NULL;
    if(!res) {
        for(authlib=module->authlibs; authlib!=NULL; authlib=authlib->next) {
            if(authlib->type==authdata[0]) break;
        }
        if(authlib) {
            char* username=NULL;
            char* ansdata=NULL;
            uint32_t anslen=0;
            uint8_t authres=authlib->Authenticate(&username, (char*)&authdata[1], authdatalen-1, &ansdata, &anslen);
            if(authres&192) { //if user authenticated and authentication finished
                struct module_user_t* user=(struct module_user_t*)calloc(sizeof(struct module_user_t),1);
                if(user) {
                    user->authmodule=authlib;
                    clock_gettime(CLOCK_REALTIME,&user->lastcheck);
                    user->peer=peer;
                    user->username=username;
                    username=NULL;
                    pthread_mutex_lock(&module->execmtx);
                    user->next=module->users;
                    module->users=user;
                    pthread_mutex_unlock(&module->execmtx);
                    res=true;
                }
            }
            if((authres&64)&(ansdata!=NULL)) { //if has answer data and auth success
                *answerdata=CreatePropertyEvent(a_write, GEN_SYSPROP(GetLocalSystemId(module->mesh),0,vt_rawdata,2,0), 0, NULL, ansdata, anslen, 0, 0);
                if(!(authres&128)) res=true; //if not auth end - success continue
            }
            //else continue or break auth
            if(username) free(username);
            if(ansdata) free(ansdata);
        }
    }
    return res;
}

DLLLOCAL bool ChangeUserPasswd(struct module_t* module, struct hanter_peer_t* peer, uint8_t* passwddata, uint32_t passwddatalen, struct event_item_t** answerdata) {
    if(answerdata==NULL) return false;
    *answerdata=NULL;
    if(module==NULL) return false;
    if(peer==NULL) return false;
    if(passwddata==NULL) return false;
    if(passwddatalen<1) return false;
    bool res=false;
    if(module->authlibs) res=true; //if no auth modules - authorize all
    struct auth_module_t* authlib=NULL;
    if(!res) {
        for(authlib=module->authlibs; authlib!=NULL; authlib=authlib->next) {
            if(authlib->type==passwddata[0]) break;
        }
        if(authlib&&(authlib->ChangePasswd)) { //if uthlib found and Change password function declared
            pthread_mutex_lock(&module->execmtx);
            struct module_user_t* user=FindUser(module, peer);
            if(user) {
                char* ansdata=NULL;
                uint32_t anslen=0;
                uint8_t passwdres=authlib->ChangePasswd(user->username, (char*)&passwddata[1], passwddatalen-1, &ansdata, &anslen);
                if((passwdres&64)&(ansdata!=NULL)) { //if has answer data and auth success
                    *answerdata=CreatePropertyEvent(a_write, GEN_SYSPROP(GetLocalSystemId(module->mesh),0,vt_rawdata,2,0), 0, NULL, ansdata, anslen, 0, 0);
                    res=true; //if not auth end - success continue
                }
                if(ansdata) free(ansdata);
            }
            pthread_mutex_unlock(&module->execmtx);
        }
    }
    return res;
}

DLLLOCAL uint64_t FixPropertyId(struct module_t* module, struct hanter_peer_t* peer, uint64_t propid) { //fix id as fast as possible - use indexed DB
    struct module_system_t* system=(struct module_system_t*)FindIndexLink(module->systemidx, module->systemcount, GET_SYSID(propid));
    if(system) {
        struct module_template_t* template=(struct module_template_t*)FindIndexLink(system->templateidx, system->templatecount, GET_TPLID(propid));
        if(template) {
            int64_t idx=FindIndex(template->fieldidx, template->fieldcount, GET_FLDNUM(propid));
            if(idx>=0) {
                return SET_FLDNUM(SET_TPLID(propid,template->tplid), (intptr_t)GetIndexLink(template->fieldidx, idx));
            }
        }
    }
    return 0;
}

DLLLOCAL void RequestTemplates(struct module_t* module, struct hanter_peer_t* peer, uint32_t sysid) {
    struct event_item_t* event = CreatePropertyEvent(a_read, SET_SYSID(GEN_PROP(0, vt_empty, 0, 0),sysid), 0, NULL, NULL, 0, 0, 0);
    if(event) {
        send_unicast(module->server, event, peer);
        free(event);
    }
}

DLLLOCAL void SetOnline(struct module_t* module, struct hanter_peer_t* peer, uint64_t sysid, bool online) {
    struct value_t *fonlinevalue=CreateValue();
    if(fonlinevalue) {
        SetValueAsNumber(fonlinevalue, online?1:0);
        struct property_t* sysprop=GetProperty(module->mesh, sysid);
        if(sysprop==NULL) {
            sysprop=AddProperty(NULL, module->fld_syslocal, NULL, sysid); //create system local
        }
        if(sysprop) { //set online
            struct property_t* onlineprop=GetChildPropertyByField(sysprop, module->fld_online);
            if(onlineprop) {
                if(GetValueAsNumber(GetPropertyValue(onlineprop))!=online?1:0) {
                    SendPropertyValue(onlineprop,fonlinevalue);
                    if(online) RequestTemplates(module, peer, sysid);
                }
            } else {
                AddProperty(sysprop, module->fld_online, fonlinevalue, 0);
                RequestTemplates(module, peer, sysid);
            }
        }
        DestroyValue(fonlinevalue);
    }
}

DLLLOCAL void SetAddress(struct module_t* module, uint64_t sysid, char* address) {
    if(address==NULL) return;
    struct value_t *faddressvalue=CreateValue();
    if(faddressvalue) {
        SetValueAsString(faddressvalue, address);
        struct property_t* sysprop=GetProperty(module->mesh, sysid);
        if(sysprop==NULL) {
            sysprop=AddProperty(NULL, module->fld_syslocal, NULL, sysid); //create system local
        }
        if(sysprop) { //set online
            struct property_t* onlineprop=GetChildPropertyByField(sysprop, module->fld_online);
            if(onlineprop) {
                SendPropertyValue(onlineprop,faddressvalue);
            } else {
                AddProperty(sysprop, module->fld_online, faddressvalue, 0);
            }
        }
        DestroyValue(faddressvalue);
    }
    free(address);
}

DLLLOCAL void RegisterSystem(struct module_t* module, struct hanter_peer_t* peer, uint32_t sysid) {
    struct module_system_t* system=(struct module_system_t*)FindIndexLink(module->systemidx, module->systemcount, sysid);
    uint64_t lsysid=SET_SYSID(GEN_PROP(GetTemplateId(GetFieldTemplate(module->fld_syslocal)),GetFieldType(module->fld_syslocal),GetFieldId(module->fld_syslocal),0),sysid);
    if(system==NULL) {
        system=(struct module_system_t*)calloc(sizeof(struct module_system_t),1);
        system->sysid=sysid;
        system->peer=dumppeer(peer);
        system->next=module->systems;
        module->systems=system;
        AddIndex(&module->systemidx,module->systemcount,sysid,system);
        module->systemcount++;
        SetOnline(module, peer, lsysid, 1);
        SetAddress(module, lsysid, GetPeerAddress(peer));
    } else {
        if(peercmp(system->peer,peer)!=0) {
            free(system->peer);
            system->peer=dumppeer(peer);
            SetAddress(module, lsysid, GetPeerAddress(peer));
        }
        SetOnline(module, peer, lsysid, 1);
    }
}

DLLLOCAL void RegisterTemplate(struct module_t* module, struct hanter_peer_t* peer, struct event_item_t* event) {
    struct module_system_t* system=NULL;
    for(system=module->systems; system!=NULL; system=system->next) {
       if(peercmp(system->peer,peer)==0) break;
    }
    if(system) {
        uint8_t id;
        char* name=NULL;
        enum global_flag_t global;
        char* tpl=NULL;
        char* fld=NULL;
        RestoreTemplateEvent(event,&id,&name,&global,&tpl,&fld);
        struct module_template_t* template=(struct module_template_t*)FindIndexLink(system->templateidx, system->templatecount, id);
        if(template==NULL) {
            template=(struct module_template_t*)calloc(sizeof(struct module_template_t*),1);
            template->next=system->templates;
            system->templates=template;
            AddIndex(&system->templateidx,system->templatecount,id,template);
            system->templatecount++;
        }
        if(template) {
            struct template_t* localtemplate=AddTemplate(module->mesh, name, 0);
            if(localtemplate) {
                template->tplid=GetTemplateId(localtemplate);
                struct template_t* assoctpl=AddTemplate(module->mesh, tpl, 0);
                AssocTemplate(localtemplate, global, assoctpl, GetTemplateField(assoctpl, fld)); //even if foreign template is unknown to us - append it correctly
            }
        }
        if(name) free(name);
        if(tpl) free(tpl);
        if(fld) free(fld);
    }
}

DLLLOCAL void RegisterTemplateField(struct module_t* module, struct hanter_peer_t* peer, struct event_item_t* event) {
    struct automationmesh_t* mesh=module->mesh;
    struct module_system_t* system=NULL;
    for(system=module->systems; system!=NULL; system=system->next) {
       if(peercmp(system->peer,peer)==0) break;
    }
    if(system) {
        uint8_t type;
        bool multiply;
        char* tpl=NULL;
        uint8_t tplid;
        char* fld=NULL;
        uint8_t fldid;
        RestoreTemplateFieldEvent(event,&fldid,&tpl,&fld,&type,&multiply);
        struct template_t* localtemplate=AddTemplate(mesh, tpl, 0); //search for local template
        if(localtemplate) {
            tplid=GetTemplateId(localtemplate);
            struct module_template_t* template;
            for(template=system->templates; template!=NULL; template=template->next) { //if template added
                if(template->tplid==tplid) {
                    struct template_field_t* localfield = AddTemplateField(localtemplate, type, fld, multiply);
                    if(localfield) {
                        int64_t idx=FindIndex(template->fieldidx, template->fieldcount, fldid);
                        if(idx<0) {
                            AddIndex(&template->fieldidx, template->fieldcount, fldid, NULL);
                            template->fieldcount++;
                            idx=FindIndex(template->fieldidx, template->fieldcount, fldid);
                        }
                        if(idx>=0) {
                            SetIndexLink(template->fieldidx, idx, (void*)(intptr_t)(GetFieldId(localfield)));
                        }
                    } else log(LOG_WARNING, "Foreign system field %s.&s mismatch\n", tpl, fld);
                    break;
                }
            }
        }
        if(tpl) free(tpl);
        if(fld) free(fld);
    }
}

DLLLOCAL bool hanter_event(struct hanter_server_t* server, struct hanter_peer_t* peer, struct event_item_t* event, void* data) {
    struct module_t* module=(struct module_t*)data;
    struct automationmesh_t* mesh=module->mesh;
    switch(GET_EVENT(event->etype)) {
        case e_localize: {
            if(GET_ACTION(event->etype)==a_read) { //if read localize string
                char language[6];
                char* name;
                if(!ispeermulticast(peer)&&RestoreLocalizeEvent(event, language, &name, NULL)) { //unicast only and can parse event
                    struct event_item_t *retevent=translate_event(mesh, language, name);
                    if(retevent) {
                        send_unicast(server, retevent, peer);
                        free(retevent);
                    }
                    if(name) free(name);
                }
            }
        }; break;
        case e_prop: {
            switch(GET_ACTION(event->etype)) {
                case a_read: {
                    if(!ispeermulticast(peer)) { //unicast only
                        uint64_t id=GetPropertyIdFromEvent(event);
                        if((GET_TPLID(id)==0)&&(GET_PROPNUM(id)==0)) { //if service read
                           switch(GET_FLDNUM(id)) {
                               case 0: //read all templates
                               case 1: //read all parameters
                               case 2:  //read all authentication methods
                               case 3: { //read all password change methods
                                   PushRequest(module,dumppeer(peer),GET_FLDNUM(id));
                               }; break;
                               default: { //any other command
                                    send_answer(server, event, err_server, peer); //not supported now
                               }; break;
}
                        } else {
                            struct property_t* prop=GetProperty(mesh,id);
                            if(AuthUser(module,peer,prop,a_read)) {
                                struct event_item_t *retevent=GetPropertyAsEvent(prop);
                                if(retevent) {
                                    send_answer(server, retevent, err_ok, peer);
                                    free(retevent);
                                } else send_answer(server, event, err_nodata, peer);
                            } else send_answer(server, event, err_noauth, peer);
                        }
                    }
                } break;
                case a_write: {
                    struct value_t* fvalue;
                    struct timespec ts;
                    fvalue=CreateValue();
                    if(fvalue) {
                        if(SetValueFromEvent(fvalue, event)) {
                            GetPropertyDateFromEvent(event, &ts);
                            uint64_t id=GetPropertyIdFromEvent(event);
                            if(ispeermulticast(peer)) { //on multicast
                                if(GET_SYSID(id)!=GetLocalSystemId(mesh)) { //foreign systems only
                                    RegisterSystem(module, peer, GET_SYSID(id));
                                    id=FixPropertyId(module, peer, id);
                                    //calc remote system id for local system
                                    if(id>0) {
                                        if(SendPropertyValueEx(GetProperty(mesh,id), fvalue, &ts)) {
                                            send_answer(server, event, err_ok, peer);
                                        } else { //try create value with selected date
                                            struct template_t *tpl=GetTemplateById(mesh, GET_TPLID(id));
                                            if(tpl) {
                                                if(AddPropertyEx(GetProperty(mesh, GetParentPropertyFromEvent(event)), GetTemplateFieldById(tpl, GET_TYPE(id), GET_FLDNUM(id)), fvalue, &ts, id)) {
                                                    send_answer(server, event, err_ok, peer); 
                                                } else {
                                                    send_answer(server, event, err_nodata, peer); //can't find parent
                                                }
                                            } else send_answer(server, event, err_notpl, peer); //can't find parent
                                        }
                                    }
                                }
                            } else { //on unicast
                                if((GET_TPLID(id)==0)&&(GET_PROPNUM(id)==0)) { //if service write
                                    //generic commands for system object (tpl=0,propnum=0):
                                    //field 0 - read all templates
                                    //field 1 - read all data
                                    //field 2 - authenticate (auth request)
                                    //field 3 - set passwd
                                    //field 4 - reset controller
                                    //field 5 - resync time
                                    switch(GET_FLDNUM(id)) {
                                        case 2: { //auth request
                                            struct value_t* authvalue=CreateValue();
                                            if(authvalue) {
                                                uint32_t authdatalen;
                                                uint8_t* authdata=GetValueAsBlob(authvalue, &authdatalen);
                                                if(authdata) {
                                                    struct event_item_t* answerdata=NULL;
                                                    if(AuthenticateUser(module, peer, authdata, authdatalen, &answerdata)) {
                                                        if(answerdata) send_answer(server, answerdata, err_ok, peer);
                                                        else send_answer(server, event, err_ok, peer);
                                                    } else send_answer(server, event, err_noauth, peer); //auth failed
                                                    if(answerdata) free(answerdata);
                                                    free(authdata);
                                                } else send_answer(server, event, err_nodata, peer); //no data transmitted
                                                DestroyValue(authvalue);
                                            } else send_answer(server, event, err_server, peer); //server error
                                        }; break;
                                        case 3: { //change password
                                            if(FindUser(module, peer)) {
                                                struct value_t* passwdvalue=CreateValue();
                                                if(passwdvalue) {
                                                    uint32_t passwddatalen;
                                                    uint8_t* passwddata=GetValueAsBlob(passwdvalue, &passwddatalen);
                                                    if(passwddata) {
                                                        struct event_item_t* answerdata=NULL;
                                                        if(ChangeUserPasswd(module, peer, passwddata, passwddatalen, &answerdata)) {
                                                            if(answerdata) send_answer(server, answerdata, err_ok, peer);
                                                            else send_answer(server, event, err_ok, peer);
                                                        } else send_answer(server, event, err_system, peer); //change password failed on this system
                                                        if(answerdata) free(answerdata);
                                                        free(passwddata);
                                                    } else send_answer(server, event, err_nodata, peer); //no data transmitted
                                                    DestroyValue(passwdvalue);
                                                } else send_answer(server, event, err_server, peer); //server error
                                            } else send_answer(server, event, err_noauth, peer); //user not authorised
                                        }; break;
                                        default: { //any other command
                                            send_answer(server, event, err_server, peer); //not supported now
                                        }; break;
                                   }
                                } else {
                                    struct property_t* prop=GetProperty(mesh,id);
                                    if(AuthUser(module,peer,prop,a_write)) {
                                        if(GET_SYSID(id)==GetLocalSystemId(mesh)) {
                                            if(prop&&SendPropertyValueEx(prop, fvalue, &ts)) {
                                                send_answer(server, event, err_ok, peer);
                                            } else { //try create value with selected date
                                                struct template_t *tpl=GetTemplateById(mesh, GET_TPLID(id));
                                                if(tpl) {
                                                    if(AddPropertyEx(GetProperty(mesh, GetParentPropertyFromEvent(event)), GetTemplateFieldById(tpl, GET_TYPE(id), GET_FLDNUM(id)), fvalue, &ts, 0)) {
                                                        send_answer(server, event, err_ok, peer); 
                                                    } else {
                                                        send_answer(server, event, err_nodata, peer); //can't find parent
                                                    }
                                                } else send_answer(server, event, err_notpl, peer); //can't find template
                                            }
                                        } else send_answer(server, event, err_system, peer);
                                    } else send_answer(server, event, err_noauth, peer);
                                }
                            }
                        }
                        DestroyValue(fvalue);
                    }
                } break;
                case a_delete: {
                    if(!ispeermulticast(peer)) { //unicast only
                        struct property_t* prop=GetProperty(mesh,GetPropertyIdFromEvent(event));
                        if(AuthUser(module,peer,prop,a_delete)) {
                            if(DeleteProperty(prop)) {
                                send_answer(server, event, err_ok, peer);
                            } else send_answer(server, event, err_nodata, peer);
                        } else send_answer(server, event, err_noauth, peer);
                    }
                } break;
            }
        }; break;
        case e_template: {
            if(GET_ACTION(event->etype)==a_write) {
                RegisterTemplate(module, peer, event);
            }
        }; break;
        case e_templatefield: {
            if(GET_ACTION(event->etype)==a_write) {
                RegisterTemplateField(module, peer, event);
            }
        }; break;
    }
    return true;
}

DLLLOCAL char* trim(char* str) {
    int i=0;
    char* res=str;
    while((str[i]==' ')||(str[i]=='\t')) { i++; res=&str[i]; }
    i=strlen(str);
    while((&str[i]>res)&&((str[i]==' ')||(str[i]=='\t'))) { str[i]=0; i--; };
    return res;
}

DLLLOCAL int authlibcheck(const struct dirent* entry) {
    if(entry->d_type==DT_REG) {
        char* suffix;
        if(suffix=strstr(entry->d_name, CONF_MOD_SUFFIX)) {
            if(strlen(suffix)==strlen(CONF_MOD_SUFFIX)) {
                return 1;
            }
        }
    }
    return 0;
}

DLLLOCAL char* changeext(const char* filename, const char* ext) {
    static char res[MAXNAMLEN];
    char *pExt = strrchr(filename, '.');
    if(pExt)
        strncpy(res, filename, (pExt-filename));
    else
        strcpy(res, filename);
    strcat(res,ext);
    return res;
}

EXTERN DLLEXPORT void* haoss_create(struct automationmesh_t *mesh, struct config_t* config) {
    struct module_t* module=(struct module_t*)calloc(sizeof(struct module_t),1);
    if(module==NULL) return NULL;
    module->conf=config;
    module->mesh=mesh;
    module->loglevel=getloglev(mesh);
    module->terminating=false;
    module->localhost=GetLocalAddress();
    pthread_mutex_init(&module->execmtx, NULL);
    pthread_cond_init(&module->execcond, NULL);
    //init interfaces
    char* interfacelist = getconfigvalue(config,"interfaces","all"); //list of interfaces or all
    sscanf(getconfigvalue(config,"authtimeout","30"),"%"PRIu64,&module->authtimeout); //timeout in seconds
    char** interfaces=NULL;
    int i,r=0;
    if(interfacelist!=NULL) {
        int len = strlen(interfacelist);
        char* iface=interfacelist;
        for(i=0;i<len;i++) if(interfacelist[i]==',') r++;
        interfaces=(char**) malloc(r+1);
        r=0;
        for(i=0;i<len;i++) if(interfacelist[i]==',') {
            interfacelist[i]=0;
            interfaces[r]=trim(iface);
            iface=&interfacelist[i+1];
            r++;
        }
        interfaces[r]=trim(iface);
    }
    //load modules
    struct dirent **namelist;
    uint64_t namelistcount=0;

    uint32_t moddirlen=strlen(CONF_MODS)+strlen(CONF_AUTH)+strlen(PATH_DELIM);
    char* confmods = (char*)calloc(1,moddirlen+1);
    strcpy(confmods, CONF_MODS);
    strcat(confmods, PATH_DELIM);
    strcat(confmods, CONF_AUTH);
    char* moddir=getconfigvalue(config,"authlibs",confmods);
    //search modules in /usr/lib/haoss/auth by default ($PREFIX/lib/haoss/auth) or in authlibs config path
    //read config from /etc/haoss/auth/<modulename>.conf
    namelistcount=scandir(moddir, &namelist, authlibcheck, alphasort);
    if((namelistcount>0)&&namelist) {
        uint64_t i;
        for(i=0; i<namelistcount; i++) {
            uint32_t modulenamelen=strlen(moddir)+strlen(PATH_DELIM)+strlen(namelist[i]->d_name);
            char* modulename = (char*)calloc(1,modulenamelen+1);
            strcpy(modulename, moddir);
            strcat(modulename, PATH_DELIM);
            strcat(modulename,namelist[i]->d_name);
            uint32_t conffilelen=strlen(CONF_DIR)+strlen(CONF_AUTH)+strlen(changeext(namelist[i]->d_name,".conf"))+strlen(PATH_DELIM)*2;
            char* conffile = (char*)calloc(1,conffilelen+1);
            strcpy(conffile,CONF_DIR);
            strcat(conffile,PATH_DELIM);
            strcpy(conffile,CONF_AUTH);
            strcat(conffile,PATH_DELIM);
            strcat(conffile,changeext(namelist[i]->d_name,".conf"));
            struct inifile_t *conf=inifile_open(conffile);
            AddAuthModule(module, conf, modulename);
            if(conf) inifile_close(conf);
            free(modulename);
            free(conffile);
        }        
        free(namelist);
    }
    free(moddir);
    
    //start server
    log(LOG_DEBUG, "HANTER module create\n");
    module->server=startserver(&hanter_event, (const char**)interfaces, mesh);
    if(interfaces) free(interfaces);
    if(module->server==NULL) {
        log(LOG_ERR, "Failed to start HANTER module at %s interfaces\n", interfacelist);
        free(module);
        return NULL;
    }
    return module;
}

EXTERN DLLEXPORT bool haoss_register(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    struct template_t *sys=NULL;
    sys=AddTemplate(mesh,(char*)"system",1);
    if(sys==NULL) return false;
    if((module->fld_syslocal=AddTemplateField(sys, vt_empty, "local", false))==NULL) return false;
    sys=AddTemplate(mesh,(char*)"syslocal",1);
    if(sys==NULL) return false;
    if((module->fld_address=AddTemplateField(sys, vt_string, "address", false))==NULL) return false;
    if((module->fld_online=AddTemplateField(sys, vt_boolean, "online", false))==NULL) return false;
    struct template_t *tpl=AddTemplate(mesh,(char*)"genericpropprop",0); //all properties
    if(tpl==NULL) return false;
    if((module->fld_acl=AddTemplateField(tpl, vt_string, (char*)"acl", 0))==NULL) return false;
    if((module->fld_audit=AddTemplateField(tpl, vt_string, (char*)"audit", 0))==NULL) return false;
    log(LOG_DEBUG, "HANTER module register\n");
    return true;
}

EXTERN DLLEXPORT bool haoss_event(struct module_t* module, struct event_item_t* event) {
    struct automationmesh_t *mesh=module->mesh;
    bool res=true;
    if(GET_EVENT(event->etype)==e_prop) {
        if(GET_SYSID(GetPropertyIdFromEvent(event))==GetLocalSystemId(mesh))
            res=send_multicast(module->server, event);
    } else res=send_multicast(module->server, event);
    log(res?LOG_DEBUG:LOG_ERR, "HANTER module %s send multicast event\n",res?"successfully":"failed to");
    return true;
}

EXTERN DLLEXPORT bool haoss_execute(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    struct timespec ts;
    struct hanter_peer_t* peer;
    uint8_t request;
    log(LOG_DEBUG, "Core module execute\n");
    pthread_mutex_lock(&module->execmtx);
    while(true) {
        while(NextRequest(module, &peer, &request)) {
            if(peer) {
                switch(request) {
                    case 0: { //templates
                        uint8_t count,i;
                        uint32_t fcount,j;
                        struct template_t** templates=GetTemplates(mesh, &count);
                        if(templates) {
                            for(i=0; i<count; i++) {
                                struct event_item_t* event=GetTemplateAsEvent(templates[i]);
                                if(event) {
                                    send_unicast(module->server, event, peer);
                                    free(event);
                                }
                                struct template_field_t** fields=GetTemplateFields(templates[i],&fcount);
                                if(fields) {
                                    for(j=0; j<fcount; j++) {
                                        event=GetTemplateFieldAsEvent(fields[j]);
                                        if(event) {
                                            send_unicast(module->server, event, peer);
                                            free(event);
                                        }
                                    }
                                    free(fields);
                                }
                            }
                            free(templates);
                        }
                    } break;
                    case 1: { //properties
                        ProtectFromAccedentalDeletion(mesh);
                        uint64_t count,i;
                        struct property_t** properties=GetProperties(mesh, &count);
                        if(properties) {
                            for(i=0; i<count; i++) {
                                if(AuthUser(module, peer, properties[i], a_read)) {
                                    struct event_item_t* event=GetPropertyAsEvent(properties[i]);
                                    if(event) {
                                        send_unicast(module->server, event, peer);
                                        free(event);
                                    }
                                }
                            }
                            free(properties);
                        }
                        UnprotectFromAccedentalDeletion(mesh);
                    } break;
                    case 2:  //auth modules
                    case 3: { //change passwd modules
                        ListAuthModules(module, peer, request);
                    } break;
                }
                free(peer);
            }
        }
        clock_gettime(CLOCK_REALTIME, &ts);
        struct module_user_t *lastuser=NULL,*user;
        for(user=module->users; user!=NULL; ) {
            if(diff_nsec(&user->lastcheck, &ts)>=(1000000000L*module->authtimeout)) {
                lastuser->next=user->next;
                free(user->peer);
                free(user->username);
                user=lastuser->next;
            } else {
                lastuser=user;
                user=user->next;
            }
        }
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec+=1;
        pthread_cond_timedwait(&module->execcond, &module->execmtx, &ts);
        if(module->terminating) break;
    }
    pthread_mutex_unlock(&module->execmtx);
    return true;
}

//Cleanup memory
EXTERN DLLEXPORT bool haoss_destroy(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    module->terminating=true;
    log(LOG_DEBUG, "HANTER module destroy\n");
    pthread_mutex_lock(&module->execmtx);
    pthread_cond_signal(&module->execcond);
    pthread_mutex_unlock(&module->execmtx);
    stopserver(module->server);
    struct auth_module_t *authlib, *nextlib;
    for(authlib=module->authlibs; authlib!=NULL; authlib=nextlib) {
        nextlib=authlib->next;
        dlclose(authlib->handle);
        free(authlib);
    }
    struct module_request_quee_t *request, *nextrequest;
    for(request=module->firstrequest; request!=NULL; request=nextrequest) {
        nextrequest=request->next;
        free(request->peer);
        free(request);
    }
    free(module->systemidx);
    struct module_user_t *user, *nextuser;
    for(user=module->users; user!=NULL; user=nextuser) {
        nextuser=user->next;
        free(user->peer);
        free(user->username);
        free(user);
    };
    struct module_system_t *system, *nextsystem;
    for(system=module->systems; system!=NULL; system=nextsystem) {
        nextsystem=system->next;
        free(system->templateidx);
        free(system->peer);
        struct module_template_t *template, *nexttemplate;
        for(template=system->templates; template!=NULL; template=nexttemplate) {
            nexttemplate=template->next;
            free(template->fieldidx);
            free(template);
        }
        free(system);
    }
    free(module);
    return true;
}
