/*
 * File:   main.cpp
 * Author: Vanya Batalin
 *
 * Created on 23 June 2012 y., 13:39
 */

#define _GNU_SOURCE

#include <features.h>
#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>
#include <dlfcn.h>
#include <signal.h>
#include <syslog.h>
#include <execinfo.h>
#include <dlfcn.h>
#include <locale.h>
#include <libintl.h>
#include <sys/wait.h>
#include <errno.h>

#include <haoss/haossapi.h>
#include <haoss_mesh.h>
#include <haoss/events.h>
#include "common.h"
#include <haoss/logger.h>
#include "inifiles.h"

#define mainloglevel mesh->loglev

struct automationmesh_t *mesh=NULL;

//core
bool logsyslog=false;

//    int64_t FindIndexS(struct stringindex_t* index, uint64_t count, char* search);
//    int64_t FindIndex(struct index_t* index, uint64_t count, int64_t search);
//    void *FindIndexLinkS(struct stringindex_t* index, uint64_t count, char* search);
//    void *FindIndexLink(struct index_t* index, uint64_t count, int64_t search);
//    void AddIndexS(struct stringindex_t** index, uint64_t count, char* name, void* link);
//    void AddIndex(struct index_t** index, uint64_t count, int64_t id, void* link);

 extern bool PushEvent(struct automationmesh_t *mesh, struct event_item_t *event);
 extern struct event_item_t *PopEvent(struct automationmesh_t *mesh);

//Additional internal mesh operations

typedef void* (*libhaoss_init_t)(struct automationmesh_t *mesh, struct config_t* config);
typedef bool (*libhaoss_action_t)(void* module);
typedef bool (*libhaoss_event_t)(void* module, struct event_item_t* event);
typedef struct event_item_t** (*libhaoss_history_t)(void* module, struct property_t* sproperty, struct timespec *firstdate, struct timespec *lastdate, uint64_t *count);

struct module_t {
    void* handle;
    char* name;
    struct config_t* config;
    void* link;
    pthread_t workthid;
    libhaoss_init_t init;
    libhaoss_action_t reg;
    libhaoss_action_t load;
    libhaoss_action_t work;
    libhaoss_event_t event;
    libhaoss_history_t history;
    libhaoss_action_t destroy;
};

//Main kernel

bool app_terminated;
pthread_mutex_t flags_mtx;
struct module_t **modules=NULL;
uint32_t modulecount=0;

//Function tryes to get history data from all published module history functions
struct event_item_t** get_history(struct property_t* sproperty, struct timespec *firstdate, struct timespec *lastdate, uint64_t *count) {
    if(count==NULL) return NULL;
    *count=0;
    struct event_item_t **res=NULL;
    uint32_t i;
    for(i=0; i<modulecount; i++) {
        if(modules[i]->history) {
            if(modules[i]->link) {
                uint64_t tmpcount=0;
                struct event_item_t** tmpevents=modules[i]->history(modules[i]->link, sproperty, firstdate, lastdate, &tmpcount);
                if(tmpevents) {
                    struct event_item_t** lastevents=res;
                    res=(struct event_item_t**)malloc(sizeof(struct event_item_t*)*(*count+tmpcount));
                    if(lastevents) {
                        memcpy(res,lastevents,sizeof(struct event_item_t*)*(*count));
                        free(lastevents);
                    }
                    memcpy(&res[*count],tmpevents,sizeof(struct event_item_t*)*tmpcount);
                    (*count)+=tmpcount;
                    free(tmpevents);
                }
            }
        }
    }
    return res;
}

//Function tries to translate key text
char* cbtranslate(const char* lang, const char* name) {
    if(name==NULL) return NULL;
    if(lang==NULL) return strdup(name);
    char *adomain;
    const char* akey;
    const char* pos;
    setlocale(LC_MESSAGES,lang);
    if(strstr("t_",name)==name) { //type
        adomain=strdup("haoss");
        akey=&name[2];
    } else if(pos=strchr(name,'_')) { //template field
        uint32_t len=strlen("haoss")+(intptr_t)(pos-name)+1;
        adomain=(char*)calloc(1,len);
        strcpy(adomain,"haoss");
        strncat(adomain,name,(pos-name));
        akey=&pos[1];
    } else { //template name
        uint32_t len=strlen("haoss")+strlen(name)+1;
        adomain=(char*)calloc(1,len);
        strcpy(adomain,"haoss");
        strcat(adomain,name);
        akey="template name";
    }
    char* res=dgettext(adomain, akey);
    free(adomain);
    return res;
}

