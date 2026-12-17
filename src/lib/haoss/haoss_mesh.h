/* 
 * File:   haoss_mesh.h
 * Author: leya
 *
 * Created on 23 Июнь 2012 г., 19:14
 */

#ifndef HAOSS_MESH_H
#define	HAOSS_MESH_H

#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef	__cplusplus
extern "C" {
#endif

    struct template_t;
    struct object_t;
    struct property_t;

    /**
     * @brief Text index record
     */
    struct stringindex_t {
        char* string; //!< Stored string constant (index key)
        void* link; //!< Link to the indexed data
    };
    
    /**
     * @brief Index record
     */
    struct index_t {
        uint64_t id; //!< Stored value constant (index key)
        void* link; //!< Link to the indexed data
    };

    /**
     * @brief Stored Value data type
     */     
    struct value_t {
        uint8_t type; //!< Data type
        union {
            struct timespec datetime; //!< Date and time in nanoseconds (UNIX)
            double numeric; //!< Floating point value
            struct { //!< Variable length data
                uint32_t datalen; //!< Length of stored data (4GB Max)
                uint8_t *data; //!< Pointer to the stored data
            };
        };
    };    
    
    /**
     * @brief Template field structure
     */    
    struct template_field_t {
        uint16_t id; //!< Unique ID
        struct template_t *owner; //!< Pointer to template, which field belongs to
        uint8_t type; //!< Stored value data type
        char* name; //!< Field name
        bool multiply; //!< Field multiplicity flag
        struct template_field_t *next; //!< Next field in template fields list
    };
    
    /**
     * @brief Teemplate fields list
     */
    struct template_fields_t {
        struct template_field_t *first; //!< Pointer to the first field record
        struct template_field_t *last; //!< Pointer to the last field record
        uint64_t count; //!< Total field count for index purposes
        struct stringindex_t *nameindex; //!< Named index of template fields
    };
    
    struct automationmesh_t;
    
    /**
     * @brief Template structure
     */
    struct template_t {
        uint8_t id; //!< Unique ID
        char* name; //!< Template name
        struct template_t *parent_template; //!< Associated template
        struct template_field_t *parent_field; //!< Associated template field
        int8_t global_flag; //!< Association mode (see \ref gf_none, \ref gf_child, \ref gf_children)
        struct template_fields_t fields; //!< Fields list
        struct template_t* next; //!< Next template in list
        struct automationmesh_t* mesh; //!< Pointer to the in-memory database
    };
           
    /**
     * @brief Properties list
     */
    struct properties_t {
        struct property_t *first; //!< Pointer to the first property record
        struct property_t *last; //!< Pointer to the last property record
        uint64_t count; //!< Total count of properties for the index purposes
        struct index_t *index; //!< Index of stored property list
    };

    /**
     * @brief Property record
     */
    struct property_t {
        uint64_t id; //!< Unique property ID
        struct timespec datetime; //!< Date and time in nanoseconds of the last property change
        struct value_t *value; //!< Stored property value
        struct template_field_t *field; //!< Template field on which property is based
        struct property_t* property; //!< Parent property, NULL if local system
        struct properties_t properties; //!< Children properties list
        struct property_t* next; //!< Next property in list
        struct property_t* last; //!< Previous property in list
    };
           
    /**
     * @brief System description record
     */
    struct system_t {
        int32_t id; //!< Unique system ID
        uint32_t count; //!< Count of stored properties for the index purposes
        struct index_t *index; //!< Index of all system properties
        struct system_t* next; //!< Next system in list
        struct system_t* last; //!< Previous system in list
    };
    
    /**
     * @brief List of system description records
     */
    struct systems_t {
        struct system_t *firstsystem; //!< First system description record
        struct system_t *lastsystem; //!< Last system description record
        uint32_t systemcount; //!< Count of known systems for index purposes
        struct index_t *systemindex; //!< Index of stored system descriptions
    };
    
    /**
     * @brief Template list
     */
    struct templates_t {
        struct template_t* first; //!< First template record
        struct template_t* last; //!< Last template record
        uint64_t count; //!< Total count of registered templates for index purposes
        struct stringindex_t *nameindex; //!< Named index of templates
        struct index_t *index; //!< Index of templates
    };

    struct event_item_t;
    
    /**
     * @brief Event queue element
     */
    struct eventqueue_item_t {
        struct event_item_t* head; //!< Pointer to the stored Event
        struct eventqueue_item_t* next; //!< Next event in queue
    };
    
    struct eventqueue_t;
    
    struct event_property_t;

    /**
     * @brief Callback function for property history retrieve, must return array of pointers to the Event structures
     */
    typedef struct event_item_t** (*history_callback_t)(struct property_t* sproperty, struct timespec *firstdate, struct timespec *lastdate, uint64_t *count);
    /**
     * @brief Callback function for translate request for locale and identifier
     */
    typedef char* (*translate_callback_t)(const char* lang, const char* name);
    /**
     * @brief Callback function for log any formatted data
     */
    typedef void (*logger_t)(int pri, const char* format, va_list args);
    
    /**
     * @brief In-memory database description
     */
    struct automationmesh_t {
        pthread_mutex_t mtx; //!< Global database mutex for add/delete/change properties
        pthread_rwlock_t dellock; //!< Global rwlock to prevent accedental deletion of properties
        uint32_t system_id; //!< Local system ID
        struct templates_t templates; //!< Templates list
        struct systems_t sysprops; //!< Known systems list
        struct eventqueue_t events; //!< Event flow queue
        history_callback_t history_callback; //!< Registered callback for the history processing
        translate_callback_t translate_callback; //!< Registered callback for the translation function
        int loglev; //!< Current log level
        logger_t logger; //!< Registered callback for the logging functon
    };

    /**
     * @brief Config key-value record
     */
    struct config_item_t {
        char* key; //!< String key
        char* value; //!< String value
    };
    
    /**
     * @brief Config section
     */
    struct config_t {
        struct config_item_t* items; //!< Config records
        uint32_t count; //!< Count of config records
    };
    
#ifdef	__cplusplus
}
#endif

#endif	/* HAOSS_MESH_H */
