/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2016 RDK Management
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
*/

/**
 * @file rdk_logger_init.c
 * This source file contains the APIs for RDK logger initializer.
 */

/**
* @defgroup rdk_logger
* @{
* @defgroup src
* @{
**/


#include <sys/socket.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <errno.h>
#include <time.h>
#include <stdatomic.h>
#include <unistd.h>
#include "rdk_logger.h"
#include "rdk_error.h"
#include "rdk_debug_priv.h"
#include "rdk_dynamic_logger.h"
#include "rdk_utils.h"
#include <log4c.h>

#define BUF_LEN 256
static int isLogInited = 0;

//mutex
static pthread_mutex_t g_rdk_logger_init_mutex = PTHREAD_MUTEX_INITIALIZER;

/**
 * @brief Initialize the logger. Sets up the environment variable storage by parsing
 * debug configuration file then Initialize the debug support to the underlying platform.
 *
 * @note  Requests not to send SIGPIPE on errors on stream oriented sockets
 * when the other end breaks the connection. The EPIPE error is still returned.
 *
 * @param[in] debugConfigFile The character pointer variable of debug configuration file.
 *
 * @return Returns 0 if initialization of RDK logger module is successful, else it returns -1.
 */
rdk_Error rdk_logger_init(const char* debugConfigFile)
{
    rdk_Error ret;
    pthread_mutex_lock(&g_rdk_logger_init_mutex);
    if (0 == isLogInited)
    {
        if (NULL == debugConfigFile)
        {
            debugConfigFile = DEBUG_CONF_FILE;
        }

        /* Read the config file & populate pre-configured log levels */
        ret = rdk_logger_parse_config(debugConfigFile);
        if ( RDK_SUCCESS != ret)
        {
            printf("%s:%d Adding debug config file %s failed\n", __FUNCTION__, __LINE__, debugConfigFile);
            pthread_mutex_unlock(&g_rdk_logger_init_mutex);
            return ret;
        }
        /* Perform Logger Internal Init */
        rdk_dbg_init();

        /* Perform Dynamin Logger Internal Init */
        rdk_dyn_log_init();

        pthread_mutex_unlock(&g_rdk_logger_init_mutex);

        /**
         * Requests not to send SIGPIPE on errors on stream oriented
         * sockets when the other end breaks the connection. The EPIPE
         * error is still returned.
         */
        signal(SIGPIPE, SIG_IGN);
        isLogInited = 1;
    }
    return RDK_SUCCESS;
}

rdk_Error rdk_logger_ext_init(const rdk_logger_ext_config_t* config)
 {
    rdk_Error ret;
    ret = RDK_LOGGER_INIT();
    if (ret == RDK_SUCCESS)
    {
        rdk_dbg_priv_ext_init(config->logdir, config->fileName, config->maxCount, config->maxSize);
    }
    return ret;
 }

 extern atomic_int g_rdk_vlog_active;
/**
 * @brief Cleanup the logger instantiation.
 *
 * @return Returns 0 if the call is successful else return -1.
 */
rdk_Error rdk_logger_deinit()
{
    if(isLogInited)
    {
        isLogInited = 0;
        rdk_dyn_log_deinit();
        rdk_logger_release_config();

        // Wait for in-flight logging calls to complete
        const int max_wait_ms = 1000;   // 1 seconds timeout
        int waited_ms = 0;

        struct timespec ts;
        ts.tv_sec = 0;
        ts.tv_nsec = 1000000L;  // 1 ms

        while (g_rdk_vlog_active > 0 && waited_ms < max_wait_ms)
        {
            if (nanosleep(&ts, &ts) == -1 && errno != EINTR)
            {
                printf("rdk_logger_deinit: %s:%d Unexpected error, break the wait loop\n", __func__, __LINE__);
                break;  // unexpected error
            }
            waited_ms++;
        }

        if (g_rdk_vlog_active > 0)
        {
            printf("%s:%d WARNING: rdk_logger_deinit timeout, %d log calls still active\n", __func__, __LINE__, g_rdk_vlog_active);
        }
        log4c_fini();
    }

    return RDK_SUCCESS;
}