//default naming system are namespace like:
//system.local.datetime (syslocal.datetime)
//system.local.name (genericpropprop.name)
//system.group.name (genericpropprop.name)
bool init_templates() {
//Init basic templates
    struct template_t *tpl=NULL,*sys=NULL;
    struct template_field_t *groupfield=NULL;
    sys=AddTemplate(mesh,(char*)"system",1); //system object info
    if(sys==NULL) return false;
    if((groupfield=AddTemplateField(sys, vt_empty, (char*)"local", false))==NULL) return false; //only one system local
    if(AddProperty(NULL, groupfield, NULL, 0)==NULL) return false; //create system.local namespace

    tpl=AddTemplate(mesh,(char*)"sysprop",2); //group object (logical)
    if(tpl==NULL) return false;
    if(!AssocTemplate(tpl,gf_none,sys,groupfield)) return false; //Apply for system.local
    if((groupfield=AddTemplateField(tpl, vt_datetime, (char*)"datetime", false))==NULL) return false; //
    if((groupfield=AddTemplateField(tpl, vt_string, (char*)"address", false))==NULL) return false; //
    if((groupfield=AddTemplateField(tpl, vt_int32, (char*)"id", false))==NULL) return false; //
    if((groupfield=AddTemplateField(tpl, vt_boolean, (char*)"online", false))==NULL) return false; //

    tpl=AddTemplate(mesh,(char*)"common",0); //for all properties
    if(tpl==NULL) return false;
    if(AddTemplateField(tpl, vt_string, (char*)"name", false)==NULL) return false; //alternative name
    if(!AssocTemplate(tpl,gf_children,NULL,NULL)) return false; //Apply for all properties

    sys=AddTemplate(mesh,(char*)"algorithms",0); //group object (logical)
    if(sys==NULL) return false;
    if((groupfield=AddTemplateField(sys, vt_empty, (char*)"algorithms", false))==NULL) return false; //group has double date and string custom named parameters

    tpl=AddTemplate(mesh,(char*)"algorithm",0); //group object (logical)
    if(tpl==NULL) return false;
    if(!AssocTemplate(tpl,gf_none,sys,groupfield)) return false; //Apply for algorithms.algorithms (sub properties)
    sys=tpl;

    tpl=AddTemplate(mesh,(char*)"algcommon",0); //group object (logical)
    if(tpl==NULL) return false;
    if((groupfield=AddTemplateField(tpl, vt_boolean, (char*)"active", false))==NULL) return false; //
    if(!AssocTemplate(tpl,gf_child,sys,NULL)) return false; //Apply for all child algorithms (sub properties of each registered algorithm)

    sys=AddTemplate(mesh,(char*)"systembus",0); //group object (logical)
    if(sys==NULL) return false;
    if((groupfield=AddTemplateField(sys, vt_empty, (char*)"bus", false))==NULL) return false; //group has double date and string custom named parameters

    tpl=AddTemplate(mesh,(char*)"bus",0); //group object (logical)
    if(tpl==NULL) return false;
    if(!AssocTemplate(tpl,gf_none,sys,groupfield)) return false; //Apply for systembus.bus (sub properties)

    sys=AddTemplate(mesh,(char*)"systemdevices",0); //group object (logical)
    if(sys==NULL) return false;
    if((groupfield=AddTemplateField(sys, vt_empty, (char*)"devices", false))==NULL) return false; //group has double date and string custom named parameters

    tpl=AddTemplate(mesh,(char*)"device",0); //group object (logical)
    if(tpl==NULL) return false;
    if(!AssocTemplate(tpl,gf_none,sys,groupfield)) return false; //Apply for systembus.bus (sub properties)
    return true;
}

