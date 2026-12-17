#define _FILE_OFFSET_BITS 64
//#define USE_MAGIC

#include <pthread.h>
#include <unistd.h>
#include <microhttpd.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>
#ifdef USE_MAGIC
 #include <magic.h>
#endif
#include <limits.h>
#include <haoss/events.h>
#include <haoss/haossapi.h>
#include <haoss/logger.h>

#define mainloglevel module->loglevel

extern bool PushQueueEvent(struct eventqueue_t *queue, struct event_item_t *event);
extern struct event_item_t *PopQueueEvent(struct eventqueue_t *queue);

/**
 * Invalid method page.
 */
#define METHOD_ERROR "<html><head><title>Illegal request</title></head><body>Go away.</body></html>"

/**
 * Duplicate event stream.
 */
#define EVENTS_ERROR "<html><head><title>Duplicate request</title></head><body>This client has already requested event stream.</body></html>"

/**
 * Invalid method page.
 */
#define RELOCATE_PAGE "<html><head><title>Page has been moved permanently</title><meta http-equiv=\"refresh\" content=\"0;URL='http://thetudors.example.com/'\" /></head><body></body></html>"

/**
 * Invalid URL page.
 */
#define NOT_FOUND_ERROR "<html><head><title>Not found</title></head><body>Go away.</body></html>"

/**
 * Invalid MIME page.
 */
#define NOT_MIME_ERROR "<html><head><title>Mime type wrong</title></head><body>Mime type is not as excepted</body></html>"

/**
 * Name of our cookie.
 */
#define COOKIE_NAME "session"


struct module_t;

/**
 * State we keep for each user/session/browser.
 */
struct Session
{
  /**
   * We keep all sessions in a linked list.
   */
  struct Session *next;
  
  struct module_t *module;
  
  struct eventqueue_t* events;
  
  uint64_t event_id;

  /**
   * Unique ID for this session.
   */
  char sid[33];

  /**
   * Reference counter giving the number of connections
   * currently using this session.
   */
  unsigned int rc;

  /**
   * Time when this session was last active.
   */
  time_t start;
};

/**
 * Data kept per request.
 */
struct Request
{

  /**
   * Associated session.
   */
  struct Session *session;

  /**
   * Post processor handling form data (IF this is
   * a POST request).
   */
  struct MHD_PostProcessor *pp;

  /**
   * URL to serve in response to this POST (if this request
   * was a 'POST')
   */
  char *post_url;
  
  uint64_t propid;
  struct template_field_t *field;
  struct template_t *template;
  uint8_t action;
  char* sheetname;
  uint8_t authtype;
  char* authdata;
  char* strvalue;
};

struct module_t {
    int loglevel;
    struct config_t *conf;
    struct automationmesh_t *mesh;
    pthread_cond_t execcond;
    pthread_mutex_t execmtx;
    bool terminating;
    struct MHD_Daemon *daemon;
    struct Session *sessions;

};

/**
 * Type of handler that generates a reply.
 *
 * @param cls content for the page (handler-specific)
 * @param mime mime type to use
 * @param session session information
 * @param connection connection to process
 * @param MHD_YES on success, MHD_NO on failure
 */
typedef int (*PageHandler)(const void *cls,
                           const char *url,
			   const char *mime,
			   struct Session *session,
			   struct MHD_Connection *connection);


/**
 * Entry we generate for each page served.
 */
struct Page
{
  /**
   * Acceptable URL for this page.
   */
  const char *url;

  /**
   * Mime type to set for the page.
   */
  const char *mime;

  /**
   * Handler to call to generate response.
   */
  PageHandler handler;

};

DLLLOCAL struct Session *
get_session (struct module_t* module, struct MHD_Connection *connection)
{
  struct automationmesh_t* mesh=module->mesh;
  struct Session *ret;
  const char *cookie;
 
  pthread_mutex_lock(&module->execmtx);

  cookie = MHD_lookup_connection_value (connection,
					MHD_COOKIE_KIND,
					COOKIE_NAME);
  if (cookie != NULL)
    {
      /* find existing session */
      ret = module->sessions;
      while (NULL != ret)
	{
	  if (0 == strcmp (cookie, ret->sid))
	    break;
	  ret = ret->next;
	}
      if (NULL != ret)
	{
	  ret->rc++;
          pthread_mutex_unlock(&module->execmtx);
	  return ret;
	}
    }
  /* create fresh session */
  ret = calloc (1, sizeof (struct Session));
  if (NULL == ret)
    {
      log(LOG_ERR, "calloc error: %s\n", strerror (errno));
      pthread_mutex_unlock(&module->execmtx);
      return NULL;
    }
  /* not a super-secure way to generate a random session ID,
     but should do for a simple example... */
  snprintf (ret->sid,
	    sizeof (ret->sid),
	    "%X%X%X%X",
	    (unsigned int) rand (),
	    (unsigned int) rand (),
	    (unsigned int) rand (),
	    (unsigned int) rand ());
  ret->rc++;
  ret->start = time (NULL);
  ret->module=module;
  ret->next = module->sessions;

  module->sessions = ret;
  pthread_mutex_unlock(&module->execmtx);
  return ret;
}

/**
 * Add header to response to set a session cookie.
 *
 * @param session session to use
 * @param response response to modify
 */
DLLLOCAL void
add_session_cookie (struct Session *session,
		    struct MHD_Response *response)
{
  struct module_t* module=session->module;
  struct automationmesh_t* mesh=module->mesh;
  char cstr[256];
  snprintf (cstr,
	    sizeof (cstr),
	    "%s=%s",
	    COOKIE_NAME,
	    session->sid);
  if (MHD_NO ==
      MHD_add_response_header (response,
			       MHD_HTTP_HEADER_SET_COOKIE,
			       cstr))
    {
      log(LOG_ERR,
	       "Failed to set session cookie header!\n");
    }
}

static ssize_t
file_reader (void *cls, uint64_t pos, char *buf, size_t max)
{
  FILE *file = cls;

  (void)  fseek (file, pos, SEEK_SET);
  size_t ret = fread(buf, 1, max, file);
  
  return ret;
}

