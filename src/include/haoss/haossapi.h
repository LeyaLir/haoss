/* 
 * File:   homeautomationapi.h
 * Author: leya
 *
 * Created on 23 Июнь 2012 г., 13:44
 */

#ifndef HAOSSAPI_H
#define	HAOSSAPI_H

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

/** @addtogroup haossapi HAOSS Application Program Interface
 * @brief Program interface for interaction with in-memory database, send/receive events, and basic config file processing.
 * @par Description
 * This API are designed for main data manipulation purposes and shared beetween \ref haosscore and \ref modules.
 * For interaction with events model, value type or network data services (HANTER protocol), please see corresponding sections.
 * @{
*/

  /** @addtogroup haosstypes Data types
   * @brief Data types and in-memory database management
   * @par Description
   * Describes data types and enums
   * @{
  */
   
    /** @addtogroup haossvaluetype Value
     * @brief Value data type
     * @par Description
     * Constants and functions for Value store engine
    */    
  
  /**
   * @}
  */

  /** @addtogroup inifiles Configuration
   * @brief Configuration access functions
   * @par Description
   * Functions for access configuration sections for plugins and core module
  */    

  /** @addtogroup haossmesh In-memory database management functions
   * @brief Data management interface and in-memory database interaction
   * @par Description
   * In this section describes all functions and macro to manipulate data structures and property tree, stored in memory database.
   * @{
  */

    /** @addtogroup haosspropid Property ID manipulation
     * @brief Property ID macro functions
     * @par Description
     * Macro for Property ID construction and detiled property information, such as data type, system ID, uniquee number, template id, e.t.c.
    */

    /** @addtogroup haossindex Indexes manipulation
     * @brief In-memory database indexes manipulation.
     * @par Description
     * Functions for internal use in Core and API code for in-memory database indexes interaction
    */

    /** @addtogroup haosstemplates Templates
     * @brief Property templates
     * @par Description
     * Functions for templates creation and receiving information. Existing templates are used to define properties. Templates may be associated with other templates and template fields to extend avaliable properties list.
    */

    /** @addtogroup haossproperty Properties
     * @brief Property instances
     * @par Description
     * Functions for property entities creation/manipulation/deletion. Any property can contain child properties, but should not be deleted directly by plugin.
    */

    /** @addtogroup haosshistory Historical data
     * @brief Historical data interaction
     * @par Description
     * Functions for receiving historical information about existing property.
    */    

    /** @addtogroup haosslocks Locks and data protection
     * @brief Crytical sections and data integrity protection
     * @par Description
     * Functions for interaction with data-integrity system and perfomance speedup.
    */    

  /**
   * @}
  */

  /** @addtogroup haossl18n Localization
   * @brief Internationalization functions
   * @par Description
   * Functions for translate template based names such as template.field to the human-readable format
  */    

  /** @addtogroup haosslog Logging and debug
   * @brief Logging and debug functions and macro
   * @par Description
   * Describes existing functions and macro for logging events and debug into to syslog and other loging engines
  */   

/** 
 * @}
*/

/** @addtogroup haossvaluetype
 * @{
*/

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

/**
 * @}
*/

/** @addtogroup haosstypes
 * @{
*/

#ifndef def_global_flag_t
#define def_global_flag_t
enum global_flag_t {
 gf_none,
 gf_child,
 gf_children
};
#endif

#ifndef def_haoss_error_t
#define def_haoss_error_t
enum haoss_error_t {
 err_ok = 200, //!< Succesfull result code
 err_noauth = 403, //!< User not authenticated
 err_nodata = 404, //!< No such property
 err_notpl = 405, //!< No such template
 err_server = 500, //!< Server error
 err_system = 501 //!< Foreign system id
};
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

/** 
 * @}
*/

    struct stringindex_t;
    struct index_t;
    
    struct config_t;
    struct automationmesh_t;
    struct template_field_t;
    struct template_t;
    struct property_t;
    struct value_t;

#ifndef def_event_item_t
#define def_event_item_t
    #pragma pack(1)
    //Default event item definition (common header only)
    struct event_item_t {
        uint16_t size;
        uint8_t etype;
    };
    #pragma pack()
