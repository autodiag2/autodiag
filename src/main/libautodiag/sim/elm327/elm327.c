#include "libautodiag/sim/elm327/elm327.h"
#include "libautodiag/sim/ecu/ecu.h"
#include "libautodiag/sim/elm327/bus.h"
#include <locale.h>
#include <stdio.h>

void sim_elm327_go_low_power() {
    log_msg(LOG_INFO, "Device go to low power");
}

void sim_elm327_activity_monitor_daemon(SimELM327 * elm327) {
    ((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread_launched = true;
    while(true) {
        elm327->activity_monitor_count = 0x00;
        while(elm327->activity_monitor_count != 0xFF && ((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread_launched) {
            elm327->activity_monitor_count++;
            usleep(655e3);
            if ( elm327->activity_monitor_timeout < elm327->activity_monitor_count ) {
                byte b = SIM_ELM327_PP_GET(elm327,0x0F);
                if ( bitRetrieve(b,7) ) {
                    if ( bitRetrieve(b,5) ) {
                        sim_elm327_go_low_power();
                    }
                    if ( bitRetrieve(b,3) ) {
                        char *act_alert;
                        asprintf(&act_alert,"%sACT ALERT", bitRetrieve(b,1) ? "!" : "");
                        log_msg(LOG_DEBUG, "Sending \"%s\"", act_alert);

                        if ( sim_write((Sim*)elm327, ((SimELM327Implementation*)elm327->implementation)->timeout_ms,(byte*)act_alert,strlen(act_alert)) == -1 ) {
                            return;
                        }

                        free(act_alert);
                    }
                }
                break;
            }
        }
        usleep(20e3);
    }
}

void sim_elm327_start_activity_monitor(SimELM327 * elm327) {
    if (elm327->detached) return;
    if ( ! ((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread_launched ) {
        if ( pthread_create(&((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread, NULL,
                              (void *(*) (void *)) sim_elm327_activity_monitor_daemon,
                              (void *)elm327) != 0 ) {
            log_msg(LOG_ERROR, "thread creation error (activity monitor)");
            exit(EXIT_FAILURE);
        }
    }
}

void sim_elm327_debug(final SimELM327 * elm327) {
    printf("SimELM327: {\n");
    printf("    ecus %p (list: %p, size: %d): {\n", elm327->ecus, LIST_SIM_ECU(elm327->ecus)->list, LIST_SIM_ECU(elm327->ecus)->size);
    for(unsigned i = 0; i < LIST_SIM_ECU(elm327->ecus)->size; i++) {
        SimECU * sim_ecu = LIST_SIM_ECU(elm327->ecus)->list[i];
        SimECUGenerator * generator = sim_ecu->generator;
        printf("        ecu: %p {\n", sim_ecu);
        printf("            address: %02hhX\n", sim_ecu->address);
        printf("            generator: %p {\n", sim_ecu->generator);
        printf("                context: %p\n", generator->context);
        printf("                type: %p %s\n", generator->type, generator->type);
        printf("                sim_ecu_generator_response: %p\n", generator->response);
        printf("            }\n");
        printf("        }\n");
    }
    printf("    }\n");
    printf("}\n");
}
void sim_elm327_set_baud_rate_divisor_timeout(final SimELM327 * elm327, final int timeout) {
    elm327->baud_rate_timeout_msec = timeout * 5;
    if ( timeout == 0 ) {
        elm327->baud_rate_timeout_msec = 256 * 5;
    }
}
/**
 * Init an emulation loading settings from nvm
 */
void sim_elm327_init_from_nvm(SimELM327* elm327, final SIM_ELM327_INIT_TYPE type) {
    assert(elm327 != null);
    if (elm327->detached && elm327->eol != null) {
        free(elm327->eol);
        free(elm327->dev_identifier);
        free(elm327->dev_description);
        free(elm327->receive_address);
        elm327->receive_address = null;
        ad_buffer_free(elm327->obd_buffer);
        ad_buffer_free(elm327->custom_header);
        ad_buffer_free(elm327->can.mask);
        ad_buffer_free(elm327->can.filter);
        if (type == SIM_ELM327_INIT_TYPE_POWER_OFF) {
            ad_buffer_free(elm327->nvm.programmable_parameters);
            ad_buffer_free(elm327->nvm.programmable_parameters_pending);
            ad_buffer_free(elm327->nvm.programmable_parameters_states);
            ad_buffer_free(elm327->programmable_parameters_defaults);
            ad_buffer_free(elm327->programmable_parameters_pending_load_type);
        }
    }
    elm327->nvm.user_memory = 0;

    if ( type == SIM_ELM327_INIT_TYPE_POWER_OFF || type == SIM_ELM327_INIT_TYPE_RESET ) {
        elm327->iso.bus_init_start = 0;
        elm327->iso.bus_initialized = false;
    }
    if ( type == SIM_ELM327_INIT_TYPE_POWER_OFF ) {
        elm327->nvm.programmable_parameters = ad_buffer_new();
        elm327->nvm.programmable_parameters_states = ad_buffer_new();
        elm327->nvm.programmable_parameters_pending = ad_buffer_new();
        elm327->programmable_parameters_pending_load_type = ad_buffer_new();
        elm327->programmable_parameters_defaults = ad_buffer_new();  

        ad_buffer_ensure_capacity(elm327->programmable_parameters_defaults, SIM_ELM327_PPS_SZ);
        elm327->programmable_parameters_defaults->size = SIM_ELM327_PPS_SZ; 
        ad_buffer_initialise(elm327->programmable_parameters_defaults, 0x00);

        ad_buffer_ensure_capacity(elm327->programmable_parameters_pending_load_type, SIM_ELM327_PPS_SZ);
        elm327->programmable_parameters_pending_load_type->size = SIM_ELM327_PPS_SZ;
        ad_buffer_initialise(elm327->programmable_parameters_pending_load_type, SIM_ELM327_INIT_TYPE_IMMEDIATE);

        ad_buffer_ensure_capacity(elm327->nvm.programmable_parameters_states, SIM_ELM327_PPS_SZ);
        elm327->nvm.programmable_parameters_states->size = SIM_ELM327_PPS_SZ;
        SIM_ELM327_PPS_STATE(elm327,false)  

        ad_buffer_ensure_capacity(elm327->nvm.programmable_parameters, SIM_ELM327_PPS_SZ);
        elm327->nvm.programmable_parameters->size = SIM_ELM327_PPS_SZ;
        ad_buffer_initialise(elm327->nvm.programmable_parameters, 0x00);

        ad_buffer_ensure_capacity(elm327->nvm.programmable_parameters_pending, SIM_ELM327_PPS_SZ);
        elm327->nvm.programmable_parameters_pending->size = SIM_ELM327_PPS_SZ;
        ad_buffer_initialise(elm327->nvm.programmable_parameters_pending, 0x00);

        // Perform an AT MA command after powerup or reset
        elm327->programmable_parameters_defaults->buffer[0x00] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x00] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Printing of header bytes (AT H default setting)
        elm327->programmable_parameters_defaults->buffer[0x01] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x01] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Allow long messages (AT AL default setting)
        elm327->programmable_parameters_defaults->buffer[0x02] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x02] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // NO DATA timeout time (AT ST default setting) setting = value x 4.096 msec
        elm327->programmable_parameters_defaults->buffer[0x03] = 0x32;
        elm327->programmable_parameters_pending_load_type->buffer[0x03] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Default Adaptive Timing mode (AT AT setting)
        elm327->programmable_parameters_defaults->buffer[0x04] = 0x01;
        elm327->programmable_parameters_pending_load_type->buffer[0x04] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // OBD Source (Tester) Address. Not used for J1939 protocols.
        elm327->programmable_parameters_defaults->buffer[0x06] = 0xF1;
        elm327->programmable_parameters_pending_load_type->buffer[0x06] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Last Protocol to try during automatic searches
        elm327->programmable_parameters_defaults->buffer[0x07] = 0x09;
        elm327->programmable_parameters_pending_load_type->buffer[0x07] = SIM_ELM327_INIT_TYPE_IMMEDIATE;
        // Character echo (AT E default setting)
        elm327->programmable_parameters_defaults->buffer[0x09] = 0x00;
        elm327->programmable_parameters_pending_load_type->buffer[0x09] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Linefeed Character
        elm327->programmable_parameters_defaults->buffer[0x0A] = 0x0A;
        elm327->programmable_parameters_pending_load_type->buffer[0x0A] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // RS232 baud rate divisor when pin 6 is high (logic 1) baud rate (in kbps) = 4000 ÷ (PP 0C value)
        elm327->programmable_parameters_defaults->buffer[0x0C] = 0x68;
        elm327->programmable_parameters_pending_load_type->buffer[0x0C] = SIM_ELM327_INIT_TYPE_POWER_OFF;
        // Carriage Return Character
        elm327->programmable_parameters_defaults->buffer[0x0D] = 0x0D;
        elm327->programmable_parameters_pending_load_type->buffer[0x0D] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Power Control options
        elm327->programmable_parameters_defaults->buffer[0x0E] = 0x9A;
        elm327->programmable_parameters_pending_load_type->buffer[0x0E] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Activity Monitor options
        elm327->programmable_parameters_defaults->buffer[0x0F] = 0xD5;
        elm327->programmable_parameters_pending_load_type->buffer[0x0F] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // J1850 voltage settling time setting (in msec) = (PP 10 value) x 4.096
        elm327->programmable_parameters_defaults->buffer[0x10] = 0x0D;
        elm327->programmable_parameters_pending_load_type->buffer[0x10] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // J1850 Break Signal monitor enable (reports BUS ERROR if break signal duration limits are exceeded)
        elm327->programmable_parameters_defaults->buffer[0x11] = 0x00;
        elm327->programmable_parameters_pending_load_type->buffer[0x11] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // J1850 Volts (pin 3) output polarity
        elm327->programmable_parameters_defaults->buffer[0x12] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x12] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Time delay added between protocols 1 & 2 during a search setting (in msec) = 150 + (PP 13 value) x 4.096
        elm327->programmable_parameters_defaults->buffer[0x13] = 0x55;
        elm327->programmable_parameters_pending_load_type->buffer[0x13] = SIM_ELM327_INIT_TYPE_IMMEDIATE;
        // ISO/KWP final stop bit width (provides P4 interbyte time) setting (in μsec) = 98 + (PP 14 value) x 64
        elm327->programmable_parameters_defaults->buffer[0x14] = 0x50;
        elm327->programmable_parameters_pending_load_type->buffer[0x14] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // ISO/KWP maximum inter-byte time (P1), and also used for the minimum inter-message time (P2).
        elm327->programmable_parameters_defaults->buffer[0x15] = 0x0A;
        elm327->programmable_parameters_pending_load_type->buffer[0x15] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Default ISO/KWP baud rate (AT IB default setting)
        elm327->programmable_parameters_defaults->buffer[0x16] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x16] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // ISO/KWP wakeup message rate (AT SW default setting)
        elm327->programmable_parameters_defaults->buffer[0x17] = 0x92;
        elm327->programmable_parameters_pending_load_type->buffer[0x17] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // ISO/KWP delay before a fast init, if a slow init has taken place setting (in msec) = 1000 + (PP 18 value) x 20.48
        elm327->programmable_parameters_defaults->buffer[0x18] = 0x31;
        elm327->programmable_parameters_pending_load_type->buffer[0x18] = SIM_ELM327_INIT_TYPE_IMMEDIATE;
        // ISO/KWP delay before a slow init, if a fast init has taken place setting (in msec) = 1000 + (PP 19 value) x 20.48
        elm327->programmable_parameters_defaults->buffer[0x19] = 0x31;
        elm327->programmable_parameters_pending_load_type->buffer[0x19] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Protocol 5 fast initiation active time (Tini L ) setting (in msec) = (PP 1A value) x 2.5
        elm327->programmable_parameters_defaults->buffer[0x1A] = 0x0A;
        elm327->programmable_parameters_pending_load_type->buffer[0x1A] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Protocol 5 fast initiation passive time (Tini H ) setting (in msec) = (PP 1B value) x 2.5
        elm327->programmable_parameters_defaults->buffer[0x1B] = 0x0A;
        elm327->programmable_parameters_pending_load_type->buffer[0x1B] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // ISO/KWP outputs used for initiation (b7 to b2 are not used)
        elm327->programmable_parameters_defaults->buffer[0x1C] = 0x03;
        elm327->programmable_parameters_pending_load_type->buffer[0x1C] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // ISO/KWP P3 time (delay before sending requests) Ave time (in msec) = (PP 1D value - 0.5) x 4.096
        elm327->programmable_parameters_defaults->buffer[0x1D] = 0x0F;
        elm327->programmable_parameters_pending_load_type->buffer[0x1D] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // ISO/KWP K line minimum quiet time before an init can begin (W5) setting (in msec) = (PP 1E value) x 4.096
        elm327->programmable_parameters_defaults->buffer[0x1E] = 0x4A;
        elm327->programmable_parameters_pending_load_type->buffer[0x1E] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Default CAN Silent Monitoring setting (for AT CSM)
        elm327->programmable_parameters_defaults->buffer[0x21] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x21] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // CAN auto formatting (AT CAF default setting)
        elm327->programmable_parameters_defaults->buffer[0x24] = 0x00;
        elm327->programmable_parameters_pending_load_type->buffer[0x24] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // CAN auto flow control (AT CFC default setting)
        elm327->programmable_parameters_defaults->buffer[0x25] = 0x00;
        elm327->programmable_parameters_pending_load_type->buffer[0x25] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // CAN filler byte (used to pad out messages)
        elm327->programmable_parameters_defaults->buffer[0x26] = 0x00;
        elm327->programmable_parameters_pending_load_type->buffer[0x26] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // CAN Filter settings (controls CAN sends while searching)
        elm327->programmable_parameters_defaults->buffer[0x28] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x28] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Printing of the CAN data length (DLC) when printing header bytes (AT D0/D1 default setting)
        elm327->programmable_parameters_defaults->buffer[0x29] = 0xFF;
        elm327->programmable_parameters_pending_load_type->buffer[0x29] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // CAN Error Checking (applies to protocols 6 to C)
        elm327->programmable_parameters_defaults->buffer[0x2A] = 0x3C;
        elm327->programmable_parameters_pending_load_type->buffer[0x2A] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET | SIM_ELM327_INIT_TYPE_DEFAULTS;
        // Protocol A (SAE J1939) CAN baud rate divisor baud rate (in kbps) = 500 ÷ (PP 2B value)
        elm327->programmable_parameters_defaults->buffer[0x2B] = 0x02;
        elm327->programmable_parameters_pending_load_type->buffer[0x2B] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Protocol B (USER1) CAN options.
        elm327->programmable_parameters_defaults->buffer[0x2C] = 0xE0;
        elm327->programmable_parameters_pending_load_type->buffer[0x2C] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Protocol B (USER1) baud rate divisor. See PP 2B for a description.
        elm327->programmable_parameters_defaults->buffer[0x2D] = 0x04;
        elm327->programmable_parameters_pending_load_type->buffer[0x2D] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Protocol C (USER2) CAN options. See PP 2C for a description.
        elm327->programmable_parameters_defaults->buffer[0x2E] = 0x80;
        elm327->programmable_parameters_pending_load_type->buffer[0x2E] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        // Protocol C (USER2) baud rate divisor. See PP 2B for a description.
        elm327->programmable_parameters_defaults->buffer[0x2F] = 0x0A;
        elm327->programmable_parameters_pending_load_type->buffer[0x2F] = SIM_ELM327_INIT_TYPE_POWER_OFF | SIM_ELM327_INIT_TYPE_RESET;
        
        memcpy( 
                elm327->nvm.programmable_parameters->buffer,
                elm327->programmable_parameters_defaults->buffer,
                elm327->programmable_parameters_defaults->size
        );
        memcpy( 
                elm327->nvm.programmable_parameters_pending->buffer,
                elm327->programmable_parameters_defaults->buffer,
                elm327->programmable_parameters_defaults->size
        );
    }
    elm327->obd_buffer = ad_buffer_new();
    ad_buffer_ensure_capacity(elm327->obd_buffer,12);
    if ( ((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread_launched ) {
        pthread_cancel(((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread);
        ((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread_launched = false;
    }
    elm327->activity_monitor_count = 0x00;
    int secs = bitRetrieve(SIM_ELM327_PP_GET(elm327,0x0F), 4) ? 150 : 30;
    elm327->activity_monitor_timeout = (secs / 0.65536) - 1;
    elm327->receive_address = null;
    elm327->device_location = null;
    elm327->vehicle_response_timeout = SIM_ELM327_PP_GET(elm327,0x03) * 4;
    elm327->vehicle_response_timeout_adaptive = true;
    elm327->isMemoryEnabled = true;
    elm327->nvm.protocol = elm327->default_protocol;
    elm327->nvm.protocol_is_auto = true;
    if (!elm327->detached) {
        sim_elm327_non_volatile_memory_load(elm327, type);
    }
    asprintf(&elm327->eol,"%c%c", SIM_ELM327_PP_GET(elm327,0x0D), SIM_ELM327_PP_GET(elm327,0x0A));
    elm327->protocolRunning = elm327->nvm.protocol;
    elm327->printing_of_spaces = true;
    elm327->dev_identifier = strdup("dev identifier");
    elm327->dev_description = strdup("dev description");    
    elm327->protocol_is_auto_running = elm327->nvm.protocol_is_auto;
    elm327->voltageFactory = (rand() / (1.0 * RAND_MAX)) * 20;
    elm327->voltage = elm327->voltageFactory;
    elm327->baud_rate = (4000.0 / SIM_ELM327_PP_GET(elm327,0x0C)) * 1000;
    sim_elm327_set_baud_rate_divisor_timeout(elm327, SIM_ELM327_PP_GET(elm327,0x0C));
    elm327->responses = true; 
    elm327->printing_of_headers = SIM_ELM327_PP_GET(elm327,0x01) == 0x00;
    elm327->echo = SIM_ELM327_PP_GET(elm327,0x09) == 0x00;
    elm327->testerAddress = SIM_ELM327_PP_GET(elm327,0x06);
    elm327->can.mask = ad_buffer_new();
    elm327->can.filter = ad_buffer_new();
    elm327->can.priority_29bits = ELM327_CAN_28_BITS_DEFAULT_PRIO;
    elm327->can.auto_format = SIM_ELM327_PP_GET(elm327,0x24) == 0x00;
    elm327->can.extended_addressing = false;
    elm327->can.timeout_multiplier = 1;
    elm327->can.display_dlc = SIM_ELM327_PP_GET(elm327, 0x29) == 0x00;
    elm327->custom_header = ad_buffer_new();
    if (!elm327->detached) {
        sim_elm327_start_activity_monitor(elm327);
    }
}
void sim_elm327_ignition_set(SimELM327* elm327, bool state) {
    elm327->ignitionState = state;
}
static SimELM327* sim_elm327_new_with_mode(bool detached) {
    final SimELM327* elm327 = (SimELM327*)calloc(1, sizeof(SimELM327));
    elm327->detached = detached;
    sim_init_with_defaults((Sim*)elm327);
    elm327->type = strdup("elm327");
    elm327->device_type = SimELM327_DEVICE_TYPE_UNSET;
    SimELM327Implementation * impl = (SimELM327Implementation*)calloc(1, sizeof(SimELM327Implementation));
    elm327->implementation = (SimImplementation*)impl;
    elm327->default_protocol = ELM327_PROTO_ISO_15765_4_CAN_1;
    elm327->ignitionState = true;
    elm327->socketcan = null;
    elm327->socketcan_iface = null;
    impl->handle = ad_object_handle_t_new();
    impl->server_handle = ad_object_handle_t_new();
    impl->loop_thread = null;
    impl->loop_ready = false;
    impl->timeout_ms = SERIAL_DEFAULT_TIMEOUT;
    impl->activity_monitor_thread_launched = false;
    sim_elm327_init_from_nvm(elm327, SIM_ELM327_INIT_TYPE_POWER_OFF);
    pthread_mutex_init(&impl->bus_lock, null);
    return elm327;
}

SimELM327* sim_elm327_new() {
    return sim_elm327_new_with_mode(false);
}

SimELM327* sim_elm327_new_detached() {
    return sim_elm327_new_with_mode(true);
}

/* Detached simulators have no device, worker threads or persistent NVM. */
void sim_elm327_destroy_detached(SimELM327 *elm327) {
    if (elm327 == null) return;
    assert(elm327->detached);
    SimELM327Implementation *impl = (SimELM327Implementation *)elm327->implementation;
    for (int i = 0; i < elm327->ecus->size; i++) {
        SimECU *ecu = elm327->ecus->list[i];
        SimECUGenerator *generator = ecu->generator;
        if (generator != null) {
            /* Detached instances start with the built-in random generator. */
            free(generator->context);
            free(generator->state);
            free(generator->type);
            ehh_free(generator->onSignalReceived);
            free(generator);
        }
        sim_elm327_clear_ecu_conversations(ecu);
    }
    ad_list_SimECU_free(elm327->ecus);
    ad_object_handle_t_free(impl->handle);
    ad_object_handle_t_free(impl->server_handle);
    pthread_mutex_destroy(&impl->bus_lock);
    free(impl);
    free(elm327->type);
    free(elm327->eol);
    free(elm327->dev_description);
    free(elm327->dev_identifier);
    free(elm327->receive_address);
    free(elm327->socketcan_iface);
    free(elm327->previous_request);
    ad_buffer_free(elm327->response_capture);
    ad_buffer_free(elm327->custom_header);
    ad_buffer_free(elm327->obd_buffer);
    ad_buffer_free(elm327->can.mask);
    ad_buffer_free(elm327->can.filter);
    ad_buffer_free(elm327->nvm.programmable_parameters);
    ad_buffer_free(elm327->nvm.programmable_parameters_pending);
    ad_buffer_free(elm327->nvm.programmable_parameters_states);
    ad_buffer_free(elm327->programmable_parameters_defaults);
    ad_buffer_free(elm327->programmable_parameters_pending_load_type);
    free(elm327);
}
void sim_elm327_destroy(SimELM327 * elm327) {
    pthread_cancel(((SimELM327Implementation*)elm327->implementation)->activity_monitor_thread);
    THREAD_CANCEL(((SimELM327Implementation*)elm327->implementation)->loop_thread);
    free(((SimELM327Implementation*)elm327->implementation)->loop_thread);
    ((SimELM327Implementation*)elm327->implementation)->loop_thread = null;
    ((SimELM327Implementation*)elm327->implementation)->loop_ready = false;
    free(((SimELM327Implementation*)elm327->implementation));
    free(elm327->eol);
    free(elm327->dev_description);
    free(elm327->dev_identifier);
    free(elm327->device_location);
    free(elm327->receive_address);
    ad_buffer_free(elm327->custom_header);
    ad_buffer_free(elm327->obd_buffer);
    ad_buffer_free(elm327->can.mask);
    ad_buffer_free(elm327->can.filter);
    ad_buffer_free(elm327->nvm.programmable_parameters);
    ad_buffer_free(elm327->nvm.programmable_parameters_pending);
    ad_buffer_free(elm327->nvm.programmable_parameters_states);
    ad_buffer_free(elm327->programmable_parameters_defaults);
    free(elm327);
}
void sim_elm327_loop_as_daemon(SimELM327 * elm327) {
    THREAD_CANCEL(((SimELM327Implementation*)elm327->implementation)->loop_thread);
    ((SimELM327Implementation*)elm327->implementation)->loop_thread = (pthread_t*)malloc(sizeof(pthread_t));
    if ( pthread_create(((SimELM327Implementation*)elm327->implementation)->loop_thread, NULL,
                          (void *(*) (void *)) sim_elm327_loop, (void *)elm327) != 0 ) {
        log_msg(LOG_ERROR, "thread creation error");
        free(((SimELM327Implementation*)elm327->implementation)->loop_thread);
        ((SimELM327Implementation*)elm327->implementation)->loop_thread = null;
        exit(EXIT_FAILURE);
    }
}
bool sim_elm327_loop_daemon_wait_ready(SimELM327 *sim) {
    return sim_loop_daemon_wait_ready(&((SimELM327Implementation*)sim->implementation)->loop_ready);
}

bool sim_elm327_receive(SimELM327 * elm327, final Buffer * buffer, int timeout) {
    if (elm327->detached) return false;
    if ( sim_read((Sim*)elm327, timeout, buffer) == AD_SIM_IO_RET_ERROR ) {
        return false;
    }
    ad_buffer_ensure_termination(buffer);
    return true;
}
bool sim_elm327_reply(SimELM327 * elm327, char * ad_serial_request, char * ad_serial_response, final bool isGeneric, final bool omitPrompt) {
    char * response;
    if ( isGeneric ) {
        asprintf(&response,"%s%s%s%s%s",
            elm327->echo ? ad_serial_request : "", elm327->echo ? elm327->eol : "", 
            ad_serial_response,
            omitPrompt ? "" : elm327->eol,
            omitPrompt ? "" : SerialResponseStr[SERIAL_RESPONSE_PROMPT-SerialResponseOffset]
        );
    } else {
        asprintf(&response,"%s%s", ad_serial_response, elm327->eol);
    }
    if (elm327->detached) {
        if (elm327->response_capture != null) {
            ad_buffer_append_bytes(elm327->response_capture, (byte *)response, strlen(response));
        }
        free(response);
        return true;
    }
    sim_prevent_read_himself((Sim*)elm327);
    log_msg(LOG_DEBUG, "sending back %s", ascii_escape_breaking_chars(response));

    int bytes_written = sim_write((Sim*)elm327, ((SimELM327Implementation*)elm327->implementation)->timeout_ms, (byte*)response, strlen(response));
    free(response);
    if ( bytes_written == -1 ) {
        return false;
    }
    log_msg(LOG_DEBUG, "Written %d bytes", bytes_written);
    return true;
}
bool sim_elm327_command_and_protocol_interpreter(SimELM327 * elm327, char* ad_serial_request, bool preventWrite, bool * modifyNvm) {
    assert(ad_serial_request != null);
    char * ad_serial_request_escaped = ascii_escape_breaking_chars(ad_serial_request);
    log_msg(LOG_DEBUG, "interpreting '%s' (len: %d)", ad_serial_request_escaped, strlen(ad_serial_request));
    free(ad_serial_request_escaped);
    char * command_reduced = ad_serial_at_reduce(ad_serial_request);
    int last_index;
    bool commandReconized = false;
    
    #define AT_PARSE(atpart) (command_reduced != null && strcasebeginwith(command_reduced, atpart) && ((last_index = strlen(atpart)) >= 0))
    #define AT_DATA_START command_reduced+last_index
    #define SIM_ELM327_REPLY(isGeneric, ...) SIM_ELM327_REPLY_FULL(isGeneric, false, __VA_ARGS__)
    #define SIM_ELM327_REPLY_FULL(isGeneric, omitPrompt, ...) \
        if ( ! preventWrite ) { \
            char *ad_serial_response; \
            asprintf(&ad_serial_response, __VA_ARGS__); \
            if ( ! sim_elm327_reply(elm327, ad_serial_request, ad_serial_response, isGeneric, omitPrompt) ) { \
                char * ad_serial_request_str = ascii_escape_breaking_chars(ad_serial_request); \
                char * ad_serial_response_str = ascii_escape_breaking_chars(ad_serial_response); \
                log_msg(LOG_ERROR, "Error while trying to reply to the command '%s' by '%s'", \
                    ad_serial_request_str, \
                    ad_serial_response_str \
                ); \
                free(ad_serial_request_str); \
                free(ad_serial_response_str); \
                exit(1); \
            } \
            free(ad_serial_response); \
        } \
        commandReconized = true;
    #define SIM_ELM327_REPLY_GENERIC(...) \
        SIM_ELM327_REPLY(true, __VA_ARGS__)
    #define SIM_ELM327_REPLY_OK() \
        SIM_ELM327_REPLY_GENERIC("%s", SerialResponseStr[SERIAL_RESPONSE_OK-SerialResponseOffset]);
    #define SIM_ELM327_ATI "ELM327 v2.1"
    #define SIM_ELM327_REPLY_ATI() \
        SIM_ELM327_REPLY_GENERIC(SIM_ELM327_ATI);
    #define SIM_ELM327_SIGNAL_NVM_CHANGE() *modifyNvm = true;

    int isOnlyCarriageReturn = -1;
    for(int i = 0; i < strlen(ad_serial_request); i++) {
        if ( isOnlyCarriageReturn == -1 ) {
            isOnlyCarriageReturn = ad_serial_request[i] == '\r';
        } else {
            isOnlyCarriageReturn &= ad_serial_request[i] == '\r';
        }
    }
    if ( isOnlyCarriageReturn == 1 ) {
        if ( elm327->previous_request == null ) {
            SIM_ELM327_REPLY(true, "");
            free(ad_serial_request);
            free(command_reduced);
            return true;
        } else {
            free(ad_serial_request);
            ad_serial_request = strdup(elm327->previous_request);
            free(command_reduced);
            command_reduced = ad_serial_at_reduce(ad_serial_request);
        }
    } else {
        free(elm327->previous_request);
        elm327->previous_request = strdup(ad_serial_request);
    }
    if AT_PARSE("al") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("amc") {
        SIM_ELM327_REPLY_GENERIC("%02x", elm327->activity_monitor_count);
    } else if AT_PARSE("amt") {
        if ( sscanf(AT_DATA_START, "%02x", &elm327->activity_monitor_timeout) == 1 ) {
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("cea") {
        if ( sscanf(AT_DATA_START,"%02hhx", &elm327->can.extended_addressing_target_address) == 1 ) {
            elm327->can.extended_addressing = true;
        } else {
            elm327->can.extended_addressing = false;
        }
        SIM_ELM327_REPLY_OK();   
    } else if AT_PARSE("ctm1") {
        elm327->can.timeout_multiplier = 1;
    } else if AT_PARSE("ctm5") {
        elm327->can.timeout_multiplier = 5;     
    } else if AT_PARSE("dm1") {
        if ( 0xA <= elm327->protocolRunning && elm327->protocolRunning <= 0xC ) {
            SIM_ELM327_REPLY_OK();
        }  
    } else if AT_PARSE("dpn") {
        SIM_ELM327_REPLY_GENERIC("%s%01x", elm327->protocol_is_auto_running ? "A" : "", elm327->protocolRunning);
    } else if AT_PARSE("dp") {
        SIM_ELM327_REPLY_GENERIC("%s%s",elm327->protocol_is_auto_running ? "Auto, " : "", elm327_protocol_to_string(elm327->protocolRunning));
    } else if AT_PARSE("d0") {
        elm327->can.display_dlc = false;
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("d1") {
        elm327->can.display_dlc = true;
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("d") {
        log_msg(LOG_INFO, "Reset to defaults");
        sim_elm327_init_from_nvm(elm327, SIM_ELM327_INIT_TYPE_DEFAULTS);
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("e") {
        int echo_rv;
        if ( sscanf(AT_DATA_START, "%d", &echo_rv) == 1 ) {
            if ( echo_rv == 0 || echo_rv == 1 ) {
                bool echo = echo_rv == 0 ? false : true;
                log_msg(LOG_INFO, "Set echo %s", echo ? "on" : "off");
                elm327->echo = echo;
                SIM_ELM327_REPLY_OK();
            }
        }
    } else if AT_PARSE("fe") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("fc") {
        SIM_ELM327_REPLY_OK();                         
    } else if AT_PARSE("ib10") {
        elm327->baud_rate = 10400;
        SIM_ELM327_REPLY_OK();                            
    } else if AT_PARSE("ib48") {
        elm327->baud_rate = 4800;
        SIM_ELM327_REPLY_OK();                            
    } else if AT_PARSE("ib96") {
        elm327->baud_rate = 9600;
        SIM_ELM327_REPLY_OK(); 
    } else if AT_PARSE("ifr") {
        SIM_ELM327_REPLY_OK();                     
    } else if AT_PARSE("ign") {
        SIM_ELM327_REPLY_GENERIC(elm327->ignitionState?"ON":"OFF");
    } else if AT_PARSE("iia") {
        byte value;
        if ( sscanf(AT_DATA_START, "%02hhX", &value) == 1 ) {
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("i") {
        SIM_ELM327_REPLY_ATI();
    } else if AT_PARSE("je") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("l") {
        int lfe_rv;
        if ( sscanf(AT_DATA_START, "%d", &lfe_rv) == 1 ) {
            if ( lfe_rv == 0 || lfe_rv == 1 ) {
                bool lfe = lfe_rv == 0 ? false : true;
                log_msg(LOG_INFO, "Set linefeeds %s", lfe ? "enabled" : "disabled");
                if ( lfe ) {
                    asprintf(&elm327->eol,"%c%c", SIM_ELM327_PP_GET(elm327,0x0D), SIM_ELM327_PP_GET(elm327,0x0A));
                } else {
                    asprintf(&elm327->eol,"%c", SIM_ELM327_PP_GET(elm327,0x0D));
                }
                SIM_ELM327_REPLY_OK();
            }
        }
    } else if AT_PARSE("nl") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("pb") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("sw") {
        byte value;
        if ( sscanf(AT_DATA_START, "%02hhX", &value) == 1 ) {
            SIM_ELM327_REPLY_OK();
        }
    } else if ( AT_PARSE("v0") || AT_PARSE("v1") ) {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("wm") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("z") {
        sim_elm327_init_from_nvm(elm327, SIM_ELM327_INIT_TYPE_POWER_OFF);
        SIM_ELM327_REPLY_ATI();
    } else if AT_PARSE("rv") {
        double voltage = elm327->voltage;
        locale_t locale = newlocale(LC_NUMERIC_MASK, "C", NULL);
        locale_t old = uselocale(locale);

        char *s;
        asprintf(&s, "%.1fV", voltage);

        uselocale(old);
        freelocale(locale);
        SIM_ELM327_REPLY_GENERIC("%s", s);
        free(s);
    } else if AT_PARSE("rtr") {
        SIM_ELM327_REPLY_OK();                                
    } else if AT_PARSE("rd") {
        SIM_ELM327_REPLY_GENERIC("%02X", elm327->nvm.user_memory);
    } else if AT_PARSE("r") {
        int value;
        if ( sscanf(AT_DATA_START, "%d", &value) == 1 ) {
            elm327->responses = value;
            SIM_ELM327_REPLY_OK();                                            
        }   
    } else if AT_PARSE("cv0000") {
        elm327->voltage = elm327->voltageFactory;
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("cv") {
        int value;
        if ( sscanf(AT_DATA_START,"%d", &value) == 1 ) {
            elm327->voltage = value / 100.0;
            SIM_ELM327_REPLY_OK();                    
        }
    } else if AT_PARSE("pps") {
        char *totalRes = strdup("");
        for(int i = 0, j = 0; i < elm327->nvm.programmable_parameters_pending->size; i++, j=(j+1)%4) {
            char * res;
            asprintf(&res,"%02X:%02X %s%s",
                    i, 
                    elm327->nvm.programmable_parameters_pending->buffer[i],
                    elm327->nvm.programmable_parameters_states->buffer[i] ? "N" : "F",
                    j==3 ? "\n" : "    "
                );
            char *resCat;
            asprintf(&resCat,"%s%s",totalRes,res);
            free(res);
            free(totalRes);
            totalRes = resCat;
        }
        SIM_ELM327_REPLY_GENERIC("%s",totalRes);
        free(totalRes);
    } else if AT_PARSE("pp") {
        int parameter, value;
        char state[4];
        if ( sscanf(AT_DATA_START,"%02xsv%02x", &parameter,&value) == 2 ) {
            if ( parameter < elm327->nvm.programmable_parameters_pending->size ) {                        
                elm327->nvm.programmable_parameters_pending->buffer[parameter] = value;
                if ( elm327->programmable_parameters_pending_load_type->buffer[parameter] == SIM_ELM327_INIT_TYPE_IMMEDIATE ) {
                    elm327->nvm.programmable_parameters->buffer[parameter] = value;
                }
                SIM_ELM327_REPLY_OK();                    
            }
        } else if ( sscanf(AT_DATA_START,"%02x%3s", &parameter, state) == 2 ) {
            bool stateBool = strcasecmp(state,"on") == 0;
            if ( parameter == 0xFF ) {
                SIM_ELM327_PPS_STATE(elm327,stateBool)
                SIM_ELM327_REPLY_OK();                    
            } else {
                if ( parameter < elm327->nvm.programmable_parameters_states->size ) {                        
                    elm327->nvm.programmable_parameters_states->buffer[parameter] = stateBool;
                    SIM_ELM327_REPLY_OK();                    
                }
            }
        }
        SIM_ELM327_SIGNAL_NVM_CHANGE();
    } else if AT_PARSE("bd") {
        #ifdef EMULATE_ELM327_v1_5
            bool hasSpaces = true;
        #else
            bool hasSpaces = elm327->printing_of_spaces;
        #endif
        int sz = elm327->obd_buffer->size;
        elm327->obd_buffer->size = elm327->obd_buffer->size_allocated;
        char * obd_buffer_str = elm_ascii_from_bin(hasSpaces,elm327->obd_buffer);
        SIM_ELM327_REPLY_GENERIC("%02x%s%s", sz, hasSpaces ? " " : "", obd_buffer_str);
        free(obd_buffer_str);
        elm327->obd_buffer->size = sz;
    } else if AT_PARSE("brd") {
        int baud_rate_divisor = 0;
        sscanf(AT_DATA_START,"%02hhx", (unsigned char*)&baud_rate_divisor);
        if ( 0 < baud_rate_divisor ) {
            final int previous_baud_rate = elm327->baud_rate;
            elm327->baud_rate = (4000.0 / baud_rate_divisor) * 1000;
            SIM_ELM327_REPLY(false, "%s", SerialResponseStr[SERIAL_RESPONSE_OK-SerialResponseOffset]);
            if (!elm327->detached) usleep(elm327->baud_rate_timeout_msec * 1000);
            SIM_ELM327_REPLY(false, "%s", SIM_ELM327_ATI);
            final Buffer * recv = ad_buffer_new();
            ad_buffer_ensure_capacity(recv, 50);
            if ( sim_elm327_receive(elm327, recv, elm327->baud_rate_timeout_msec) ) {
                if ( recv->buffer[0] == '\r' ) {
                    SIM_ELM327_REPLY(false, "%s", SerialResponseStr[SERIAL_RESPONSE_OK-SerialResponseOffset]);
                } else {
                    elm327->baud_rate = previous_baud_rate;
                    SIM_ELM327_REPLY_GENERIC("%s", "");
                }
            }
            ad_buffer_free(recv);
        }
    } else if AT_PARSE("bi") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("brt") {
        int value;
        sscanf(AT_DATA_START,"%02hhx", (unsigned char*)&value);
        sim_elm327_set_baud_rate_divisor_timeout(elm327, value);
        SIM_ELM327_REPLY_OK();                    
    } else if AT_PARSE("ar") {
        AD_PTR_FREE(elm327->receive_address);
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("cp") {
        sscanf(AT_DATA_START,"%02hhx",&elm327->can.priority_29bits);
        SIM_ELM327_REPLY_OK();        
    } else if AT_PARSE("st") {
        byte tm;
        if ( sscanf(AT_DATA_START,"%02hhx",&tm) == 1 ) {
            elm327->vehicle_response_timeout = (tm == 0 ? SIM_ELM327_PP_GET(elm327,0x03) : tm) * 4;
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("at") {
        int value;
        if ( sscanf(AT_DATA_START,"%d",&value) == 1 ) {        
            elm327->vehicle_response_timeout_adaptive = value != 0;
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("ss") {
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("pc") {
        SIM_ELM327_REPLY_OK();            
    } else if AT_PARSE("sh") {
        char header[9];
        if ( sscanf(AT_DATA_START,"%8s",header) == 1 ||
             sscanf(AT_DATA_START,"%6s",header) == 1 ||
             sscanf(AT_DATA_START,"%3s",header) == 1
             ) {
            if ( strlen(header) == 3 ) {
                char *tmp;
                asprintf(&tmp,"0%s", header);
                strcpy(header,tmp);
                free(tmp);
            }

            ad_buffer_recycle(elm327->custom_header);
            elm_ascii_to_bin_internal(false, elm327->custom_header, header, header + strlen(header));
            SIM_ELM327_REPLY_OK();        
        }
    } else if ( AT_PARSE("sr") || AT_PARSE("ra") ) {
        byte * b = (byte*)malloc(sizeof(byte));
        if ( sscanf(AT_DATA_START,"%02hhX", b) == 0 ) {
            b = null;
        }
        elm327->receive_address = b;
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("sd") {
        if ( sscanf(AT_DATA_START, "%02hhX", &elm327->nvm.user_memory) == 1 ) {
            SIM_ELM327_REPLY_OK();
            SIM_ELM327_SIGNAL_NVM_CHANGE();
        }
    } else if AT_PARSE("m") {
        int enabled = 0;
        if ( sscanf(AT_DATA_START,"%d", &enabled) == 1 ) {
            if ( ! enabled && !elm327->detached ) {
                sim_elm327_non_volatile_wipe_out();
            }
            SIM_ELM327_REPLY_OK();                    
        }
        elm327->isMemoryEnabled = enabled != 0;
    } else if AT_PARSE("ta") {
        sscanf(AT_DATA_START, "%02hhX", &elm327->testerAddress);
        SIM_ELM327_REPLY_OK();                    
    } else if AT_PARSE("sp") {
        short unsigned p;
        bool success = true;
        if ( sscanf(AT_DATA_START, "a%01hX", &p) == 1 ) {
            elm327->protocol_is_auto_running = true;
        } else if ( sscanf(AT_DATA_START, "%01hX", &p) == 1 ) {
            elm327->protocol_is_auto_running = false;
        } else {
            success = false;
        }
        if ( success ) {
            if ( p == ELM327_PROTO_AUTOMATIC ) {
                elm327->protocol_is_auto_running = true;
            }
            elm327->protocolRunning = p;
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("tp") {
        short unsigned p;
        bool success = true;
        if ( sscanf(AT_DATA_START, "a%01hX", &p) == 1 ) {
            elm327->protocol_is_auto_running = true;
        } else if ( sscanf(AT_DATA_START, "%01hX", &p) == 1 ) {
            elm327->protocol_is_auto_running = false;
        } else {
            success = false;
        }
        if ( success ) {
            elm327->protocolRunning = p;
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("s") {
        int printing_of_spaces_rv;
        if ( sscanf(AT_DATA_START, "%d", &printing_of_spaces_rv) == 1 ) {
            if ( printing_of_spaces_rv == 0 || printing_of_spaces_rv == 1 ) {
                bool printing_of_spaces = printing_of_spaces_rv == 0 ? false : true;
                elm327->printing_of_spaces = printing_of_spaces;
                SIM_ELM327_REPLY_OK();
            }
        }
    } else if AT_PARSE("h") {
        int printing_of_headers_rv;
        if ( sscanf(AT_DATA_START, "%d", &printing_of_headers_rv) == 1 ) {
            if ( printing_of_headers_rv == 0 || printing_of_headers_rv == 1 ) {
                bool printing_of_headers = printing_of_headers_rv == 0 ? false : true;
                elm327->printing_of_headers = printing_of_headers;
                SIM_ELM327_REPLY_OK();
            }
        }
    } else if AT_PARSE("@1") {
        SIM_ELM327_REPLY_GENERIC("%s", elm327->dev_description);
    } else if AT_PARSE("@2") {
        SIM_ELM327_REPLY_GENERIC("%s", elm327->dev_identifier);
    } else if AT_PARSE("@3") {
        if (elm327->detached) free(elm327->dev_identifier);
        elm327->dev_identifier = strdup(AT_DATA_START + strlen(" "));
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("ws") {
        sim_elm327_init_from_nvm(elm327, SIM_ELM327_INIT_TYPE_RESET);
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("lp") {
        sim_elm327_go_low_power();
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("caf") {
        int caf_rv;
        if ( sscanf(AT_DATA_START, "%d", &caf_rv) == 1 ) {
            if ( caf_rv == 0 || caf_rv == 1 ) {
                bool caf = caf_rv == 0 ? false : true;
                elm327->can.auto_format = caf;
                log_msg(LOG_INFO, "Can auto format %s", caf ? "enabled" : "disabled");
                SIM_ELM327_REPLY_OK();
            }
        }
    } else if AT_PARSE("kw") {
        char number;
        if ( sscanf(AT_DATA_START,"%c",&number) == 1 ) {
            if ( number == '0' || number == '1' ) {
                SIM_ELM327_REPLY_OK();                                
            } else {
                Buffer * b = ad_buffer_new_random(2);
                SIM_ELM327_REPLY_GENERIC("1:%02x 2:%02x",b->buffer[0],b->buffer[1]);
                ad_buffer_free(b);
            }                          
        }
    } else if AT_PARSE("cra") {
        char received_address[9];
        if ( sscanf(AT_DATA_START, "%3s", received_address) == 1 || 
             sscanf(AT_DATA_START, "%8s", received_address) == 1 ) {

            char mask[9];
            mask[strlen(received_address)] = 0;
            for(int i = 0; i < strlen(received_address); i++) {
                mask[i] = received_address[i] == 'x' ? '0' : 'F';
            }
            char *maskCmd;
            asprintf(&maskCmd,"atcm %s", mask);
            sim_elm327_command_and_protocol_interpreter(elm327, maskCmd, true, null);

            char filter[9];
            filter[strlen(received_address)] = 0;
            for(int i = 0; i < strlen(received_address); i++) {
                filter[i] = received_address[i] == 'x' ? '0' : received_address[i];
            }
            char *filterCmd;
            asprintf(&filterCmd,"atcf %s", filter);            
            sim_elm327_command_and_protocol_interpreter(elm327, filterCmd, true, null);
        } else {
            elm327->can.mask = ad_buffer_new();
            elm327->can.filter = ad_buffer_new();
        }        
        SIM_ELM327_REPLY_OK();
    } else if AT_PARSE("cm") {
        char mask[9];
        bool parsed = false;
        if ( sscanf(AT_DATA_START, "%3s", mask) == 1 ) {
            char * tmp;
            asprintf(&tmp,"0%s", mask);
            strcpy(mask,tmp);
            free(tmp);
            parsed = true;              
        } else if ( sscanf(AT_DATA_START, "%8s", mask) == 1 ) {
            parsed = true;                 
        }
        if ( parsed ) {
            elm327->can.mask = ad_buffer_from_ascii_hex(mask);
            SIM_ELM327_REPLY_OK();
        }
    } else if AT_PARSE("csm") {
        SIM_ELM327_REPLY_OK();                    
    } else if AT_PARSE("cfc") {
        SIM_ELM327_REPLY_OK();                    
    } else if AT_PARSE("cf") {
        char filter[9];
        bool parsed = false;
        if ( sscanf(AT_DATA_START, "%3s", filter) == 1 ) {
            char * tmp;
            asprintf(&tmp,"0%s", filter);
            strcpy(filter,tmp);free(tmp);   
            parsed = true;         
        } else if ( sscanf(AT_DATA_START, "%8s", filter) == 1 ) {
            parsed = true;                
        }
        if ( parsed) {
            elm327->can.filter = ad_buffer_from_ascii_hex(filter);
            SIM_ELM327_REPLY_OK();    
        }                    
    } else {
        if ( elm327->protocolRunning == ELM327_PROTO_AUTOMATIC ) {
            bool isHexRequest = true;
            sim_elm327_parse_request(elm327, ad_serial_request, &isHexRequest, null);
            if ( isHexRequest ) {
                elm327->protocolRunning = elm327->default_protocol;
            }
        }
        if ( elm327_protocol_is_can(elm327->protocolRunning) ) {
            if AT_PARSE("cs") {
                SIM_ELM327_REPLY_GENERIC("T:00 R:00 ")
            } else {
                char * response = sim_elm327_bus(elm327,ad_serial_request, null);
                if ( response != null ) {
                    SIM_ELM327_REPLY_GENERIC("%s", response);
                    free(response);
                }
            }
        } else {
            if ( 3 <= elm327->protocolRunning && elm327->protocolRunning <= 5 ) {
                if AT_PARSE("fi") {
                    SIM_ELM327_REPLY_FULL(true, true, "BUS INIT: ...");
                    if (!elm327->detached) usleep(SIM_ELM327_ISO_14230_BUT_INIT_FAST_MS * 1000);
                    SIM_ELM327_REPLY_FULL(false, true, "OK%s>", elm327->eol);
                    elm327->iso.bus_initialized = true;
                } else if AT_PARSE("si") {
                    SIM_ELM327_REPLY_FULL(true, true, "BUS INIT: ...");
                    if (!elm327->detached) usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
                    SIM_ELM327_REPLY_FULL(false, true, "OK%s>", elm327->eol);
                    elm327->iso.bus_initialized = true;
                } else {
                    char * response = sim_elm327_bus(elm327,ad_serial_request, null);
                    if ( response != null ) {
                        if ( elm327->protocol_is_auto_running ) {
                            SIM_ELM327_REPLY_FULL(true, false, "%s", response);
                        } else {
                            bool omit_prompt = ! elm327->iso.bus_initialized;
                            SIM_ELM327_REPLY_FULL(true, omit_prompt, "%s", response);
                            free(response);
                            if ( omit_prompt ) {
                                if (!elm327->detached) usleep(SIM_ELM327_ISO_BUS_INIT_SLOW_MS * 1000);
                                SIM_ELM327_REPLY_FULL(false, true, "OK");
                                elm327->iso.bus_initialized = true;
                                response = sim_elm327_bus(elm327,ad_serial_request, null);
                                assert(response != null);
                                SIM_ELM327_REPLY_FULL(false, true, "%s%s>", response, elm327->eol);
                            }
                        }
                    }                
                }
            } else {
                char * response = sim_elm327_bus(elm327,ad_serial_request, null);
                if ( response != null ) {
                    SIM_ELM327_REPLY_GENERIC("%s", response);
                    free(response);
                }
            }
        }
    }
    free(command_reduced);
    free(ad_serial_request);
    return commandReconized;
}

SimELM327_DEVICE_TYPE sim_elm327_device_type_from_str(char * str) {
    assert(str != null);
    if ( strcasecmp(str,"local") == 0 ) {
        return SimELM327_DEVICE_TYPE_LOCAL;
    }
    if ( strcasecmp(str,"network") == 0 ) {
        return SimELM327_DEVICE_TYPE_NETWORK;
    }
    if ( strcasecmp(str,"socket") == 0 ) {
        return SimELM327_DEVICE_TYPE_SOCKET;
    }
    return SimELM327_DEVICE_TYPE_UNSET;
}

typedef struct {
    SimELM327 *elm327;
    AdSocketCan *socketcan;
} SimELM327SocketCanThreadContext;

static void *sim_elm327_socketcan_thread(void *arg) {
    SimELM327SocketCanThreadContext *context = arg;
    SimELM327 *elm327 = context->elm327;
    AdSocketCan *socketcan = context->socketcan;

    while (elm327->socketcan == socketcan) {
        AdCanFrame can_frame;

        if (ad_socketcan_receive(socketcan, &can_frame) < 0) {
            if (errno == EINTR) {
                continue;
            }

            log_warn("SocketCAN receive failed: %s", strerror(errno));
            break;
        }

        Buffer *frame = ad_buffer_new();

        if (can_frame.extended) {
            ad_buffer_append_byte(frame, (can_frame.id >> 24) & 0xFF);
            ad_buffer_append_byte(frame, (can_frame.id >> 16) & 0xFF);
            ad_buffer_append_byte(frame, (can_frame.id >> 8) & 0xFF);
            ad_buffer_append_byte(frame, can_frame.id & 0xFF);
        } else {
            ad_buffer_append_byte(frame, (can_frame.id >> 8) & 0xFF);
            ad_buffer_append_byte(frame, can_frame.id & 0xFF);
        }

        ad_buffer_memcpy(frame, can_frame.data, can_frame.size);

        ad_list_Buffer *frames = ad_list_Buffer_new();
        ad_list_Buffer_append(frames, frame);

        sim_elm327_bus(elm327, null, frames);

        ad_list_Buffer_free(frames);
    }

    return null;
}
bool sim_elm327_socketcan_listen(SimELM327 *elm327, AdSocketCan *socketcan) {
    if (elm327 == null || socketcan == null) {
        return false;
    }

    SimELM327Implementation *impl =
        (SimELM327Implementation *)elm327->implementation;

    if (impl == null) {
        return false;
    }

    SimELM327SocketCanThreadContext *ctx =
        (SimELM327SocketCanThreadContext *)malloc(
            sizeof(SimELM327SocketCanThreadContext)
        );

    if (ctx == null) {
        log_warn("Failed to allocate SocketCAN thread context: %s",
                 strerror(errno));
        return false;
    }

    ctx->elm327 = elm327;
    ctx->socketcan = socketcan;

    int result = pthread_create(
        &impl->socketcan_thread,
        null,
        sim_elm327_socketcan_thread,
        ctx
    );

    if (result != 0) {
        free(ctx);
        log_warn("Failed to create SocketCAN thread: %s", strerror(result));
        return false;
    }

    return true;
}
void sim_elm327_loop(SimELM327 * elm327) {
    sim_elm327_init_from_nvm(elm327, SIM_ELM327_INIT_TYPE_POWER_OFF);

    SimELM327Implementation * impl = (SimELM327Implementation*)elm327->implementation;
    ad_object_handle_t_init(impl->server_handle);
    ad_object_handle_t_init(impl->handle);

    if ( elm327->device_type == SimELM327_DEVICE_TYPE_UNSET ) {
        elm327->device_type = SimELM327_DEVICE_TYPE_LOCAL;
    }
    if ( elm327->socketcan_iface != null ) {
        elm327->socketcan = ad_socketcan_open(elm327->socketcan_iface);
        if ( elm327->socketcan == null ) {
            log_msg(LOG_ERROR, "Failed to open socketcan interface %s (%s)", elm327->socketcan_iface, strerror(errno));
            return;
        }
    }
    if ( elm327->device_type == SimELM327_DEVICE_TYPE_NETWORK ) {
        int boundPort = -1;
        sock_t serverFD = network_tcp_start(&boundPort, ELM327_NETWORK_PORT, NETWORK_BACKLOG);
        if ( serverFD == SOCK_T_INVALID ) {
            log_msg(LOG_ERROR, "Failed to start server");
            perror("network_tcp_start");
            return;
        }
        assert(boundPort != -1);
        #ifdef OS_POSIX
            impl->server_handle->posix_handle = serverFD;
        #elif defined OS_WINDOWS
            impl->server_handle->win_socket = serverFD;
        #else
        #   warning unsupported OS
        #endif
        asprintf(&elm327->device_location, "0.0.0.0:%d", boundPort);
    } else if ( elm327->device_type == SimELM327_DEVICE_TYPE_LOCAL ) {
        #ifdef OS_WINDOWS
            #define MAX_ATTEMPTS 20
            char pipeName[256];
    
            HANDLE hPipe;
            int i;
            for (i = 0; i < MAX_ATTEMPTS; i++) {
                snprintf(pipeName, sizeof(pipeName), "\\\\.\\pipe\\" WINDOWS_SERIAL_EMU_PIPE_PREFIX "%d", i);
    
                // Création du pipe nommé
                hPipe = CreateNamedPipeA(
                    pipeName,             // Nom du pipe
                    PIPE_ACCESS_DUPLEX,    // Lecture/écriture
                    PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT, // Mode byte et bloquant
                    1,
                    1024,                  // Taille buffer sortie
                    1024,                  // Taille buffer entrée
                    0,                     // Timeout par défaut
                    NULL                   // Sécurité par défaut
                );
    
                if (hPipe != INVALID_HANDLE_VALUE) {
                    log_msg(LOG_INFO, "Pipe créé: %s", pipeName);
                    break;
                }
    
                DWORD err = GetLastError();
                if (err == ERROR_ACCESS_DENIED || err == ERROR_ALREADY_EXISTS || err == ERROR_PIPE_BUSY) {
                    log_msg(LOG_INFO, "Pipe %s existe déjà, tentative suivante...", pipeName);
                    continue;
                } else {
                    log_msg(LOG_ERROR, "Échec de création du pipe %s: (%lu)", pipeName, err);
                    break;
                }
            }
            if ( i == MAX_ATTEMPTS ) {
                log_msg(LOG_ERROR, "No valid slot found");
                return;
            }
            elm327->device_location = strdup(pipeName);
            impl->server_handle->win_handle = hPipe;
            impl->handle->win_handle = hPipe;
        #elif defined OS_POSIX
            int fd = posix_openpt(O_RDWR);
            if ( fd == -1 ) {
                perror("openpt");
                return;
            }
            if ( grantpt(fd) == -1 ) {
                perror("grantpt");
                return;
            }
            if ( unlockpt(fd) == -1 ) {
                perror("unlockpt");
                return;
            }
            elm327->device_location = strdup(ptsname(fd));
            impl->server_handle->posix_handle = fd;
            impl->handle->posix_handle = fd;
        #else
        #   warning local sim unsupported on this OS
        #endif
    } else if ( elm327->device_type == SimELM327_DEVICE_TYPE_SOCKET ) {
        #ifdef OS_ANDROID
        #   include <sys/un.h>
            int server_fd = -1;
            struct sockaddr_un addr = {0};
            int max_tries = 10;
            int optval = 1;
            int i;

            char *socketFreeFound = file_get_next_free(gprintf("%s/socket", jni_data_dir_get()));
            if ( socketFreeFound == null ) {
                log_msg(LOG_ERROR, "error while getting the socket");
                return;
            }
            strncpy(addr.sun_path, socketFreeFound, sizeof(addr.sun_path) - 1);
            free(socketFreeFound);
            addr.sun_family = AF_LOCAL;

            for (i = 0; i < max_tries; i++) {
                // Optional: if you want to vary socket name per try:
                // snprintf(addr.sun_path, sizeof(addr.sun_path), "/data/data/com.example.app/tmp/socket_%d", i);

                server_fd = socket(AF_LOCAL, SOCK_STREAM, 0);
                if (server_fd == -1) {
                    log_msg(LOG_ERROR, strerror(errno));
                    perror("socket");
                    return;
                }

                unlink(addr.sun_path); // remove existing socket file if any

                setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &optval, sizeof(optval));

                if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
                    if (listen(server_fd, 5) == -1) {
                        perror("listen");
                        close(server_fd);
                        return;
                    }
                    break;
                }

                close(server_fd);
                server_fd = -1;
            }

            if (server_fd == -1) {
                log_msg(LOG_ERROR, "Failed to bind UNIX socket\n");
                return;
            }

            impl->server_handle->posix_handle = server_fd;
            char loc[108];
            snprintf(loc, sizeof(loc), "%s", addr.sun_path);
            elm327->device_location = strdup(loc);
        #else
            log_msg(LOG_ERROR, "Socket not supported");
            return;
        #endif
    } else {
        log_msg(LOG_ERROR, "Unsupported simulation way: '%s'", elm327->device_type);
        return;
    }

    log_msg(LOG_INFO, "sim running on %s", elm327->device_location);

    final Buffer * recv_buffer = ad_buffer_new();
    ad_buffer_ensure_capacity(recv_buffer, 100);
    bool shouldWriteNvm = false;

    assert(elm327->device_type != SimELM327_DEVICE_TYPE_UNSET);
    if ( elm327->socketcan ) {
        if ( ! sim_elm327_socketcan_listen(elm327, elm327->socketcan) ) {
            log_err("creating of the socketCAN listener has failed");
            return;
        }
    }
    while(impl->loop_thread != null) {
        ad_buffer_recycle(recv_buffer);
        if ( impl->loop_ready == false ) {
            impl->loop_ready = true;
        }
        if ( elm327->device_type == SimELM327_DEVICE_TYPE_SOCKET || elm327->device_type == SimELM327_DEVICE_TYPE_NETWORK ) {
            struct sockaddr_in addr;
            if ( ! ad_object_handle_t_network_is_connected(impl->handle) ) {
                #ifdef OS_POSIX
                    sock_t server_fd = impl->server_handle->posix_handle;
                #elif defined OS_WINDOWS
                    sock_t server_fd = impl->server_handle->win_socket;
                #else
                #   warning Unsupported OS
                #endif
                socklen_t addr_len = sizeof(addr);
                sock_t client_socket = accept(server_fd, (struct sockaddr*)&addr, &addr_len);
                #ifdef OS_POSIX
                    impl->handle->posix_handle = client_socket;
                #elif defined OS_WINDOWS
                    impl->handle->win_socket = client_socket;
                #else
                #   warning Unsupported OS
                #endif

                if ( client_socket == SOCK_T_INVALID ) {
                    perror("accept");
                    return;
                }

                char * location = network_location(addr);
                log_msg(LOG_INFO, "Client %s connected", location);
                free(location);
            }
        } else if ( elm327->device_type == SimELM327_DEVICE_TYPE_LOCAL ) {
            #ifdef OS_WINDOWS
                if ( ! ConnectNamedPipe(impl->handle->win_handle, null) ) {
                    DWORD err = GetLastError();
                    if ( err == ERROR_PIPE_CONNECTED ) {
                        log_msg(LOG_DEBUG, "pipe already connected");
                    } else {
                        if ( err == ERROR_NO_DATA ) {
                            log_msg(LOG_ERROR, "pipe closed");
                        } else {
                            log_msg(LOG_ERROR, "connexion au client échouée: (%lu)", GetLastError());
                        }
                        break;
                    }
                }
            #endif
        }
        if ( ! sim_elm327_receive(elm327, recv_buffer, SERIAL_DEFAULT_TIMEOUT) ) {
            log_msg(LOG_ERROR, "Error during reception, exiting the loop");
            return;
        }
        if ( recv_buffer->size <= 1 ) {
            continue;
        }
        
        char * buffer_str = ad_buffer_to_ascii_espace_breaking_chars(recv_buffer);
        log_msg(LOG_DEBUG, "Received '%s' (len: %d)", buffer_str, recv_buffer->size);
        free(buffer_str);
        
        if ( ! sim_elm327_command_and_protocol_interpreter(elm327, strdup((char*)recv_buffer->buffer), false, &shouldWriteNvm) ) {
            if ( ! sim_elm327_reply(elm327, (char *)recv_buffer->buffer, ELMResponseStr[ELM_RESPONSE_UNKNOWN-ELMResponseOffset], true, false) ) {
                log_msg(LOG_ERROR, "Error while trying to send, exiting the loop");
                return;
            }
        }
        
        if ( shouldWriteNvm ) {
            sim_elm327_non_volatile_memory_store(elm327);
        }
    }

}