static void
free_callback (void *cls)
{
  FILE *file = cls;
  fclose (file);
}

/**
 * Handler that returns a simple static HTTP page that
 * is passed in via 'cls'.
 *
 * @param cls a 'const char *' with the HTML webpage to return
 * @param mime mime type to use
 * @param session session handle
 * @param connection connection to use
 */
DLLLOCAL int
serve_file (const void *cls,
        const char *url,
		   const char *mime,
		   struct Session *session,
		   struct MHD_Connection *connection)
{
  int ret;
  struct Request *request=(struct Request*)cls;
  struct module_t *module=request->session->module;
  struct automationmesh_t *mesh=module->mesh;
  struct MHD_Response *response;
  FILE *file = NULL;
  struct stat buf;
  char fullpath[PATH_MAX];
  char *webpath = getconfigvalue(module->conf,"wwwdata","/usr/share/haoss/web");
  uint16_t urllen=0;
  char *urlfile = (char*)malloc(strlen(url)+strlen(webpath)+2);
  urlfile[0]=0;
  strcat(urlfile,webpath); urllen=strlen(webpath);
  if(urllen&&(urlfile[urllen-1]=='/')) {
      urlfile[urllen]=0;
  }
  strcat(urlfile,url); //construct full url file path (relative)
  if(realpath(urlfile,fullpath)) {      
      stat(fullpath, &buf);
      if(S_ISDIR(buf.st_mode)) strncat(fullpath,"/index.html",PATH_MAX);
      if(strstr(fullpath,webpath)==fullpath) file = fopen(fullpath, "rb");
      log(LOG_DEBUG,"File path is %s we is %s opened as %08x\n",fullpath,webpath,file);
  }
  if (file == NULL)
    {
      response = MHD_create_response_from_buffer (strlen (NOT_FOUND_ERROR),
						  (void *) NOT_FOUND_ERROR,
						  MHD_RESPMEM_PERSISTENT);
      add_session_cookie(session, response);
      ret = MHD_queue_response (connection, MHD_HTTP_NOT_FOUND, response);
      MHD_destroy_response (response);
    }
  else
    {
      char *fmime = NULL;
      if(mime&&strcmp(mime,"text/css")==0) { //magic does not know about css
          char* fext = strstr(fullpath,".css");
          if(fext&&(strlen(fext)==4)) fmime=strdup(mime);
      } else
      if(mime&&strcmp(mime,"application/javascript")==0) { //magic does not know about 
          char* fext = strstr(fullpath,".js");
          if(fext&&(strlen(fext)==3)) fmime=strdup(mime);
      } else
      if(mime&&strcmp(mime,"text/html")==0) { //magic does not know about 
          char* fext = strstr(fullpath,".html");
          if(fext&&(strlen(fext)==5)) fmime=strdup(mime);
      } else {
          #ifdef USE_MAGIC
          magic_t magic;
          magic = magic_open(MAGIC_MIME_TYPE);
          magic_load(magic,NULL);
          fmime = strdup(magic_descriptor(magic, fileno(file)));
          magic_close(magic);
          #else
          fmime = strdup("application/binarydata");
          #endif
      }
      fclose(file);
      if(fmime&&((mime==NULL)||(strcmp(mime,fmime)==0))) {
            file=fopen(fullpath, "rb");
            fstat(fileno(file), &buf);
            response = MHD_create_response_from_callback (buf.st_size, 32 * 1024,     /* 32k page size */
                                                    &file_reader,
                                                    file,
                                                    &free_callback);
            if (response == NULL)
   	    {
	       fclose (file);
	       return MHD_NO;
	    }
            add_session_cookie (session, response);
            MHD_add_response_header (response,
			   MHD_HTTP_HEADER_CONTENT_TYPE,
			   fmime);
            ret = MHD_queue_response (connection,
			    MHD_HTTP_OK,
			    response);
            MHD_destroy_response (response);
            free(fmime);
       } else {
          if(fmime) free(fmime);
          response = MHD_create_response_from_buffer (strlen (NOT_MIME_ERROR),
						  (void *) NOT_MIME_ERROR,
						  MHD_RESPMEM_PERSISTENT);
          add_session_cookie (session, response);
          ret = MHD_queue_response (connection, MHD_HTTP_FORBIDDEN, response);
          MHD_destroy_response (response);
       }
    }
  return ret;
}

DLLLOCAL ssize_t reallocstr(char** buf, ssize_t *curlen, ssize_t cursz, ssize_t bufsz, const char* str) {   
    if(buf==NULL) return 0;
    if(curlen==NULL) return 0;
    if(str==NULL) return 0;
    ssize_t len = strlen(str);
    if((*curlen+len>=cursz)&&(bufsz>0)) {
        char* newbuf=(char*)malloc(cursz+bufsz);
        if(*buf!=NULL) {
            memcpy(newbuf,*buf,cursz);
            free(*buf);
        } else newbuf[0]=0;
        cursz+=bufsz;
        *buf=newbuf;
    }
    if(*curlen+len<cursz) { strcat(*buf, str); *curlen+=len; }
    return cursz;
}

DLLLOCAL int
serve_relocate (const void *cls,
                const char *url,
		const char *mime,
		struct Session *session,
		struct MHD_Connection *connection);