void TermSig(int signo) {
    pthread_mutex_unlock(&flags_mtx);
    app_terminated=true;
    pthread_mutex_unlock(&flags_mtx);
    if(mesh) {
        pthread_mutex_lock(&mesh->events.mtx);
        pthread_cond_signal(&mesh->events.cond);
        pthread_mutex_unlock(&mesh->events.mtx);
        if(signo==SIGINT) {
            log(LOG_DEBUG, "Interrupt signal received\n");
        } else
        if(signo==SIGTERM) {
            log(LOG_DEBUG, "Terminate signal received\n");
        }
    }
}

struct config_t* createconfigfromsection(struct inifile_t* conf) {
    struct config_t* res=(struct config_t*)calloc(1,sizeof(struct config_t));
    if(conf) {
        char** keys=inifile_getsectionkeys(conf);
        if(keys) {
            uint32_t i=0;
            while(keys[i]!=NULL) {
                i++;
            }
            if(i>0) {
                res->count=i;
                res->items=(struct config_item_t*)malloc(sizeof(struct config_item_t)*i);
                i=0;
                while(keys[i]!=NULL) {
                    res->items[i].key=strdup(keys[i]);
                    res->items[i].value=strdup(inifile_getkeyvalue(conf,keys[i],""));
                    i++;
                }
            }
            free(keys);
        }
    }
    return res;
}

void freeconfig(struct config_t* config) {
    uint32_t i;
    for(i=0;i<config->count;i++) {
        if(config->items[i].key) free(config->items[i].key);
        if(config->items[i].value) free(config->items[i].value);
    }
    free(config);
}

bool add_module(struct inifile_t* conf, const char *module) {
    struct module_t *amodule = (struct module_t*)calloc(1,sizeof(struct module_t));
    amodule->handle = dlopen(module, RTLD_LAZY);
    if(amodule->handle) {
        amodule->init=(libhaoss_init_t)dlsym(amodule->handle, "haoss_create"); //constructor
        amodule->reg=(libhaoss_action_t)dlsym(amodule->handle, "haoss_register"); //2
        amodule->load=(libhaoss_action_t)dlsym(amodule->handle, "haoss_load"); //3
        amodule->work=(libhaoss_action_t)dlsym(amodule->handle, "haoss_execute"); //4
        amodule->event=(libhaoss_event_t)dlsym(amodule->handle, "haoss_event"); //event oriented
        amodule->history=(libhaoss_history_t)dlsym(amodule->handle, "haoss_history"); //history request
        amodule->destroy=(libhaoss_action_t)dlsym(amodule->handle, "haoss_destroy");//destructor
        if(amodule->init&&amodule->destroy) {
            amodule->config=createconfigfromsection(conf);
            amodule->name=strdup(inifile_getkeyvalue(conf,"file",""));
            struct module_t **oldmods=modules;
            modules=(struct module_t**)malloc((modulecount+1)*sizeof(struct module_t*));
            if(oldmods) {
                memcpy(modules,oldmods,modulecount*sizeof(struct module_t*));
                free(oldmods);
            }
            modules[modulecount++]=amodule;
            return true;
        }
        dlclose(amodule->handle);
    }
    free(amodule);
    return false;
}

bool load_config() {
    bool res=false;
    mesh->system_id=rand();
    uint32_t conffilelen=strlen(CONF_DIR)+strlen(CONF_FILE)+strlen(PATH_DELIM);
    char* conffile = (char*)calloc(1,conffilelen+1);
    strcpy(conffile,CONF_DIR);
    strcat(conffile,PATH_DELIM);
    strcat(conffile,CONF_FILE);
    struct inifile_t *conf=inifile_open(conffile);
    if(conf) {
        log(LOG_DEBUG, "Open config file %s\n", conffile);
        free(conffile);
        inifile_opensection(conf, "main");
        char* keyval=inifile_getkeyvalue(conf, "loglev", "7");
        mesh->loglev = (strtoul(keyval, NULL, 10)-1)%7+1; //loglevel are divide by 7
        keyval=inifile_getkeyvalue(conf, "syslog", "0");
        logsyslog=(strtoul(keyval, NULL, 10)==1);
        char* buf=(char*)calloc(1,64);
        sprintf(buf,"%d",mesh->system_id);
        keyval=inifile_getkeyvalue(conf, "sysid", buf);
        mesh->system_id=strtol(keyval, NULL, 10);
        free(buf);
        char** sections = inifile_getsections(conf);
        if(sections) {
            uint32_t i=0;
            while(sections[i]!=NULL) {
                if(strcasecmp(sections[i],"main")!=0) {
                    inifile_opensection(conf,sections[i]);
                    keyval=inifile_getkeyvalue(conf,"file",NULL);
                    if(keyval) {
                        conffilelen=strlen(CONF_MODS)+strlen(PATH_DELIM)+strlen(CONF_MOD_PREFIX)+strlen(keyval)+strlen(CONF_MOD_SUFFIX);
                        conffile = (char*)calloc(1,conffilelen+1);
                        strcpy(conffile,CONF_MODS);
                        strcat(conffile,PATH_DELIM);
                        strcat(conffile,CONF_MOD_PREFIX);
                        strcat(conffile,keyval);
                        strcat(conffile,CONF_MOD_SUFFIX);
                        if(add_module(conf,conffile)) {
                            log(LOG_INFO, "Load module %s:mod_%s success\n", sections[i], keyval);
                        } else {
                            log(LOG_WARNING, "Load module %s:mod_%s failed\n", sections[i], keyval);
                        }
                        free(conffile);
                    }
                }
                i++;
            }
            free(sections);
        }
        inifile_close(conf);
        res=true;
    } else {
        log(LOG_ERR, "Can't open config file %s\n", conffile);
        free(conffile);
    }
    return res;
}

