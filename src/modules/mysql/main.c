#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <haoss/haossapi.h>
#include <haoss/logger.h>
#include <haoss/events.h>
#include <mysql/mysql.h>

#define mainloglevel module->loglevel

#define TPLSELSQL "select `id`, `name` from `Templates`"
#define TPLFIELDSQL "select `name`, `typeid`, `multiply` from `TemplateFields` where `templateid`=%s order by `id` asc"
#define TPLASSOCSQL "select a.`templateid`, a.`fieldtemplateid`, b.`name`, a.`nesting` from `TemplateGroups` a, `TemplateFields` b where a.`fieldtemplateid`=b.`templateid`select a.`templateid`, a.`fieldtemplateid`, b.`name`, a.`nesting` from `TemplateGroups` a left join `TemplateFields` b on a.`templatefieldid`=b.`id` and a.`fieldtemplateid`=b.`templateid`"

my_bool my_true = 1;
my_bool my_false = 0;

struct module_t {
    int loglevel;
    config_t *conf;
    automationmesh_t *mesh;
    MYSQL* db_con;
    char* db_instance;
    char* db_name;
    char* db_login;
    char* db_passwd;
    char* db_port;
    template_t *dbprop;
};

EXTERN DLLEXPORT void* haoss_create(automationmesh_t *mesh, config_t* config) {
    module_t* module=(module_t*)calloc(1,sizeof(module_t));
    module->conf=config;
    module->mesh=mesh;
    module->loglevel=getloglev(mesh);
    log(LOG_DEBUG, "MySQL module create");
    module->db_instance=getconfigvalue(config,"instance","");
    module->db_name=getconfigvalue(config,"db","");
    module->db_login=getconfigvalue(config,"login","");
    module->db_passwd=getconfigvalue(config,"passwd","");
    module->db_port=getconfigvalue(config,"port","");
    uint32_t port=atoi(module->db_port);
    module->db_con=mysql_init(NULL);
    if(module->db_con) {
        if(mysql_options(module->db_con, MYSQL_OPT_RECONNECT, &my_true)==0) {
            if(mysql_options(module->db_con, MYSQL_INIT_COMMAND, "SET autocommit=0")==0) {
                if(mysql_real_connect(module->db_con, module->db_instance, module->db_login,
                  module->db_passwd, module->db_name, port, ((port==0)&&(strlen(module->db_port)>0))?module->db_port:NULL, CLIENT_COMPRESS | CLIENT_IGNORE_SIGPIPE)!=NULL) {
                    return module;
                } else {
                    log(LOG_ERR, "Can't connect to Mysql - %s",mysql_error(module->db_con));
                }
            } else {
                log(LOG_ERR, "Can't set no autocommit to MySQL database")
            }
        } else {
            log(LOG_ERR, "Can't set autoconnection to MySQL database")
        }
    } else {
        log(LOG_ERR, "Can't init MySQL database");
    }
    free(module);
    return NULL;
}

EXTERN DLLEXPORT bool haoss_register(module_t* module) {
    if(module==NULL) return false;
    automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "MySQL module register");
    template_t *tpl=NULL;
    tpl=AddTemplate(mesh,(char*)"dbpropprop",0);
    if(tpl==NULL) return false;
    if(AddTemplateField(tpl, GetTypeById(mesh,vt_boolean), (char*)"write", false)==NULL) return false; //write changes enabled
    if(AddTemplateField(tpl, GetTypeById(mesh,vt_boolean), (char*)"history", false)==NULL) return false; //write history enabled
    module->dbprop=tpl;
    if(mysql_query(module->db_con,TPLSELSQL)==0) {
        MYSQL_RES *tplres=mysql_store_result(module->db_con);
        if(tplres) {
            MYSQL_ROW tplrow;
            while ((tplrow = mysql_fetch_row(tplres))) {
                if(tplrow[0]&&tplrow[1]) {
                    tpl=AddTemplate(mesh,tplrow[1],strtoul(tplrow[0],NULL,10));
                    if(tpl!=NULL) {
                        log(LOG_DEBUG, "Template %s:%s has been added from MySQL", tplrow[0], tplrow[1]);
                        char* fldquerystr=(char*)calloc(1,strlen(TPLFIELDSQL)+strlen(tplrow[0])+1);
                        sprintf(fldquerystr,TPLFIELDSQL,tplrow[0]);
                        if(mysql_query(module->db_con,(const char*)fldquerystr)==0) {
                            MYSQL_RES *fldres=mysql_store_result(module->db_con);
                            if(fldres) {
                                MYSQL_ROW fldrow;
                                while ((fldrow = mysql_fetch_row(fldres))) {
                                    if(fldrow[0]&&fldrow[1]&&fldrow[2]) {
                                        if(AddTemplateField(tpl,GetTypeById(mesh,strtoul(fldrow[1],NULL,10)),fldrow[0],strtoul(fldrow[2],NULL,10))==NULL) {
                                            log(LOG_WARNING, "Can't add template field %s:%s.%s:%s from MySQL", tplrow[0], tplrow[1], fldrow[0], fldrow[1]);
                                        } else {
                                            log(LOG_DEBUG, "Template field %s:%s.%s:%s has been added from MySQL", tplrow[0], tplrow[1], fldrow[0], fldrow[1]);
                                        }
                                    }
                                }
                                mysql_free_result(fldres);
                            }
                        } else {
                            log(LOG_ERR, "Can't select template %s:%s fields from MySQL - %s", tplrow[0], tplrow[1], mysql_error(module->db_con));
                        }
                    } else {
                        log(LOG_WARNING, "Can't add template %s:%s from MySQL", tplrow[0], tplrow[1]);
                    }
                }
            }
            mysql_free_result(tplres);
        }
    } else {
        log(LOG_ERR, "Can't select templates from MySQL - %s",mysql_error(module->db_con));
    }
    
    return true;
}