DLLLOCAL ssize_t FillFieldsLocal(char** buf, struct template_field_t** fields, uint64_t cnt, bool inctemplate) {
    ssize_t retsz=0, cursz=0, bufsz=4096;
    uint64_t i=0;
    if(buf==NULL) return 0;
    for(i=0;i<cnt;i++) {
        if(!inctemplate) cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t");
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t{ \"name\": \"");
        cursz=reallocstr(buf, &retsz, cursz, bufsz, GetFieldName(fields[i]));
        if(inctemplate) {
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"template\": \"");
            cursz=reallocstr(buf, &retsz, cursz, bufsz, GetTemplateName(GetFieldTemplate(fields[i])));
        }
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"type\": \"");
        switch(GetFieldType(fields[i])) {
            case vt_int8: cursz=reallocstr(buf, &retsz, cursz, bufsz, "int8"); break;
            case vt_int16: cursz=reallocstr(buf, &retsz, cursz, bufsz, "int16"); break;
            case vt_int32: cursz=reallocstr(buf, &retsz, cursz, bufsz, "int32"); break;
            case vt_int64: cursz=reallocstr(buf, &retsz, cursz, bufsz, "int64"); break;
            case vt_float: cursz=reallocstr(buf, &retsz, cursz, bufsz, "float"); break;
            case vt_double: cursz=reallocstr(buf, &retsz, cursz, bufsz, "double"); break;
            case vt_datetime: cursz=reallocstr(buf, &retsz, cursz, bufsz, "datetime"); break;
            case vt_string: cursz=reallocstr(buf, &retsz, cursz, bufsz, "string"); break;
            case vt_boolean: cursz=reallocstr(buf, &retsz, cursz, bufsz, "boolean"); break;
            case vt_image: cursz=reallocstr(buf, &retsz, cursz, bufsz, "image"); break;
            case vt_file: cursz=reallocstr(buf, &retsz, cursz, bufsz, "file"); break;
            case vt_rawdata: cursz=reallocstr(buf, &retsz, cursz, bufsz, "raw"); break;
            case vt_stream: cursz=reallocstr(buf, &retsz, cursz, bufsz, "stream"); break;
            default: cursz=reallocstr(buf, &retsz, cursz, bufsz, "empty");
        }
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"multiply\": ");
        if(GetFieldMultiple(fields[i]))
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "true");
        else
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "false");
        if(cnt-i>1)
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "},\n");
        else
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "}\n");
    }    
}

DLLLOCAL ssize_t FillFields(char** buf, struct template_field_t** fields, uint64_t cnt) {
    ssize_t retsz=0, cursz=0, bufsz=4096;
    uint64_t i=0;
    char* flds=NULL;
    ssize_t fldslen;
    if(buf==NULL) return 0;
    cursz=reallocstr(buf, &retsz, cursz, bufsz, "{ \"fields\": [ \n");
    fldslen = FillFieldsLocal(&flds, fields, cnt, true);
    if(flds) {
        cursz=reallocstr(buf, &retsz, cursz, bufsz, flds);
        free(flds);
    }
    cursz=reallocstr(buf, &retsz, cursz, bufsz, "] }\n");
    return retsz;
}

DLLLOCAL ssize_t FillTemplates(char** buf, struct template_t** templates, uint8_t cnt) {
    ssize_t retsz=0, cursz=0, bufsz=4096;
    uint8_t i=0;
    if(buf==NULL) return 0;
    cursz=reallocstr(buf, &retsz, cursz, bufsz, "{ \"templates\": [ \n");
    for(i=0;i<cnt;i++) {
        char* flds=NULL;
        ssize_t fldslen;
        struct template_field_t** fields;
        uint8_t dflag;
        uint32_t fldcnt;
        struct template_t* dtemplate;
        struct template_field_t* dfield;
        GetTemplateAssoc(templates[i], &dflag, &dtemplate, &dfield);
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t{ \"name\": \"");
        cursz=reallocstr(buf, &retsz, cursz, bufsz, GetTemplateName(templates[i]));
        if(dtemplate) {
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"assoctemplate\": \"");
            cursz=reallocstr(buf, &retsz, cursz, bufsz, GetTemplateName(dtemplate));
            if(dfield) {
                cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"assocfield\": \"");
                cursz=reallocstr(buf, &retsz, cursz, bufsz, GetFieldName(dfield));
            }
        }
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"assoctype\": \"");
        switch(dflag) {
            case gf_child: cursz=reallocstr(buf, &retsz, cursz, bufsz, "child"); break;
            case gf_children: cursz=reallocstr(buf, &retsz, cursz, bufsz, "children"); break;
            default: cursz=reallocstr(buf, &retsz, cursz, bufsz, "none");
        }
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"fields\": [ \n");
        fields=GetTemplateFields(templates[i], &fldcnt);
        if(fields) {
            fldslen = FillFieldsLocal(&flds, fields, fldcnt, false);
            if(flds) {
                cursz=reallocstr(buf, &retsz, cursz, bufsz, flds);
                free(flds);
                flds=NULL;
            }
            free(fields);
        }
        if(cnt-i>1)
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t] },\n");
        else
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t] }\n");
    }
    cursz=reallocstr(buf, &retsz, cursz, bufsz, "] }\n");
    return retsz;
}

