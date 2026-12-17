/* 
 * File:   logger.h
 * Author: leya
 *
 * Created on 19 Август 2012 г., 20:28
 */

#ifndef LOGGER_H
#define	LOGGER_H

#include <syslog.h>

/** @addtogroup haosslog
 * @{
*/

/** @def loglevel
 * @brief Must be a constant, variable or macro that points to the current log level
 */

/**
 * @brief Macro that returns string description of log level constant
 * @param loglevel Syslog loglevel constant
 * @return New property ID
 */
#define logstr(loglevel) (loglevel==LOG_EMERG)?"EMERGENCY":((loglevel==LOG_ALERT)?"ALERT":((loglevel==LOG_CRIT)?"CRITICAL":((loglevel==LOG_ERR)?"ERROR":((loglevel==LOG_WARNING)?"WARNING":((loglevel==LOG_NOTICE)?"NOTICE":((loglevel==LOG_INFO)?"INFO":((loglevel==LOG_DEBUG)?"DEBUG":"UNKNOWN")))))))

/**
 * @brief Macro to write log via current loglevel filter
 * @param loglevel Syslog loglevel constant
 * @param ... Format string and loggable data
 * @return New property ID
 */
#define log(loglevel,...) if((loglevel)<=(mainloglevel)) logger(mesh, loglevel, __VA_ARGS__);

/**
 * @}
*/

#endif	/* LOGGER_H */

