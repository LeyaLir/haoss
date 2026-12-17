/* 
 * File:   inifiles.h
 * Author: leya
 *
 * Created on 18 Август 2012 г., 21:59
 */

#ifndef INIFILES_H
#define	INIFILES_H

#include <stdint.h>
#include <stdbool.h>

struct ini_key_t {
    char* name;
    char* value;
};

struct ini_section_t {
    char* name;
    uint32_t key_count;
    struct ini_key_t *keys;
};

struct inifile_t {
    uint32_t section_count;
    struct ini_section_t *sections;
    struct ini_section_t *currsection;
};

extern struct inifile_t* inifile_open(const char* filename);
extern bool inifile_close(struct inifile_t *inifile);
extern char** inifile_getsections(struct inifile_t *inifile);
extern bool inifile_opensection(struct inifile_t *inifile, const char* name);
extern char* inifile_getkeyvalue(struct inifile_t *inifile, const char* name, const char* defaultvalue);
extern char** inifile_getsectionkeys(struct inifile_t *inifile);

#endif	/* INIFILES_H */