DLLLOCAL ssize_t FillProperties(char** buf, struct property_t** properties, uint64_t cnt, bool child) {
    ssize_t retsz=0, cursz=0, bufsz=4096;
    uint64_t i=0;
    char tmpstr[64];
    if(buf==NULL) return 0;
    if(child)
        cursz=reallocstr(buf, &retsz, cursz, bufsz, ",");
    else
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "{");
    cursz=reallocstr(buf, &retsz, cursz, bufsz, " \"properties\": [ \n");
    for(i=0;i<cnt;i++) {
        struct property_t** childs;
        uint64_t childcnt;
        ssize_t propslen;
        char* props=NULL, *valstr;
        struct timespec valdt;
        struct tm valtm;
        if(child)
            cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t");
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t{ \"id\": ");
        snprintf(tmpstr, 64, "%llu", GetPropertyId(properties[i]));
        cursz=reallocstr(buf, &retsz, cursz, bufsz, tmpstr);
        cursz=reallocstr(buf, &retsz, cursz, bufsz, ", \"parent\": ");
        snprintf(tmpstr, 64, "%llu", GetPropertyId(GetParentProperty(properties[i])));
        cursz=reallocstr(buf, &retsz, cursz, bufsz, tmpstr);
        cursz=reallocstr(buf, &retsz, cursz, bufsz, ", \"fieldname\": \"");
        cursz=reallocstr(buf, &retsz, cursz, bufsz, GetTemplateName(GetFieldTemplate(GetPropertyField(properties[i]))));
        cursz=reallocstr(buf, &retsz, cursz, bufsz, ".");
        cursz=reallocstr(buf, &retsz, cursz, bufsz, GetFieldName(GetPropertyField(properties[i])));
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"value\": \"");
        if(GET_TYPE(GetPropertyId(properties[i]))==vt_datetime) { //format date/time to JS ISO
            struct timespec* ts;
            ts=GetValueAsDateTime(GetPropertyValue(properties[i]));
            if(ts) {
                memcpy(&valdt, ts, sizeof(struct timespec));
                free(ts);
            }
            gmtime_r(&valdt.tv_sec, &valtm);
            strftime(tmpstr, 64, "%Y-%m-%d %H:%M:%S", &valtm);
            valstr=(char*)calloc(1,64);
            snprintf(valstr, 64, "%s.%03ldZ", tmpstr, valdt.tv_nsec/1000000);
            cursz=reallocstr(buf, &retsz, cursz, bufsz, valstr);
            free(valstr);
        } else {
            valstr=GetValueAsString(GetPropertyValue(properties[i]));
            if(valstr) {
                cursz=reallocstr(buf, &retsz, cursz, bufsz, valstr);
                free(valstr);
            }
        }
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\", \"dt\": \"");
        GetPropertyDate(properties[i],&valdt);
        gmtime_r(&valdt.tv_sec, &valtm);
        strftime(tmpstr, 64, "%Y-%m-%d %H:%M:%S", &valtm);
        valstr=(char*)calloc(1,64);
        snprintf(valstr, 64, "%s.%03ldZ", tmpstr, valdt.tv_nsec/1000000);
        cursz=reallocstr(buf, &retsz, cursz, bufsz, valstr);
        free(valstr);
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\"");
        if(!child) {
            childs = GetChildProperties(properties[i], &childcnt);
            if(childs) {
                propslen=FillProperties(&props, childs, childcnt, true);
                free(childs);
                cursz=reallocstr(buf, &retsz, cursz, bufsz, props);
                free(props);
            }
        }
        if(cnt-i>1)
            cursz=reallocstr(buf, &retsz, cursz, bufsz, " },\n");
        else
            cursz=reallocstr(buf, &retsz, cursz, bufsz, " }\n");
    }
    if(child)
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "\t]");
    else
        cursz=reallocstr(buf, &retsz, cursz, bufsz, "] }\n");
    return retsz;
}

/**
 * Handler used to return tempates and fields
 *
 * @param cls a 'const char *' with the HTML webpage to return
 * @param mime mime type to use
 * @param session session handle
 * @param connection connection to use
 */
DLLLOCAL int
serve_templates (const void *cls,
                const char *url,
		const char *mime,
		struct Session *session,
		struct MHD_Connection *connection)
{
  ssize_t ret=0;
  char* buf=NULL;
  struct Request *request=(struct Request*)cls;
  struct module_t *module=request->session->module;
  struct automationmesh_t *mesh = module->mesh;
  struct MHD_Response *response;

  if((request->propid==0)&&(request->template==NULL)) { //get all registered templates
      uint8_t tplcnt=0;
      struct template_t** templates = GetTemplates(mesh,&tplcnt);
      ret=FillTemplates(&buf, templates, tplcnt);
      free(templates);
  } else
  if((uint32_t)(request->propid)==0) { //get all supported fields at system root
      uint64_t fldcnt=0;
      struct template_field_t** fields = GetSupportedFields(mesh, request->template, request->field, &fldcnt);
      ret=FillFields(&buf, fields, fldcnt);
      free(fields);
  } else { //get all supported fields of selected property
      ProtectFromAccedentalDeletion(mesh);
      struct property_t* property=GetProperty(mesh, request->propid);
      if(property) {
          uint64_t fldcnt=0;
          struct template_field_t** fields = GetPropertyFieldsAllowed(mesh, property, &fldcnt);
          ret=FillFields(&buf, fields, fldcnt);
          free(fields);
      }
      UnprotectFromAccedentalDeletion(mesh);
  }   
  response = MHD_create_response_from_buffer (ret,
					      (void*)buf,
					      MHD_RESPMEM_MUST_FREE);
					      
  if (NULL == response)
    return MHD_NO;
  ret = MHD_queue_response (connection,
			    MHD_HTTP_OK,
			    response);
  MHD_add_response_header (response,
			   MHD_HTTP_HEADER_CONTENT_TYPE,
			   mime);
  MHD_destroy_response (response);
  return ret;
}

/**
 * Handler used to return tempates and fields
 *
 * @param cls a 'const char *' with the HTML webpage to return
 * @param mime mime type to use
 * @param session session handle
 * @param connection connection to use
 */
DLLLOCAL int
serve_tree (const void *cls,
                const char *url,
		const char *mime,
		struct Session *session,
		struct MHD_Connection *connection)
{
  ssize_t ret=0;
  char* buf=NULL;
  struct Request *request=(struct Request*)cls;
  struct module_t *module=request->session->module;
  struct automationmesh_t *mesh = module->mesh;
  struct MHD_Response *response;

  ProtectFromAccedentalDeletion(mesh);
  if(request->propid==0) { //get all registered templates
      uint64_t i;
      uint64_t propcnt=0,totalprops=0;
      struct property_t** properties = GetSysProperties(mesh, &propcnt);
      struct property_t** totalproperties = (struct property_t**)malloc(sizeof(struct property_t**)*propcnt);
      for(i=0; i<propcnt; i++) if(GetParentProperty(properties[i])==NULL) {
          totalproperties[totalprops++]=properties[i];
      }
      free(properties);
      ret=FillProperties(&buf, totalproperties, totalprops, false);
      free(totalproperties);
  } else { //get all supported fields of selected property
      struct property_t* property=GetProperty(mesh, request->propid);
      if(property) {
          uint64_t propcnt=0;
          struct property_t** properties = GetChildProperties(property, &propcnt);
          ret=FillProperties(&buf, properties, propcnt, false);
          free(properties);
      }
  }   
  UnprotectFromAccedentalDeletion(mesh);
  response = MHD_create_response_from_buffer (ret,
					      (void*)buf,
					      MHD_RESPMEM_MUST_FREE);
					      
