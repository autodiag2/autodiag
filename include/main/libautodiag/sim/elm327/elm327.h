#ifndef __AD_SIM_ELM327_H
#define __AD_SIM_ELM327_H

#include "libautodiag/compile_target.h"

#define _GNU_SOURCE         /* See feature_test_macros(7) */
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#ifdef OS_POSIX
#   include <arpa/inet.h>
#   include <sys/socket.h>
#   include <netinet/in.h>
#endif
#include "libautodiag/thread.h"
#include "libautodiag/lib.h"
#include "libautodiag/com/serial/elm/elm327/elm327.h"
#include "libautodiag/sim/ecu/ecu.h"
#include "libautodiag/sim/sim.h"
#include "libautodiag/jni/target_device.h"
#include "libautodiag/sim/elm327/network.h"
#include "libautodiag/com/socketcan.h"

typedef struct SimELM327Implementation {
    SimImplementation;
    pthread_t activity_monitor_thread;
    bool activity_monitor_thread_launched;
    pthread_t * loop_thread;
    bool loop_ready;
    int timeout_ms;
    pthread_mutex_t bus_lock;
    pthread_t socketcan_thread;
} SimELM327Implementation;

typedef enum {
    /**
     * pseudo tty for unix, named pipe for windows
     */
    SimELM327_DEVICE_TYPE_LOCAL,
    /**
     * TCP socket
     */
    SimELM327_DEVICE_TYPE_NETWORK,
    /**
     * For android
     */
    SimELM327_DEVICE_TYPE_SOCKET,
    /**
     * field not init 
     */
    SimELM327_DEVICE_TYPE_UNSET
} SimELM327_DEVICE_TYPE;
SimELM327_DEVICE_TYPE sim_elm327_device_type_from_str(char * str);

#define SIM_ELM327_ISO_BUS_INIT_SLOW_MS 3000
#define SIM_ELM327_ISO_14230_BUT_INIT_FAST_MS 1000 

typedef struct _SimELM327 {
    Sim;
    /* A detached instance writes replies to memory and never opens a device. */
    bool detached;
    Buffer *response_capture;
    char *previous_request;
    SimELM327_DEVICE_TYPE device_type;
	char * eol;
	bool echo;
    bool ignitionState;
	ELM327_PROTO protocolRunning;
    ELM327_PROTO default_protocol;
	bool protocol_is_auto_running;
	bool printing_of_spaces;
	bool printing_of_headers;
    char *socketcan_iface;
    AdSocketCan *socketcan;
    char *dev_description;
    char *dev_identifier;
    double voltage;
    double voltageFactory;
    /**
     * in bauds/bps
     */
    int baud_rate;
    int baud_rate_timeout_msec;
    /**
     * Unused by J1939 (0xA to 0xC)
     */
    byte * receive_address;
    /**
     * Set a custom header when requesting the vehicle
     * big endian
     */
    Buffer *custom_header;
    byte activity_monitor_count;
    int activity_monitor_timeout;
    
    /**
     * Time in ms to wait for a vehicle response
     */
    int vehicle_response_timeout;
    /**
     * Simulate adaptive timeout feature
     */
    bool vehicle_response_timeout_adaptive;
    Buffer *obd_buffer;
    /**
     * Turn printing of reponses by the adaptater on or off
     */
    bool responses;
    
    /**
     * Holds default values for PPs
     */
    Buffer *programmable_parameters_defaults;
    /**
     * Holds the type of load required for the prog parameter to be effective.
     */
    Buffer* programmable_parameters_pending_load_type;

    struct {
        bool auto_format;
        Buffer * mask;
        Buffer * filter;
        byte priority_29bits;
        bool extended_addressing;
        byte extended_addressing_target_address;
        int timeout_multiplier;
        bool display_dlc;
    } can;

    /**
     * Protos 3 to 5
     */
    struct {
        /**
         * Does the bus is initialized correctly
         */
        bool bus_initialized;
        /**
         * ms of the start of init
         */
        uint64_t bus_init_start;
    } iso;

    /**
     * Is non volatile memory enabled
     */
    bool isMemoryEnabled;
    byte testerAddress;
    
    struct {
        /**
         * One byte of non volatile memory
         */
        byte user_memory;        
    	ELM327_PROTO protocol;
    	bool protocol_is_auto;    	
        /**
         * Holds the states of the programmable parameters
         * already written to the nvm and loaded
         */
    	Buffer* programmable_parameters;
        /**
         * Holds the states of the programmable parameters
         * already written to the nvm but not loaded yet
         */
        Buffer* programmable_parameters_pending;
        /**
         * Holds the states of the programmable parameters.
         * OFF or ON.
         * A PP may be ON state but need atd to be effective.
         */
    	Buffer* programmable_parameters_states;    	
    } nvm;

} SimELM327;

#define SIM_ELM327_PPS_SZ 0x30

SimELM327* sim_elm327_new();
SimELM327* sim_elm327_new_detached();
void sim_elm327_destroy_detached(SimELM327 *elm327);
bool sim_elm327_command_and_protocol_interpreter(SimELM327 *elm327, char *request,
                                                  bool preventWrite, bool *modifyNvm);
bool sim_elm327_reply(SimELM327 *elm327, char *request, char *response, bool isGeneric, bool omitPrompt);
void sim_elm327_loop(SimELM327 * elm327);
/**
 * Start listening on the specified socketcan interface, injecting messages direclty in the bus.
 */
bool sim_elm327_socketcan_listen(SimELM327 *elm327, AdSocketCan *socketcan);
void sim_elm327_loop_as_daemon(SimELM327 * elm327);
/**
 * Use this to wait for the daemon to be ready to receive some data.
 */
bool sim_elm327_loop_daemon_wait_ready(SimELM327 * elm327);
void sim_elm327_destroy(SimELM327 * elm327);
void sim_elm327_debug(final SimELM327 * elm327);
void sim_elm327_start_activity_monitor(SimELM327 * elm327);
/**
 * Turn off or on ignition state.
 */
void sim_elm327_ignition_set(SimELM327* elm327, bool state);

#define SIM_ELM327_PP_GET(elm327,parameter) \
    (elm327->nvm.programmable_parameters_states->buffer[parameter] ? elm327->nvm.programmable_parameters->buffer[parameter] : elm327->programmable_parameters_defaults->buffer[parameter])

#define SIM_ELM327_PPS_STATE(elm327,state) \
    ad_buffer_initialise(elm327->nvm.programmable_parameters_states, state);

#include "nvm.h"

#endif