#endif

    struct eventqueue_item_t;
    
     /**
     * @brief Event queue
     */
    struct eventqueue_t {
        pthread_mutex_t mtx; //!< Mutex lock for access event queue
        pthread_cond_t cond; //!< Conditional variable for signal all listners about new elements in queue
        struct eventqueue_item_t* first; //!< First element in queue
        struct eventqueue_item_t* last; //!< Last element in queue
    };
   
    
/** @addtogroup haosspropid
 * @{
*/
  
//property methods
#ifndef GET_SYSID
/**
 * @brief Macro that generates preperty id without System ID
 * @param tplid Template ID
 * @param valuetype Stored data type
 * @param fldnum Template field ID
 * @prarm propnum Uniquee property id of this class
 * @return Full property ID without System ID (dword)
 */
#define GEN_PROP(tplid, valuetype, fldnum, propnum) (((uint32_t)tplid<<24)|((uint32_t)valuetype<<20)|((uint32_t)fldnum<<15)|(uint32_t)propnum)
/**
 * @brief Macro that generates preperty id with System ID
 * @param sysid System ID (dword)
 * @param tplid Template ID
 * @param valuetype Stored data type
 * @param fldnum Template field ID
 * @prarm propnum Uniquee property id of this class
 * @return Full property ID (qword)
 */
#define GEN_SYSPROP(sysid, tplid, valuetype, fldnum, propnum) (((uint64_t)sysid<<32)|((uint32_t)tplid<<24)|((uint32_t)valuetype<<20)|((uint32_t)fldnum<<15)|(uint32_t)propnum)
/**
 * @brief Macro that set new system ID to the property
 * @param propid Old property ID
 * @param sysid System ID (dword)
 * @return Full property ID with new System ID (qword)
 */
#define SET_SYSID(propid, sysid) (((uint64_t)sysid<<32)|((uint32_t)propid&0xFFFFFFFF))
/**
 * @brief Macro that return System ID of property
 * @param propid Property ID (qword)
 * @return Property System ID (dword)
 */
#define GET_SYSID(propid) (propid>>32)
/**
 * @brief Macro that set another template ID to the property
 * @param propid Property ID (qword)
 * @param tplid Template ID
 * @return Property System ID (dword)
 */
#define SET_TPLID(propid, tplid) ((propid&0xFFFFFFFF00FFFFFF)|((uint32_t)tplid<<24))
/**
 * @brief Macro that return Tempalte ID of property
 * @param propid Property ID (qword)
 * @return Property Template ID
 */
#define GET_TPLID(propid) ((propid&0xFF000000)>>24)
/**
 * @brief Macro that set another data type to the property
 * @param propid Property ID (qword)
 * @param valuetype Property Value data type
 * @return New property ID
 */
#define SET_TYPE(propid, valuetype) ((propid&0xFFFFFFFFFF0FFFFF)|((uint32_t)valuetype<<20))
/**
 * @brief Macro that return value data type of property
 * @param propid Property ID (qword)
 * @return Property data type
 */
#define GET_TYPE(propid) ((propid&0x00F00000)>>20)
/**
 * @brief Macro that set another template field ID to the property
 * @param propid Property ID (qword)
 * @param fldnum Template field ID
 * @return New property ID
 */
#define SET_FLDNUM(propid, fldnum) ((propid&0xFFFFFFFFFFF07FFF)|((uint32_t)fldnum<<15))
/**
 * @brief Macro that return Template field ID of property
 * @param propid Property ID (qword)
 * @return Property Template field ID (dword)
 */
#define GET_FLDNUM(propid) ((propid&0x000F8000)>>15)
/**
 * @brief Macro that set another uniquee property number of selected class to the property
 * @param propid Property ID (qword)
 * @param propnum Property uniquee number within selected class
 * @return New property ID
 */
#define SET_PROPNUM(propid, propnum) ((propid&0xFFFFFFFFFFFF8000)|(uint32_t)propnum)
/**
 * Macro that return uniquee number of property within the selected class
 * @param propid Property ID (qword)
 * @return Property unique number
 */