  if (NULL == response)
    return MHD_NO;
  ret = MHD_queue_response (connection,
			    MHD_HTTP_OK,
			    response);
  MHD_add_response_header (response,
			   MHD_HTTP_HEADER_CONTENT_TYPE,
			   mime);
  MHD_destroy_response (response);
  return ret;
}

static ssize_t
event_reader (void *cls, uint64_t pos, char *buf, size_t max)
{
  struct Session *session = (struct Session*)cls;
  struct eventqueue_t* events=session->events;
  struct event_item_t* event;
  ssize_t retsz=0, cursz=max, bufsz=0;
  char tmpstr[64];
  bool term;
//  cursz=reallocstr(&buf, &retsz, cursz, bufsz, "retry: 1000\n");
  pthread_mutex_lock(&session->module->execmtx);
  term=session->module->terminating;
  pthread_mutex_unlock(&session->module->execmtx);
  if(term) return -1;
  pthread_mutex_lock(&events->mtx);
  if(event=PopQueueEvent(events)) {
      {
        if(GET_EVENT(event->etype)==e_prop) {
            uint8_t e_action;
            uint64_t e_id;
            uint32_t e_parent;
            struct timespec e_dt;
            struct tm e_tm;
            char* e_str;
            struct value_t* e_val;
            if(RestorePropertyEvent(event, &e_action, &e_id, &e_parent, &e_dt, NULL, NULL, NULL, NULL)) {
                session->event_id++;
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, "id: ");
                snprintf(tmpstr,64,"%llu", session->event_id);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, tmpstr);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, "\n");
/*                cursz=reallocstr(&buf, &retsz, cursz, bufsz, "event: ");
                switch(GET_ACTION(event->etype)) {
                    case a_read: cursz=reallocstr(&buf, &retsz, cursz, bufsz, "read\n"); break;
                    case a_write: cursz=reallocstr(&buf, &retsz, cursz, bufsz, "write\n"); break;
                    case a_delete: cursz=reallocstr(&buf, &retsz, cursz, bufsz, "delete\n"); break;
                    case a_answer: cursz=reallocstr(&buf, &retsz, cursz, bufsz, "answer\n"); break;
                    default: cursz=reallocstr(&buf, &retsz, cursz, bufsz, "unknown\n");
                }*/
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, "data: { \"id\": "); //begin JSON event
                snprintf(tmpstr, 64, "%llu", e_id);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, tmpstr); 
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, ", \"parent\": "); 
                snprintf(tmpstr, 64, "%llu", SET_SYSID(e_parent,GET_SYSID(e_id)));
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, tmpstr);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, ", \"value\": \""); 
                e_val=CreateValue();
                SetValueFromEvent(e_val, event);
                if(GET_TYPE(e_id)==vt_datetime) { //format date/time to JS ISO
                    struct timespec* ts;
                    ts=GetValueAsDateTime(e_val);
                    if(ts) {
                        memcpy(&e_dt, ts, sizeof(struct timespec));
                        free(ts);
                    }
                    gmtime_r(&e_dt.tv_sec, &e_tm);
                    strftime(tmpstr, 64, "%Y-%m-%d %H:%M:%S", &e_tm);
                    e_str=(char*)calloc(1,64);
                    snprintf(e_str, 64, "%s.%03ldZ", tmpstr, e_dt.tv_nsec/1000000);
                    cursz=reallocstr(&buf, &retsz, cursz, bufsz, e_str);
                    free(e_str);
                } else {
                    e_str=GetValueAsString(e_val);
                    if(e_str) {
                        cursz=reallocstr(&buf, &retsz, cursz, bufsz, e_str);
                        free(e_str);
                    }
                }
                DestroyValue(e_val);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, "\", \"dt\": \""); 
                gmtime_r(&e_dt.tv_sec, &e_tm);
                strftime(tmpstr, 64, "%Y-%m-%d %H:%M:%S", &e_tm);
                e_str=(char*)calloc(1,64);
                snprintf(e_str, 64, "%s.%03ldZ", tmpstr, e_dt.tv_nsec/1000000);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, e_str);
                free(e_str);
                cursz=reallocstr(&buf, &retsz, cursz, bufsz, "\" }\n\n"); 
            }
        }      
        free(event);
      } while(event=PopQueueEvent(events));     
  } else pthread_cond_wait(&events->cond, &events->mtx);
  pthread_mutex_unlock(&events->mtx);
  return retsz;
}

static void
event_free (void *cls)
{
  struct Session *session = (struct Session*)cls;
  struct eventqueue_t* events=session->events;
  struct event_item_t* event;
  pthread_mutex_lock(&events->mtx);
  pthread_mutex_lock(&session->module->execmtx);
  session->events=NULL;
  pthread_mutex_unlock(&session->module->execmtx);
  pthread_cond_signal(&events->cond);
  pthread_mutex_unlock(&events->mtx);
  pthread_mutex_lock(&events->mtx);
  while(event=PopQueueEvent(events)) {
      free(event);
  }
  pthread_mutex_unlock(&events->mtx);
  pthread_mutex_destroy(&events->mtx);
  pthread_cond_destroy(&events->cond);
  free(events);
}

/**
 * Handler that returns a event JSON based HTTP-Stream
 *
 * @param cls a 'const char *' with the HTML webpage to return
 * @param mime mime type to use
 * @param session session handle
 * @param connection connection to use
 */
DLLLOCAL int
serve_events (const void *cls,
        const char *url,
		   const char *mime,
		   struct Session *session,
		   struct MHD_Connection *connection)
{
  int ret;
  struct Request *request=(struct Request*)cls;
  struct module_t *module=request->session->module;
  struct automationmesh_t *mesh=module->mesh;
  struct MHD_Response *response;

