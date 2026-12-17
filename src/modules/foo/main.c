#include <pthread.h>
#include <unistd.h>
#include <haoss/haossapi.h>
#include <haoss/logger.h>

#define mainloglevel module->loglevel

struct module_t {
    int loglevel;
    struct config_t *conf;
    struct automationmesh_t *mesh;
    pthread_cond_t execcond;
    pthread_mutex_t execmtx;
    bool terminating;
};

EXTERN DLLEXPORT void* haoss_create(struct automationmesh_t *mesh, struct config_t* config) {
    struct module_t* module=(struct module_t*)malloc(sizeof(struct module_t));
    module->conf=config;
    module->mesh=mesh;
    module->loglevel=getloglev(mesh);
    module->terminating=false;
    pthread_mutex_init(&module->execmtx, NULL);
    pthread_cond_init(&module->execcond, NULL);
    log(LOG_DEBUG, "Foo module create\n");
    char** keys=getconfigkeys(config);
    if(keys) {
        uint32_t i=0;
        while(keys[i]!=NULL) {
            log(LOG_DEBUG, "Foo config %s=%s\n", keys[i], getconfigvalue(config,keys[i],""));
            i++;
        }
        free(keys);
    }
    return module;
}

EXTERN DLLEXPORT bool haoss_register(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Foo module register\n");
    return true;
}

EXTERN DLLEXPORT bool haoss_load(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Foo module load\n");
    return true;
}

EXTERN DLLEXPORT bool haoss_execute(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    struct timespec ts;
    log(LOG_DEBUG, "Foo module execute\n");
    pthread_mutex_lock(&module->execmtx);
    while(true) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec+=1;
        pthread_cond_timedwait(&module->execcond, &module->execmtx, &ts);
        if(module->terminating) break;
        log(LOG_DEBUG, "Foo module execution 1 second\n");
    }
    pthread_mutex_unlock(&module->execmtx);
    return true;
}

//All events are protected from accedental property deletion - safe work with property objects
EXTERN DLLEXPORT bool haoss_event(struct module_t* module, struct event_item_t* event) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Foo module process event %d action %d size %d\n", GET_EVENT(event->etype), GET_ACTION(event->etype), le16toh(event->size));
    return true;
}

EXTERN DLLEXPORT struct event_property_t**  haoss_history(struct module_t* module, struct property_t* sproperty, struct timespec *firstdate, struct timespec *lastdate, uint64_t *count) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Foo module history\n");
    return NULL;
}

EXTERN DLLEXPORT bool haoss_destroy(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    module->terminating=true;
    pthread_mutex_lock(&module->execmtx);
    pthread_cond_signal(&module->execcond);
    pthread_mutex_unlock(&module->execmtx);
    log(LOG_DEBUG, "Foo module destroy\n");
    free(module);
    return true;
}