EXTERN DLLEXPORT bool haoss_load(module_t* module) {
    if(module==NULL) return false;
    automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "MySQL module load");
    if(!AssocTemplate(module->dbprop,gf_children,NULL,NULL)) return false; //Apply for all properties
    if(mysql_query(module->db_con,TPLASSOCSQL)==0) {
        MYSQL_RES *res=mysql_store_result(module->db_con);
        if(res) {
            MYSQL_ROW row;
            while ((row = mysql_fetch_row(res))) {
                if(row[0]&&row[1]) {
                    uint32_t tplfld=0;
                    if(row[2]) tplfld=strtoul(row[2],NULL,10);
                    template_t *srctpl,*dsttpl;
                    template_field_t *dsttplfld=NULL;
                    srctpl=AddTemplate(mesh, NULL, strtoul(row[0],NULL,10));
                    dsttpl=AddTemplate(mesh, NULL, strtoul(row[1],NULL,10));
                    if(srctpl&&dsttpl) {
                        if(row[2]) dsttplfld=GetTemplateField(dsttpl,row[2]);
                        if(AssocTemplate(srctpl,strtoul(row[3],NULL,10),dsttpl,dsttplfld)) {
                           log(LOG_DEBUG, "Association %s - %s.%s has been added from MySQL", GetTemplateName(srctpl), GetTemplateName(dsttpl), (dsttplfld==NULL)?"NULL":GetFieldName(dsttplfld));
                        } else {
                           log(LOG_WARNING, "Can't add association %s - %s.%s from MySQL", GetTemplateName(srctpl), GetTemplateName(dsttpl), (dsttplfld==NULL)?"NULL":GetFieldName(dsttplfld));
                        }
                    } else {
                        log(LOG_WARNING, "Can't find association %s - %s.%s from MySQL", row[0], row[1], (row[2]==NULL)?"NULL":row[2]);
                    }
                }
            }
            mysql_free_result(res);
        }
    } else {
        log(LOG_ERR, "Can't select templates associations from MySQL - %s",mysql_error(module->db_con));
    }
    
    return true;
}

EXTERN DLLEXPORT bool haoss_execute(module_t* module) {
    if(module==NULL) return false;
    automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "MySQL module execute");
    while(true) {
        sleep(1);
    }
    return true;
}

EXTERN DLLEXPORT bool haoss_event(module_t* module, event_item_t* event) {
    if(module==NULL) return false;
    automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "MySQL module process event %d action %d size %d", event->type, event->action, event->ilen);
    return true;
}

EXTERN DLLEXPORT event_property_t**  haoss_history(module_t* module, property_t* sproperty, timespec32 *firstdate, timespec32 *lastdate, uint64_t *count) {
    if(module==NULL) return false;
    automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "MySQL module history");
    return NULL;
}

EXTERN DLLEXPORT bool haoss_destroy(module_t* module) {
    if(module==NULL) return false;
    automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "MySQL module destroy");
    if(module->db_con) mysql_close(module->db_con);
    free(module);
    return true;
}