  pthread_mutex_lock(&module->execmtx);
  switch(request->action) {
      case a_read: {
          if(session->events) { //if already requested
              pthread_mutex_unlock(&module->execmtx);
              /* unsupported HTTP method */
              response = MHD_create_response_from_buffer (strlen (EVENTS_ERROR),
                                                          (void *) EVENTS_ERROR,
                                                          MHD_RESPMEM_PERSISTENT);
              if (NULL == response) {
                return MHD_NO;
              }
              ret = MHD_queue_response (connection,
                                        MHD_HTTP_LOCKED,
                                        response);
              MHD_add_response_header (response,
                                       MHD_HTTP_HEADER_CONTENT_TYPE,
                                       mime);
              MHD_destroy_response (response);
          } else {
            struct eventqueue_t* events=(struct eventqueue_t*)malloc(sizeof(struct eventqueue_t));
            pthread_mutex_init(&events->mtx, NULL);
            pthread_cond_init(&events->cond, NULL);
            session->events=events;
            session->event_id=0;
            pthread_mutex_unlock(&module->execmtx);
            response = MHD_create_response_from_callback (MHD_SIZE_UNKNOWN, 32 * 1024,     /* 32k page size */
                                                    &event_reader,
                                                    session,
                                                    &event_free);
            if (response == NULL)
   	    {
	       return MHD_NO;
	    }
            add_session_cookie (session, response);
            MHD_add_response_header (response,
			   MHD_HTTP_HEADER_CONTENT_TYPE,
			   mime);
            ret = MHD_queue_response (connection,
			    MHD_HTTP_OK,
			    response);
            MHD_destroy_response (response);
          }
      }; break;
      default: {
          pthread_mutex_unlock(&module->execmtx);
          /* unsupported HTTP method */
          response = MHD_create_response_from_buffer (strlen (METHOD_ERROR),
                                                      (void *) METHOD_ERROR,
                                                      MHD_RESPMEM_PERSISTENT);
          if (NULL == response) {
            return MHD_NO;
          }
          ret = MHD_queue_response (connection,
                                    MHD_HTTP_NOT_FOUND,
                                    response);
          MHD_add_response_header (response,
                                   MHD_HTTP_HEADER_CONTENT_TYPE,
                                   mime);
          MHD_destroy_response (response);
      }
  }
  return ret;
}

/**
 * Handler used to generate a 404 reply.
 *
 * @param cls a 'const char *' with the HTML webpage to return
 * @param mime mime type to use
 * @param session session handle
 * @param connection connection to use
 */
DLLLOCAL int
not_found_page (const void *cls,
                const char *url,
		const char *mime,
		struct Session *session,
		struct MHD_Connection *connection)
{
  int ret;
  struct Request *request=(struct Request*)cls;
  struct module_t *module=request->session->module;
  struct MHD_Response *response;

  /* unsupported HTTP method */
  response = MHD_create_response_from_buffer (strlen (NOT_FOUND_ERROR),
					      (void *) NOT_FOUND_ERROR,
					      MHD_RESPMEM_PERSISTENT);
  if (NULL == response)
    return MHD_NO;
  ret = MHD_queue_response (connection,
			    MHD_HTTP_NOT_FOUND,
			    response);
  MHD_add_response_header (response,
			   MHD_HTTP_HEADER_CONTENT_TYPE,
			   mime);
  MHD_destroy_response (response);
  return ret;
}

/**
 * Iterator over key-value pairs where the value
 * maybe made available in increments and/or may
 * not be zero-terminated.  Used for processing
 * POST data.
 *
 * @param cls user-specified closure
 * @param kind type of the value
 * @param key 0-terminated key for the value
 * @param filename name of the uploaded file, NULL if not known
 * @param content_type mime-type of the data, NULL if not known
 * @param transfer_encoding encoding of the data, NULL if not known
 * @param data pointer to size bytes of data at the
 *              specified offset
 * @param off offset of data in the overall value
 * @param size number of bytes in data available
 * @return MHD_YES to continue iterating,
 *         MHD_NO to abort the iteration
 */
DLLLOCAL int
post_iterator (void *cls,
	       enum MHD_ValueKind kind,
	       const char *key,
	       const char *filename,
	       const char *content_type,
	       const char *transfer_encoding,
	       const char *data, uint64_t off, size_t size)
{
  struct Request *request = cls;
  struct Session *session = request->session;
  struct module_t* module=session->module;
  struct automationmesh_t* mesh=module->mesh;
  if(kind==MHD_POSTDATA_KIND) {
      if((strcmp(key,"prop")==0)||(strcmp(key,"create")==0)||(strcmp(key,"delete")==0)||(strcmp(key,"change")==0)) {
          char* aval = strndup(data,size);
          request->propid=atoll(aval);
          free(aval);
      } else
      if(strcmp(key,"template")==0) {
          if(request->propid==0) {
              char* aval = strndup(data,size);
              char* avalfld = strchr(aval,'.');
              if(avalfld) {
                  *avalfld=0;
                  avalfld++;
              }
              request->template = AddTemplate(mesh, aval, 0);
              if(avalfld) {
                  request->field = GetTemplateField(request->template, avalfld);
              }
              free(aval);
          }
      } else
      if(strcmp(key,"addsheet")==0) {
          request->sheetname=strndup(data,size);
      } else
      if(strcmp(key,"value")==0) {
          request->strvalue=strndup(data,size);
      };
      if(strcmp(request->post_url,"/events")==0) {
        request->action==a_read;
        if((strcmp(key,"change")==0)||(strcmp(key,"create")==0)) {
             request->action=a_write;
          } else
        if(strcmp(key,"delete")==0) {
              request->action=a_delete;
        }
      }
  }
  log(LOG_ERR,
           "Unsupported form value `%s'\n",
           key);
  return MHD_YES;
}

#define serve_scada not_found_page
#define serve_logoff not_found_page
#define serve_login not_found_page

/**
 * List of all pages served by this HTTP server.
 */