#define GET_PROPNUM(propid) (propid&0x0007FFF)

 /**
 * @brief Macro that return event type of Event entity
 * @param etype Event entity first byte
 * @return Event type
 */
#define GET_EVENT(etype) ((etype>>4)&0x0F)
 /**
 * @brief Macro that return event action of Event entity
 * @param etype Event entity first byte
 * @return Event action
 */
#define GET_ACTION(etype) (etype&0x0F)
#endif
/**
 * @}
*/

/** @addtogroup haossindex
 * @{
*/
    /**
     * @brief Get pointer to the stored data by indexed key (qword)
     * @param index Pointer to the index tree
     * @param id Key ID
     * @return Pointer to the stored data or NULL if no any key found
     */
    extern void* GetIndexLink(struct index_t* index, const int64_t id);
    /**
     * @brief Get pointer to the stored data by text indexed key (string) 
     * @param index Pointer to the text index tree
     * @param id Key ID
     * @return Pointer to the stored data or NULL if no any key found
     */
    extern void* GetIndexLinkS(struct stringindex_t* index, const int64_t id);
    /**
     * @brief Set index with selected key ID to the new pointer
     * @param index Pointer to the index tree
     * @param id Key ID
     * @param link New pointer to the data for selected index
     */
    extern void SetIndexLink(struct index_t* index, const int64_t id, const void* link);
    /**
     * @brief Set text index with selected key ID to the new pointer
     * @param index Pointer to the text index tree
     * @param id Key ID
     * @param link New pointer to the data for selected text index
     */
    extern void SetIndexLinkS(struct stringindex_t* index, const int64_t id, const void* link);
    /**
     * @brief Find key ID in text index tree
     * @param index Pointer to the text index tree
     * @param count Total text index tree elements count
     * @param search String for search in text index tree
     * @return Uniquee Key ID of index record or -1 if record not found
     */
    extern int64_t FindIndexS(struct stringindex_t* index, uint64_t count, char* search);
    /**
     * @brief Find key ID in index tree
     * @param index Pointer to the index tree
     * @param count Total index tree elements count
     * @param search Value for search in index tree
     * @return Uniquee Key ID of index record or -1 if record not found
     */
    extern int64_t FindIndex(struct index_t* index, uint64_t count, uint64_t search);
    /**
     * @brief Find a nearest next property number by property id (class) in index tree
     * @param index Pointer to the index tree
     * @param count Total index tree elements count
     * @param search Property id (class) for search in index tree
     * @return Uniquee Key ID of index record or 0 if no records of property class
     */
    extern uint16_t FindLikeIndex(struct index_t* index, uint64_t count, uint64_t search);
    /**
     * @brief Find and returns stored link by string in text index tree
     * @param index Pointer to the text index tree
     * @param count Total text index tree elements count
     * @param search String for search in text index tree
     * @return Stored link index record or NULL if record not found
     */
    extern void *FindIndexLinkS(struct stringindex_t* index, uint64_t count, char* search);
    /**
     * @brief Find and returns stored link by value in index tree
     * @param index Pointer to the index tree
     * @param count Total index tree elements count
     * @param search Value for search in index tree
     * @return Stored link index record or NULL if record not found
     */
    extern void *FindIndexLink(struct index_t* index, uint64_t count, uint64_t search);
    /**
     * @brief Add new record to text index
     * @param index Pointer to the variable, represents pointer to the text index tree, may place new address there
     * @param count Current count of records in text index tree
     * @param name String of index for associated link
     * @param link Pointer to the linked data
     */
    extern void AddIndexS(struct stringindex_t** index, uint64_t count, char* name, void* link);
    /**
     * @brief Add new record to index
     * @param index Pointer to the variable, represents pointer to the index tree, may place new address there
     * @param count Current count of records in index tree
     * @param name Value of index for associated link
     * @param link Pointer to the linked data
     */
    extern void AddIndex(struct index_t** index, uint64_t count, uint64_t id, void* link);
    /**
     * @brief Deletes index record by value
     * @param index Pointer to the variable, represents pointer to the index tree, may place new address there
     * @param count Current count of records in index tree
     * @param id Searching value
     * @return True if trcord has been deleted
     */
    extern bool DelIndex(struct index_t** index, uint64_t count, uint64_t id);
    /**
     * @brief Deletes text index record by string
     * @param index Pointer to the variable, represents pointer to the text index tree, may place new address there
     * @param count Current count of records in text index tree
     * @param name Searching string
     * @return True if trcord has been deleted
     */
    extern bool DelIndexS(struct stringindex_t** index, uint64_t count, char* name);