void load_modules() {
    uint32_t i;
    for(i=0; i<modulecount; i++) {
        if((modules[i]->link)&&(modules[i]->load)) modules[i]->load(modules[i]->link);
    }
}

void register_modules() {
    uint32_t i;
    for(i=0; i<modulecount; i++) {
        if((modules[i]->link)&&(modules[i]->reg)) modules[i]->reg(modules[i]->link);
    }
}

bool event_modules(struct event_item_t* event) {
    uint32_t i;
    bool result=true;
    for(i=0; i<modulecount; i++) {
        if((modules[i]->link)&&(modules[i]->event)) {
            ProtectFromAccedentalDeletion(mesh);
            result=modules[i]->event(modules[i]->link, event);
            UnprotectFromAccedentalDeletion(mesh);
        }
        if(!result) break;
    }
    return result;
}

void* module_work_thread(void* param) {
    struct module_t* module=(struct module_t*)param;
    pthread_mutex_lock(&flags_mtx);
    while(!app_terminated) {
        pthread_mutex_unlock(&flags_mtx);
        if((module->link)&&(module->work)) module->work(module->link);
        pthread_mutex_lock(&flags_mtx);
    };
    pthread_mutex_unlock(&flags_mtx);
    return NULL;
}

void run_modules() {
    uint32_t i;
    for(i=0; i<modulecount; i++) {
        pthread_create(&modules[i]->workthid,NULL,module_work_thread,modules[i]);
    }
}

void init_modules() {
    uint32_t i;
    for(i=0; i<modulecount; i++) {
        if((modules[i]->link=modules[i]->init(mesh, modules[i]->config))==NULL)
            log(LOG_DEBUG, "Failed to init module %s\n", getconfigvalue(modules[i]->config,"file",""));

    }
}

void free_modules() {
    void* rparam=NULL;
    uint32_t i;
    for(i=0; i<modulecount; i++) {
        if(modules[i]->link) modules[i]->destroy(modules[i]->link);
        dlclose(modules[i]->handle);
        pthread_join(modules[i]->workthid,&rparam);
        modules[i]->link=NULL;
        free(modules[i]->name);
    }
}

void intlogger(int pri, const char* format, va_list  args) {
   if(logsyslog) {
        vsyslog(pri, format, args);
   } else {
        fprintf(stderr, "%s: ", logstr(pri));
        vfprintf(stderr, format, args);
   }
}