static struct Page pages[] =
  {
    { "/hmi", "text/html", &serve_file},  /* main web page */
    { "/login", "application/json", &serve_login},
    { "/logout", "application/json", &serve_logoff},
    { "/events", "text/event-stream", &serve_events},
    { "/tree", "application/json", &serve_tree},
    { "/templates", "application/json", &serve_templates},
    { "/scada", "application/json", &serve_scada},
    { "/css", "text/css", &serve_file},
    { "/js", "application/javascript", &serve_file},
    { "/img", NULL, &serve_file},
    { "/", "text/html", &serve_relocate}, /* 301 */
    { NULL, NULL, &not_found_page} /* 404 */
  };

/**
 * Handler used to generate a 301 reply.
 *
 * @param cls a 'const char *' with the HTML webpage to return
 * @param mime mime type to use
 * @param session session handle
 * @param connection connection to use
 */
DLLLOCAL int
serve_relocate (const void *cls,
                const char *url,
		const char *mime,
		struct Session *session,
		struct MHD_Connection *connection)
{
  int ret;
  struct Request *request=(struct Request*)cls;
  struct module_t *module=request->session->module;
  struct MHD_Response *response;

  /* fill fallback redirection meta if browser does'nt support 301:Location status code response */
  response = MHD_create_response_from_buffer (strlen (RELOCATE_PAGE), 
					      (void *) RELOCATE_PAGE,
					      MHD_RESPMEM_PERSISTENT);
  if (NULL == response)
    return MHD_NO;
  ret = MHD_queue_response (connection,
			    MHD_HTTP_MOVED_PERMANENTLY,
			    response);
  MHD_add_response_header (response,
			   MHD_HTTP_HEADER_LOCATION,
			   pages[0].url);
  MHD_add_response_header (response,
			   MHD_HTTP_HEADER_CONTENT_TYPE,
			   mime);
  MHD_destroy_response (response);
  return ret;
}

/**
 * Main MHD callback for handling requests.
 *
 * @param cls argument given together with the function
 *        pointer when the handler was registered with MHD
 * @param connection handle identifying the incoming connection
 * @param url the requested url
 * @param method the HTTP method used ("GET", "PUT", etc.)
 * @param version the HTTP version string (i.e. "HTTP/1.1")
 * @param upload_data the data being uploaded (excluding HEADERS,
 *        for a POST that fits into memory and that is encoded
 *        with a supported encoding, the POST data will NOT be
 *        given in upload_data and is instead available as
 *        part of MHD_get_connection_values; very large POST
 *        data *will* be made available incrementally in
 *        upload_data)
 * @param upload_data_size set initially to the size of the
 *        upload_data provided; the method must update this
 *        value to the number of bytes NOT processed;
 * @param ptr pointer that the callback can set to some
 *        address and that will be preserved by MHD for future
 *        calls for this request; since the access handler may
 *        be called many times (i.e., for a PUT/POST operation
 *        with plenty of upload data) this allows the application
 *        to easily associate some request-specific state.
 *        If necessary, this state can be cleaned up in the
 *        global "MHD_RequestCompleted" callback (which
 *        can be set with the MHD_OPTION_NOTIFY_COMPLETED).
 *        Initially, <tt>*con_cls</tt> will be NULL.
 * @return MHS_YES if the connection was handled successfully,
 *         MHS_NO if the socket must be closed due to a serios
 *         error while handling the request
 */
DLLLOCAL int
create_response (void *cls,
		 struct MHD_Connection *connection,
		 const char *url,
		 const char *method,
		 const char *version,
		 const char *upload_data,
		 size_t *upload_data_size,
		 void **ptr)
{
  struct module_t *module=(struct module_t*)cls;
  struct MHD_Response *response;
  struct Request *request;
  struct Session *session;
  struct automationmesh_t* mesh=module->mesh;
  int ret;
  unsigned int i;
  bool term;

  pthread_mutex_lock(&module->execmtx);
  term=module->terminating;  
  pthread_mutex_unlock(&module->execmtx);
  if(term) return MHD_NO;
  request = *ptr;
  if (NULL == request)
    {
      request = calloc(1, sizeof (struct Request));
      if (NULL == request)
	{
	  log(LOG_ERR, "calloc error: %s\n", strerror (errno));
	  return MHD_NO;
	}
      *ptr = request;
      if (0 == strcmp(method, MHD_HTTP_METHOD_POST))
	{
          request->post_url=strdup(url);
	  request->pp = MHD_create_post_processor (connection, 1024,
						   &post_iterator, request);
	  if (NULL == request->pp)
	    {
	      log(LOG_ERR, "Failed to setup post processor for `%s'\n",
		       url);
	      return MHD_YES; /* internal error */
	    }
	}
      return MHD_YES;
    }
  if (NULL == request->session)
    {
      request->session = get_session(module, connection);
      if (NULL == request->session)
	{
	    log(LOG_ERR, "Failed to setup session for `%s'\n",
		   url);
	    return MHD_NO; /* internal error */
	}
    }
  session = request->session;
  session->start = time (NULL);
  if ((0 == strcmp (method, MHD_HTTP_METHOD_POST)) && (request->pp))
    {
      /* evaluate POST data */
      MHD_post_process (request->pp,
			upload_data,
			*upload_data_size);
      if (0 != *upload_data_size)
	{
	  *upload_data_size = 0;
	  return MHD_YES;
	}
    }

  if ( (0 == strcmp (method, MHD_HTTP_METHOD_GET)) ||
       (0 == strcmp (method, MHD_HTTP_METHOD_POST)) ||
       (0 == strcmp (method, MHD_HTTP_METHOD_HEAD)) )
    {
      log(LOG_DEBUG, "Creating page for `%s'\n",
		 url);     
      /* find out which page to serve */
      i=0;
      while ( (pages[i].url != NULL) &&
	      (url != strstr(url, pages[i].url)) )
	i++;
      ret = pages[i].handler(request, url,
			      pages[i].mime,
			      session, connection);
      if (ret != MHD_YES)
	log(LOG_ERR, "Failed to create page for `%s'\n",
		 url);     
      return ret;
    }
  /* unsupported HTTP method */
  response = MHD_create_response_from_buffer (strlen (METHOD_ERROR),
					      (void *) METHOD_ERROR,
					      MHD_RESPMEM_PERSISTENT);
  ret = MHD_queue_response (connection,
			    MHD_HTTP_NOT_IMPLEMENTED,
			    response);
  MHD_destroy_response (response);
  return ret;
}