/**
 * @}
*/

/** @addtogroup haosstypes
 * @{
*/
    /**
     * @brief Returns constant of type name by type id
     * @param atype Type identifier
     * @return Constant string of type name or "unknown"
     */
    extern const char* GetTypeName(uint8_t atype);
    /**
     * @brief Returns stored size of type id
     * @param atype Type identifier
     * @return Size of stored data or -1 if data has variable size
     */
    extern int8_t GetTypeSize(uint8_t atype);
/**
 * @}
*/

/** @addtogroup haosstemplates
 * @{
*/

    /**
     * @brief Add new template
     * @par Description
     * Template describes a set of avaliable fields of stored properties. The main always existing property is System Local.
     * All not associated templates are extend avaliable field list of local system property.
     * Each template can be associated with another template or template field, extending them with new fieldset.
     * @param amesh Pointer to the im-memory database
     * @param aname String with new template name
     * @param id Optional template ID, if 0 template will be generated with new ID
     * @return Pointer to the created or already existing template with such name, or NULL if out of memory error occured
    */    
    extern struct template_t *AddTemplate(struct automationmesh_t* amesh, char* aname, uint8_t id); 
    /**
     * @brief Get all registered templates, a result needs to be freed after array processing
     * @param amesh Pointer to the in-memory database
     * @param count Pointer to the variable for stored count of returned templates
     * @return Pointer to the array of templates, or NULL if out of memory error occured
    */    
    extern struct template_t **GetTemplates(struct automationmesh_t* amesh, uint8_t *count);
    /**
     * @brief Get all avaliable templates for System special property, a result needs to be freed after array processing
     * @param amesh Pointer to the in-memory database
     * @param count Pointer to the variable for stored count of returned templates
     * @return Pointer to the array of templates, or NULL if out of memory error occured
    */    
    extern struct template_t **GetSystemTemplates(struct automationmesh_t* amesh, uint8_t *count);
    /**
     * @brief Get all avaliable templates for Local System special property, a result needs to be freed after array processing
     * @param amesh Pointer to the in-memory database
     * @param count Pointer to the variable for stored count of returned templates
     * @return Pointer to the array of templates, or NULL if out of memory error occured
    */
    extern struct template_field_t **GetSupportedFields(struct automationmesh_t *mesh, struct template_t *atemplate, struct template_field_t *afield, uint64_t *count);
    /**
     * @brief Generate event structure with template information without fields
     * @param atemplate Pointer to the existing template
     * @return Pointer to the generated event strucrure, needs to be freed after processing
    */    
    extern struct event_item_t* GetTemplateAsEvent(struct template_t* atemplate);
    /**
     * @brief Generate event structure with template field information
     * @param atemplatefield Pointer to the existing template field
     * @return Pointer to the generated event strucrure, needs to be freed after processing
    */    
    extern struct event_item_t* GetTemplateFieldAsEvent(struct template_field_t* atemplatefield);

    /**
     * @brief Get name of existing template
     * @param atemplate Pointer to the existing template
     * @return A string with template name, needs to be freed after processing
    */    
    extern char* GetTemplateName(struct template_t* atemplate);
    /**
     * @brief Get uniquee ID of existing template
     * @param atemplate Pointer to the existing template
     * @return Uniquee ID of existing template
    */    
    extern uint8_t GetTemplateId(struct template_t* atemplate);
    /**
     * @brief Get template by uniquee ID
     * @param amesh Pointer to the im-memory database
     * @param id Template ID
     * @return Pointer to the existing template, or NULL template with such ID does not exists
    */    
    extern struct template_t *GetTemplateById(struct automationmesh_t* amesh, uint8_t id); //Get template
    
    /**
     * @brief Add new template field
     * @param stemplate Pointer to the existing template
     * @param atype Field value data type
     * @param aname String with new field name
     * @param multiple If true, this field can be created multiple times within property
     * @return Return a pointer to the created or already existing template field with such name, or NULL if out of memory error occured
    */    
    extern struct template_field_t *AddTemplateField(struct template_t* stemplate, uint8_t atype, char* aname, bool amultiple);
    /**
     * @brief Get all template fields, a result needs to be freed after array processing
     * @param stemplate Pointer to the existing template
     * @param count Pointer to the variable for stored count of returned templates
     * @return Pointer to the array of template fields, or NULL if out of memory error occured
    */    
    extern struct template_field_t **GetTemplateFields(struct template_t* stemplate, uint32_t *count); 
    /**
     * @brief Get template field by name
     * @param stemplate Pointer to the existing template
     * @param name String with field name to search
     * @return Pointer to the template field, or NULL if no field with such name found
    */    
    extern struct template_field_t *GetTemplateField(struct template_t* stemplate, char* name);
    /**
     * @brief Get template field by ID within type
     * @param stemplate Pointer to the existing template
     * @param atype Value data type
     * @param id Field number
     * @return Pointer to the template field, or NULL if no field with such type and ID
    */    
    extern struct template_field_t *GetTemplateFieldById(struct template_t* stemplate, uint8_t atype, uint32_t id);
    /**
     * @brief Get template loopback field for create nested properties
     * @param stemplate Pointer to the existing template
     * @return Pointer to the template field, or NULL if template is associated one
    */    
    #define GetTemplateRoot(stemplate) GetTemplateField(stemplate, stemplate->name)

    /**
     * @brief Get template of a template field
     * @param afield Pointer to the template field
     * @return Pointer to the template, or NULL if no valid field passed
    */    
    extern struct template_t *GetFieldTemplate(struct template_field_t* afield); //Get field data type
    /**
     * @brief Get template field value data type
     * @param afield Pointer to the template field
     * @return Stored value data type
    */    
    extern uint8_t GetFieldType(struct template_field_t* afield); //Get field data type
    /**
     * @brief Get template miltiplificy flag
     * @param afield Pointer to the template field
     * @return Boolean value of template field multiplificy flag
    */    
    extern bool GetFieldMultiple(struct template_field_t* afield); //Get field multiplification flag
    /**
     * @brief Get template field name
     * @param afield Pointer to the template field
     * @return String with template field name, needs to be freed after processed
    */    
    extern char* GetFieldName(struct template_field_t* afield);   //Get field name
    /**
     * @brief Get template field number
     * @param afield Pointer to the template field
     * @return Field number within template
    */    
    extern uint32_t GetFieldId(struct template_field_t* afield); //Get field identifier
    
    /**
     * @brief Associate template "stemplate" with "dtemplate" and "dfield" entry.
     * @par Description
     * If "dfield" parameter is NULL, than template applyes to all "dtemplate" propertyes \n
     * If "dtemplate" parameter is NULL, than template applyes only to system local
     * @param stemplate Template for associate with another template or field
     * @param dglobal_flag May be one of \ref gf_none, \ref gf_child or \ref gf_children
     * @param dtemplate Template with association would be created
     * @param dfield Template field with association would be created
     * @return If true, template has been sucessfully associated
    */    
    extern bool AssocTemplate(struct template_t* stemplate, uint8_t dglobal_flag, struct template_t* dtemplate, struct template_field_t* dfield);
    /**
     * @brief Get template association
     * @param stemplate Template for which need's to extract association type
     * @param dglobal_flag Pointer to a variable for store association type
     * @param dtemplate Pointer to a variable for store associated template
     * @param dfield Pointer to a variable for store associated template field
     * @return If false, it means that "stemplate" has no any association, otherwise "dtemplate" and "dfield" are contains asociation data
    */    
    extern bool GetTemplateAssoc(struct template_t* stemplate, uint8_t *dglobal_flag, struct template_t** dtemplate, struct template_field_t** dfield);
   