void forked() {
    setlocale(LC_ALL,"en_US.UTF-8");

    sigset(SIGPIPE,SIG_IGN); //we ignore PIPE terminations for future disconnect handling

    //init data mesh
    mesh=(struct automationmesh_t*)calloc(1,sizeof(struct automationmesh_t));
    pthread_mutexattr_t meshattr;
    pthread_mutexattr_init(&meshattr);
    pthread_mutexattr_settype(&meshattr,PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&mesh->mtx,&meshattr);
    pthread_rwlock_init(&mesh->dellock,NULL);
    pthread_mutex_init(&mesh->events.mtx,NULL);
    pthread_cond_init(&mesh->events.cond,NULL);
    mesh->history_callback=get_history;
    mesh->translate_callback=cbtranslate;
    mesh->logger=intlogger;
    mesh->loglev=LOG_DEBUG;
    bool canprocess=true;
    if(canprocess) {
        canprocess=load_config();
    }
    if(canprocess) {
        canprocess=init_templates();
    }
    log(canprocess?LOG_DEBUG:LOG_CRIT, "Init %s\n",canprocess?"success":"fail");
    if(canprocess) {
        struct event_item_t* event;
        log(LOG_DEBUG, "Kernel loading with system id %llu\n", GEN_SYSPROP(mesh->system_id,0,0,0,0));
        init_modules();
        register_modules();
        load_modules();
        run_modules();
        pthread_mutex_lock(&mesh->events.mtx);
        pthread_mutex_lock(&flags_mtx);
        while(!app_terminated) {
            while(event=PopEvent(mesh)) {
                if(event_modules(event)) { //if event not dropped
                    if(GET_EVENT(event->etype)==e_prop) {
                        if((GET_ACTION(event->etype)==a_write)&&(GET_TYPE(GetPropertyIdFromEvent(event))!=vt_empty)) {
                            struct value_t *fvalue = CreateValue();
                            if(fvalue) { //save value
                                if(SetValueFromEvent(fvalue,event)) {
                                    struct timespec ts;
                                    GetPropertyDateFromEvent(event,&ts);
                                    if(SetPropertyValueEx(GetProperty(mesh,GetPropertyIdFromEvent(event)),fvalue,&ts)) {
                                        if(LOG_DEBUG<=(mainloglevel)) { //save CPU tick
                                            char* tmps = GetValueAsString(fvalue);
                                            log(LOG_DEBUG, "Property %016llx set value to %s\n",GetPropertyIdFromEvent(event),tmps);
                                            free(tmps);
                                        }
                                    } else {
                                        char* tmps = GetValueAsString(fvalue);
                                        log(LOG_WARNING, "Property %016llx can't set value to %s\n",GetPropertyIdFromEvent(event),tmps);
                                        free(tmps);
                                    }
                                }
                                DestroyValue(fvalue);
                            }
                        }
                    }
                }
                free(event);
            }
            pthread_cond_wait(&mesh->events.cond,&mesh->events.mtx);
        }
        pthread_mutex_unlock(&flags_mtx);
        pthread_mutex_unlock(&mesh->events.mtx);
        free_modules();
    }
    pthread_mutex_destroy(&mesh->mtx);
    pthread_mutex_destroy(&mesh->events.mtx);
    pthread_cond_destroy(&mesh->events.cond);
    pthread_mutexattr_destroy(&meshattr);
    free(mesh);
    if(!canprocess) exit(1);
}

extern void daemonize();
/*
 *
 */
int main(int argc, char** argv) {
    app_terminated=false;
    pid_t cpid, w;
    int status;

    pthread_mutex_init(&flags_mtx,NULL);
    sigset(SIGINT, TermSig);
    sigset(SIGTERM, TermSig);
#ifdef NDEBUG
    daemonize();
    while(!app_terminated) {
        cpid = fork();
        if (cpid == -1) {
           perror("fork");
           exit(EXIT_FAILURE);
        }

        if (cpid == 0) {            /* Code executed by child */
            forked();
        } else {                    /* Code executed by parent */
            do {
                w = wait(&status);
                if (w == -1) {
                    if(errno==EINTR) continue;
                }

                if (WIFEXITED(status)) {
                   printf("exited, status=%d\n", WEXITSTATUS(status));
                   app_terminated=true;
                } else if (WIFSIGNALED(status)) {
                   printf("killed by signal %d, restart\n", WTERMSIG(status));
                } else if (WIFSTOPPED(status)) {
                   printf("stopped by signal %d, restart\n", WSTOPSIG(status));
                } else if (WIFCONTINUED(status)) {
                   printf("continued\n");
                }
            } while (!WIFEXITED(status) && !WIFSIGNALED(status));
        }
    }
#else
    forked();
#endif
    pthread_mutex_destroy(&flags_mtx);
    return 0;
}