/**
 * Callback called upon completion of a request.
 * Decrements session reference counter.
 *
 * @param cls not used
 * @param connection connection that completed
 * @param con_cls session handle
 * @param toe status code
 */
DLLLOCAL void
request_completed_callback (void *cls,
			    struct MHD_Connection *connection,
			    void **con_cls,
			    enum MHD_RequestTerminationCode toe)
{
  struct module_t *module=(struct module_t*)cls;
  struct automationmesh_t *mesh=module->mesh;
  struct Request *request = *con_cls;

  if (NULL == request)
    return;
  if (request->session) {
    pthread_mutex_lock(&module->execmtx);
    request->session->rc--;
    pthread_mutex_unlock(&module->execmtx);
    log(LOG_DEBUG,"Session %s has ended, requests total %d \n", request->session->sid, request->session->rc);
  };
  if (request->pp)
    MHD_destroy_post_processor(request->pp);
  if (request->post_url) 
      free(request->post_url);
  if(request->authdata) free(request->authdata);
  if(request->sheetname) free(request->sheetname);
  if(request->strvalue) free(request->strvalue);
  free(request);
}


/**
 * Clean up handles of sessions that have been idle for
 * too long.
 */
DLLLOCAL void
expire_sessions (struct module_t *module)
{
  struct Session *pos;
  struct Session *prev;
  struct Session *next;
  time_t now;

  now = time (NULL);
  prev = NULL;
  pos = module->sessions;
  while (NULL != pos)
    {
      next = pos->next;
      if ((now - pos->start > 60 * 60) && (pos->rc==0)) //no active requests and timeout
	{
	  /* expire sessions after 1h */
	  if (NULL == prev)
	    module->sessions = pos->next;
	  else
	    prev->next = next;
	  free(pos);
	}
      else
        prev = pos;
      pos = next;
    }
}

EXTERN DLLEXPORT void* haoss_create(struct automationmesh_t *mesh, struct config_t* config) {
    struct module_t* module=(struct module_t*)malloc(sizeof(struct module_t));
    module->conf=config;
    module->mesh=mesh;
    module->loglevel=getloglev(mesh);
    module->terminating=false;
    module->sessions=NULL;
    module->daemon=NULL;
    pthread_mutex_init(&module->execmtx, NULL);
    pthread_cond_init(&module->execcond, NULL);
    log(LOG_DEBUG, "Web Interface module create\n");
    return module;
}

EXTERN DLLEXPORT bool haoss_register(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Web Interface module register\n");
    return true;
}

EXTERN DLLEXPORT bool haoss_load(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Web Interface module load\n");
    module->daemon=MHD_start_daemon(MHD_USE_THREAD_PER_CONNECTION,
                        atoi(getconfigvalue(module->conf, "port", "80")),
                        NULL, NULL,
			&create_response, module,
			MHD_OPTION_CONNECTION_TIMEOUT, (unsigned int) 15,
			MHD_OPTION_NOTIFY_COMPLETED, &request_completed_callback, module,
			MHD_OPTION_END);
    if(module->daemon) return true;
    return false;
}

EXTERN DLLEXPORT bool haoss_execute(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    struct timespec ts;
    log(LOG_DEBUG, "Web Interface module execute\n");
    pthread_mutex_lock(&module->execmtx);
    while(true) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec+=1;
        pthread_cond_timedwait(&module->execcond, &module->execmtx, &ts);
        if(module->terminating) break;
        expire_sessions(module);
        log(LOG_DEBUG, "Web Interface module execution 1 second\n");
    }
    pthread_mutex_unlock(&module->execmtx);
    log(LOG_DEBUG, "Web Interface module finish executing\n");
    return true;
}

//All events are protected from accedental property deletion - safe work with property objects
EXTERN DLLEXPORT bool haoss_event(struct module_t* module, struct event_item_t* event) {
    struct automationmesh_t *mesh=module->mesh;
    log(LOG_DEBUG, "Web Interface module process event %d action %d size %d\n", GET_EVENT(event->etype), GET_ACTION(event->etype), le16toh(event->size));
    if(GET_EVENT(event->etype)==e_prop) {
        pthread_mutex_lock(&module->execmtx);
        struct Session* session = module->sessions;
        while(session) {
            if(session->events) PushQueueEvent(session->events, CloneEvent(event));
            session=session->next;
        }
        pthread_mutex_unlock(&module->execmtx);
    }
    return true;
}

EXTERN DLLEXPORT bool haoss_destroy(struct module_t* module) {
    struct automationmesh_t *mesh=module->mesh;
    pthread_mutex_lock(&module->execmtx);
    log(LOG_DEBUG, "Web Interface module destroing\n");
    module->terminating=true;
    pthread_cond_signal(&module->execcond);
    struct Session* session = module->sessions;
    while(session) {
        if(session->events) {
            pthread_mutex_unlock(&module->execmtx);
            pthread_mutex_lock(&session->events->mtx);
            pthread_cond_signal(&session->events->cond);
            pthread_mutex_unlock(&session->events->mtx);
            pthread_mutex_lock(&module->execmtx);
        }
        session=session->next;
    }
    session = module->sessions;
    while(session) { //wait for all session requests complete
      while(session->rc>0) {
        pthread_mutex_unlock(&module->execmtx);
        usleep(10); //sleep for 12-55 microseconds on x86/ARM or 25-33 microseconds on MIPS
        pthread_mutex_lock(&module->execmtx);
      }
      session=session->next;
    }
    pthread_mutex_unlock(&module->execmtx);
    MHD_stop_daemon(module->daemon);//Stop daemon
    log(LOG_DEBUG, "Web Interface module destroy\n");
    free(module);
    return true;
}