/**
 * @}
*/

/** @addtogroup haossproperty
 * @{
*/

    extern uint32_t GetLocalSystemId(struct automationmesh_t* smesh);
    //Get property list
    /**
     * @brief Get list of all properties in in-memory database
     * @param smesh Pointer to the in-memory database
     * @param count Pointer to a variable for store actual count of returned properties
     * @return Array of properties, needs to be freed after processed
    */    
    extern struct property_t **GetProperties(struct automationmesh_t* smesh, uint64_t *count);
    /**
     * @brief Get list of all system root properties in in-memory database
     * @param smesh Pointer to the in-memory database
     * @param count Pointer to a variable for store actual count of returned properties
     * @return Array of properties, needs to be freed after processed
    */    
    extern struct property_t **GetSysProperties(struct automationmesh_t* smesh, uint64_t *count);
    /**
     * @brief Get list of all system root properties in in-memory database by specified template field (find any system object)
     * @param smesh Pointer to the in-memory database
     * @param field Pointer to the template field definition
     * @param count Pointer to a variable for store actual count of returned properties
     * @return Array of properties, needs to be freed after processed
    */    
    extern struct property_t **GetSysPropertiesByField(struct automationmesh_t* smesh, struct template_field_t* field, uint64_t *count);
    /**
     * @brief Get list of all nested properties in in-memory database by specified template field (multiply valued only)
     * @param sproperty Pointer to property in in-mempry database from which search will be starting
     * @param field Pointer to the template field definition
     * @param count Pointer to a variable for store actual count of returned properties
     * @return Array of properties, needs to be freed after processed
    */    
    extern struct property_t **GetChildPropertiesByField(struct property_t* sproperty, struct template_field_t* field, uint64_t *count);
    /**
     * @brief Get child property by specified template field (no multiply valued)
     * @param sproperty Pointer to property in in-mempry database from which search will be starting
     * @param field Pointer to the template field definition
     * @return Pointer to the stored property or NULL if no any child exists
    */    
    extern struct property_t *GetChildPropertyByField(struct property_t* sproperty, struct template_field_t* field);
    /**
     * @brief Get list of all child properties of existing property
     * @param sproperty Pointer to property in in-mempry database from which needs child to be returned
     * @param count Pointer to a variable for store actual count of returned properties
     * @return Array of properties, needs to be freed after processed
    */    
    extern struct property_t **GetChildProperties(struct property_t* sproperty, uint64_t *count);
    /**
     * @brief Get property by uniquee Property ID
     * @param smesh Pointer to the in-memory database
     * @param aid Uniquee property ID
     * @return Pointer to the stored property or NULL if no any child exists
    */    
    extern struct property_t *GetProperty(struct automationmesh_t* smesh, uint64_t aid);
    /**
     * @brief Get child property by Property ID (faster than @ref GetProperty)
     * @param smesh Pointer to the in-memory database
     * @param aid Uniquee property ID
     * @return Pointer to the stored property or NULL if no any child exists
    */    
    extern struct property_t *GetChildProperty(struct property_t* sproperty, uint64_t aid);
    //Adds one property of selected field
    extern struct property_t *AddPropertyEx(struct property_t* sproperty, struct template_field_t* afield, struct value_t* value, struct timespec* datetime, uint64_t id);
    extern struct property_t *AddProperty(struct property_t* sproperty, struct template_field_t* afield, struct value_t* value, uint64_t id);
    extern bool DeleteProperty(struct property_t* aproperty); //delete property
    extern struct property_t *GetParentProperty(struct property_t* aproperty); //get parent property
    extern struct template_field_t *GetPropertyField(struct property_t* aproperty); //get property field description
    extern uint64_t GetPropertyId(struct property_t* aproperty); //get property identifier
    extern struct value_t *GetPropertyValue(struct property_t* aproperty); //get property value, value need's to be destroyed
    extern bool SendPropertyValueEx(struct property_t* sproperty, struct value_t* value, struct timespec* datetime);
    extern bool SendPropertyValue(struct property_t* sproperty, struct value_t* value); //send value to processing order quee
    extern bool SetPropertyValueEx(struct property_t* sproperty, struct value_t* value, struct timespec* datetime); //set property value to new one with specefic datetime
    extern bool SetPropertyValue(struct property_t* sproperty, struct value_t* value); //set property value to new one
    extern bool GetPropertyDate(struct property_t* sproperty, struct timespec *date); //get current valueof property
    extern struct template_field_t **GetPropertyFieldsAllowed(struct automationmesh_t* mesh, struct property_t* sproperty, uint64_t *count); //Get list of compartible fields
    extern struct event_item_t *GetPropertyAsEventEx(struct property_t* aproperty, struct value_t* value, struct timespec *datetime);
    extern struct event_item_t *GetPropertyAsEvent(struct property_t* aproperty);
    //Archive manipulation
