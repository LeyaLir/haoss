#include <string.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include "common.h"
#include <haoss/logger.h>
#include "inifiles.h"

char* commtrim(char* fstr) {
    if(fstr==NULL) return NULL;
    int64_t strs=0,stre=(int64_t)strlen(fstr)-1;
    while((strs<=stre)&&((fstr[strs]==' ')||(fstr[strs]=='\t'))) strs++;
    while((stre>0)&&((fstr[stre]!=';')&&(fstr[stre]!='#'))) stre--;
    if((fstr[stre]!=';')&&(fstr[stre]!='#')) {
        stre=strlen(fstr)-1;
    } else {
        stre--;
    }
    while((stre>=0)&&((fstr[stre]=='\n')||(fstr[stre]==' ')||(fstr[stre]=='\t'))) stre--;
    char* res=NULL;
    if(strs<=stre) {
        res=(char*)malloc(stre-strs+2);
        memcpy(res,fstr+strs,stre-strs+1);
        res[stre-strs+1]=0;
    }
    free(fstr);
    return res;
}

struct ini_section_t* findsection(struct inifile_t *inifile, const char* name) {
    if(inifile==NULL) return NULL;
    if((inifile->currsection)&&(strcasecmp(name,inifile->currsection->name)==0)) {
        return inifile->currsection;
    }
    uint32_t i;
    for(i=0; i<inifile->section_count; i++) {
        if(strcasecmp(name,inifile->sections[i].name)==0) {
            inifile->currsection=&inifile->sections[i];
            return &inifile->sections[i];
        }
    }
    inifile->currsection=NULL;
    return NULL;
}

void addsection(struct inifile_t *inifile, const char* name) {
    struct ini_section_t* sect=findsection(inifile, name);
    if(sect==NULL) {
        sect=(struct ini_section_t*)calloc(inifile->section_count+1,sizeof(struct ini_section_t));
        sect[inifile->section_count].name=(char*)name;
        if(inifile->sections) {
            memcpy(sect,inifile->sections,inifile->section_count*sizeof(struct ini_section_t));
            free(inifile->sections);
        }
        inifile->currsection=&sect[inifile->section_count];
        inifile->sections=sect;
        inifile->section_count++;
    }
}

struct ini_key_t* findkey(struct ini_section_t *section, const char* key) {
    uint32_t i;
    if(section==NULL) return NULL;
    for(i=0; i<section->key_count; i++) {
        if(strcasecmp(key,section->keys[i].name)==0) {
            return &section->keys[i];
        }
    }
    return NULL;
}

void addfield(struct inifile_t *inifile, const char* key, const char* value) {
    if(inifile->currsection) {
        struct ini_key_t* fkey=findkey(inifile->currsection, key);
        if(fkey==NULL) {
            fkey=(struct ini_key_t*)calloc(inifile->currsection->key_count+1,sizeof(struct ini_key_t));
            fkey[inifile->currsection->key_count].name=(char*)key;
            fkey[inifile->currsection->key_count].value=(char*)value;
            if(inifile->currsection->keys) {
                memcpy(fkey,inifile->currsection->keys,inifile->currsection->key_count*sizeof(struct ini_key_t));
                free(inifile->currsection->keys);
            }
            inifile->currsection->keys=fkey;
            inifile->currsection->key_count++;
        } else {
            if(fkey->value) free(fkey->value);
            fkey->value=(char*)value;
        }
    }
}

struct inifile_t* inifile_open(const char* filename) {
    struct inifile_t* res=NULL;
    if(filename) {
        FILE* ffile=fopen(filename, "r");
        if(ffile!=NULL) {
            res=(struct inifile_t*)calloc(1,sizeof(struct inifile_t));
            char* fline=NULL;
            size_t flinelen=0;
            while(!feof(ffile)) {
                if(getline(&fline, &flinelen, ffile)!=-1) {
                    fline=commtrim(fline);
                    if(fline) {
                        flinelen=strlen(fline);
                        if((fline[0]=='[')&&(fline[flinelen-1]==']')) {
                            fline[flinelen-1]=0;
                            addsection(res, strdup(&fline[1]));
                        } else {
                            char* eqplace;
                            if(eqplace=strchr(fline,'=')) {
                                eqplace[0]=0;
                                eqplace++;
                                addfield(res, strdup(fline), strdup(eqplace));
//                                eqplace--;
//                                eqplace[0]='=';
                            }
                        }
                        free(fline);
                        fline=NULL;
                    }
                }
            }
            fclose(ffile);
        };
    };
    return res;
}

bool inifile_close(struct inifile_t *inifile) {
    bool res=false;
    uint32_t i,j;
        if(inifile) {
        for(i=0; i<inifile->section_count; i++) {
            free(inifile->sections[i].name);
            for(j=0; j<inifile->sections[i].key_count; j++) {
                if(inifile->sections[i].keys[j].name) free(inifile->sections[i].keys[j].name);
                if(inifile->sections[i].keys[j].value) free(inifile->sections[i].keys[j].value);
            }
            if(inifile->sections[i].keys) free(inifile->sections[i].keys);
        }
        if(inifile->sections) free(inifile->sections);
        res=true;
    }
    return res;
}

char** inifile_getsections(struct inifile_t *inifile) {
    if(inifile==NULL) return NULL;
    char** res=(char**)calloc(sizeof(char*),inifile->section_count+1);
    uint32_t i;
    for(i=0;i<inifile->section_count;i++) {
        res[i]=inifile->sections[i].name;
    }    
    return res;
}

bool inifile_opensection(struct inifile_t *inifile, const char* name) {
    return findsection(inifile, name)!=NULL;
}

char* inifile_getkeyvalue(struct inifile_t *inifile, const char* name, const char* defaultvalue) {
    if(inifile==NULL) return (char*)defaultvalue;
    if(inifile->currsection==NULL) return (char*)defaultvalue;
    struct ini_key_t *fkey;
    if(fkey=findkey(inifile->currsection, name)) {
        return fkey->value;
    } else {
        return (char*)defaultvalue;
    }
}

char** inifile_getsectionkeys(struct inifile_t *inifile) {
    if(inifile==NULL) return NULL;
    if(inifile->currsection==NULL) return NULL;
    char** res=(char**)calloc(sizeof(char*),inifile->currsection->key_count+1);
    uint32_t i;
    for(i=0;i<inifile->currsection->key_count;i++) {
        res[i]=inifile->currsection->keys[i].name;
    }    
    return res;
}