/**
 * @}
*/

/** @addtogroup haosshistory
 * @{
*/
    /**
     * @brief Read archive data of "sproperty" property from first to last date
     * @param sproperty Property for which need to request history events
     * @param firstdate Pointer to the timespec struct represents from which date history need's to be extracted, if NULL represents infinete date in the past
     * @param lastdate Pointer to the timespec struct represents to which date history need's to be extracted, if NULL represents current date
     * @param count Pointer to a variable for store actual count of returned events
     * @return Array of events with each change of selected property, needs to be freed after processed
    */    
    extern struct event_item_t** GetArchive(struct property_t* sproperty, struct timespec *firstdate, struct timespec *lastdate, uint64_t *count);
/**
 * @}
*/
  
/** @addtogroup haossvaluetype
 * @{
*/
    //Value data manipulation

    extern struct value_t* CreateValue(void); //Create value, needs to be destroyed
    extern bool DestroyValue(struct value_t* avalue); //Destroy value
    //data inserting to value
    extern bool SetValue(struct value_t* svalue, struct value_t *dvalue);
    extern bool SetValueAsNumber(struct value_t* svalue, double anumber);
    extern bool SetValueAsDateTime(struct value_t* svalue, struct timespec *adate);
    extern bool SetValueAsString(struct value_t* svalue, char *astring);
    extern bool SetValueAsBLOB(struct value_t* svalue, uint8_t* adata, uint32_t adatalen);
    extern bool SetValueFromEvent(struct value_t* avalue, struct event_item_t *sproperty);
    //data requesting from value
    extern double GetValueAsNumber(struct value_t *avalue);
    extern struct timespec *GetValueAsDateTime(struct value_t *avalue);
    extern char *GetValueAsString(struct value_t *avalue);
    extern uint8_t *GetValueAsBlob(struct value_t *avalue, uint32_t *adatalen);
/**
 * @}
*/

/** @addtogroup haosstypes
 * @{
*/
    extern int datecmp(const struct timespec *leftdt, const struct timespec *rightdt);
    extern int valuecmp(const struct value_t *leftval, const struct value_t *rightval);
/**
 * @}
*/

/** @addtogroup haosslocks
 * @{
*/
    extern bool EnterCriticalSection(struct automationmesh_t *amesh);
    extern bool LeaveCriticalSection(struct automationmesh_t *amesh);
    
    //For awoid dead locking don't use it in CriticalSection
    extern bool ProtectFromAccedentalDeletion(struct automationmesh_t *amesh);
    extern bool UnprotectFromAccedentalDeletion(struct automationmesh_t *amesh);
/**
 * @}
*/

/** @addtogroup haosslog
 * @{
*/

    extern void logger(struct automationmesh_t *mesh, int pri, const char* format, ...);
    extern int getloglev(struct automationmesh_t *mesh);
    
/** 
 * @}
*/

/** @addtogroup haossl18n
 * @{
*/

    extern char *translate(struct automationmesh_t* mesh, const char* lang, const char* name);
    extern struct event_item_t *translate_event(struct automationmesh_t* mesh, const char* lang, const char* name);

/** 
 * @}
*/

/** @addtogroup inifiles
 * @{
*/

    extern char** getconfigkeys(struct config_t *config);
    extern char* getconfigvalue(struct config_t *config, const char* key, const char* defvalue);

/** 
 * @}
*/   
    
#ifdef	__cplusplus
}
#endif

#endif	/* HAOSSAPI_H */
