#include "libautodiag/sim/sim.h"
#include "libautodiag/buffer.h"
#include "libautodiag/sim/elm327/elm327.h"
#include "libautodiag/com/serial/elm/elm327/iso15765.h"
#include "libautodiag/sim/doip/doip.h"
#include "cJSON.h"

void sim_ignition_set(Sim* sim, bool state) {
    if ( strcmp(sim->type, "elm327") == 0 ) {
        SimELM327 * elm327 = (SimELM327*)sim;
        sim_elm327_ignition_set(elm327, state);
        return;
    }
    log_warn("not implemented");
}
bool sim_ignition_get(Sim * sim) {
    if ( strcmp(sim->type, "elm327") == 0 ) {
        SimELM327 * elm327 = (SimELM327*)sim;
        return elm327->ignitionState;
    }
    log_warn("not implemented");
    return false;
}

SimECU * sim_search_ecu_by_address(Sim *sim, byte address) {
    for (int i = 0; i < sim->ecus->size; i++) {
        SimECU *ecu = sim->ecus->list[i];
        if ( address == ecu->address ) {
            return ecu;
        }
    }
    return null;
}
void sim_init_with_defaults(Sim *sim) {
    sim->ecus = ad_list_SimECU_new();
    final SimECU *ecu = sim_ecu_new(0xE8);
    ad_list_SimECU_append(LIST_SIM_ECU(sim->ecus),ecu);
    sim->device_location = null;
    ad_saej1979_data_register_signals();
}
bool sim_loop_daemon_wait_ready(bool * var) {
    assert(var != null);
    final int timeout_ms = 10000;
    final int step_ms = 20;
    final int step_n = timeout_ms / step_ms;
    int i = 0;
    for(; i < step_n && *var == false; i++) {
        usleep(step_ms * 1e3);
    }
    if ( i == step_n ) {
        log_msg(LOG_ERROR, "timeout while waiting for sim to be ready");
        return false;
    } else {
        usleep(step_ms * 1e3);
        return true;
    }
}
void sim_prevent_read_himself(Sim * sim) {
    assert(sim != null);
    SimImplementation * impl = sim->implementation;
    assert(impl != null);
    assert(impl->handle != null);
    if ( ! ad_object_handle_t_network_is_connected(impl->handle) ) {
        log_msg(LOG_DEBUG, "make a wait before sending the response to avoid write() before read() causing response loss");
        usleep(50e3);
    }
}
int sim_write(Sim * sim, int timeout_ms, byte * data, unsigned data_len) {
    assert(sim != null);
    SimImplementation * impl = sim->implementation;
    ad_object_handle_t * client_handle = impl->handle;
    assert(!ad_object_handle_t_invalid(client_handle));
    final int poll_result = ad_object_handle_t_poll_write(client_handle, timeout_ms);
    if ( poll_result <= 0 ) {
        log_msg(LOG_WARNING, "timeout reached waiting for the other end");
        return AD_SIM_IO_RET_ERROR;
    }
    int bytes_written = ad_object_handle_t_write(client_handle, data, data_len);
    if ( bytes_written == -1 ) {
        perror("write");
    }
    return bytes_written;
}
int sim_read(Sim * sim, int timeout_ms, Buffer * readed) {
    assert(sim != null);
    assert(readed != null);
    ad_buffer_ensure_capacity(readed, 500);
    SimImplementation * impl = sim->implementation;
    ad_object_handle_t * client_handle = impl->handle;
    final int poll_result = ad_object_handle_t_poll_read(client_handle, null, timeout_ms);
    if ( poll_result == -1 ) {
        log_msg(LOG_ERROR, "poll error: %s", strerror(errno));
        return AD_SIM_IO_RET_ERROR;
    }
    if ( poll_result == 0 ) {
        return AD_SIM_IO_RET_TIMEOUT;
    }
    int rv = ad_object_handle_t_read(client_handle, readed->buffer, readed->size_allocated);
    if ( rv == -1 ) {
        log_msg(LOG_ERROR, "read error: %s", strerror(errno));
        return AD_SIM_IO_RET_ERROR;
    }
    readed->size = rv;
    return rv;
}

char * sim_to_json(Sim *sim) {
    cJSON * json = cJSON_CreateObject();
    cJSON_AddStringToObject(json, "schema", SIM_SCHEMA);
    cJSON_AddNumberToObject(json, "version", SIM_SCHEMA_VERSION);
    cJSON * content = cJSON_AddObjectToObject(json, "content");
    cJSON * ecus = cJSON_AddArrayToObject(content, "ecu");
    for(int i = 0; i < sim->ecus->size; i++) {
        SimECU * ecu = sim->ecus->list[i];
        cJSON * jecu = ad_object_SimECU_to_json(ecu);
        cJSON_AddItemToArray(ecus, jecu);
    }
    cJSON_AddNumberToObject(content, "ignition", sim_ignition_get(sim));
    if (strcmp(sim->type, "elm327") == 0) {
        SimELM327 *elm327 = (SimELM327*)sim;
        cJSON *state = cJSON_AddObjectToObject(content, "elm327");
        cJSON_AddNumberToObject(state, "protocol", elm327->protocolRunning);
        cJSON_AddNumberToObject(state, "defaultProtocol", elm327->default_protocol);
        cJSON_AddBoolToObject(state, "protocolAuto", elm327->nvm.protocol_is_auto);
        cJSON_AddBoolToObject(state, "protocolAutoRunning", elm327->protocol_is_auto_running);
        cJSON_AddBoolToObject(state, "spaces", elm327->printing_of_spaces);
        cJSON_AddBoolToObject(state, "headers", elm327->printing_of_headers);
        cJSON_AddBoolToObject(state, "echo", elm327->echo);
        cJSON_AddStringToObject(state, "eol", elm327->eol != null ? elm327->eol : "\r\n");
        cJSON_AddNumberToObject(state, "testerAddress", elm327->testerAddress);
        cJSON_AddNumberToObject(state, "ecuAddress",
            sim->ecus != null && sim->ecus->size > 0 ? ((SimECU*)sim->ecus->list[0])->address : 0xE8);
        cJSON_AddStringToObject(state, "protocolName",
            elm327_protocol_to_string(elm327->protocolRunning) != null ?
                elm327_protocol_to_string(elm327->protocolRunning) : "");
        cJSON_AddBoolToObject(state, "isCan11Bits",
            elm327_protocol_is_can_11_bits_id(elm327->protocolRunning));
        cJSON_AddBoolToObject(state, "isCan29Bits",
            elm327_protocol_is_can_29_bits_id(elm327->protocolRunning));
        cJSON_AddNumberToObject(state, "voltage", elm327->voltage);
        cJSON_AddNumberToObject(state, "voltageFactory", elm327->voltageFactory);
        cJSON_AddNumberToObject(state, "baudRate", elm327->baud_rate);
        cJSON_AddNumberToObject(state, "baudRateTimeoutMs", elm327->baud_rate_timeout_msec);
        cJSON_AddNumberToObject(state, "vehicleResponseTimeout", elm327->vehicle_response_timeout);
        cJSON_AddBoolToObject(state, "vehicleResponseTimeoutAdaptive", elm327->vehicle_response_timeout_adaptive);
        cJSON_AddBoolToObject(state, "responses", elm327->responses);
        cJSON_AddNumberToObject(state, "deviceType", elm327->device_type);
        cJSON_AddBoolToObject(state, "socketCanActive", elm327->socketcan != null);
        if (elm327->socketcan_iface != null) cJSON_AddStringToObject(state, "socketCanInterface", elm327->socketcan_iface);
        if (elm327->dev_description != null) cJSON_AddStringToObject(state, "deviceDescription", elm327->dev_description);
        if (elm327->dev_identifier != null) cJSON_AddStringToObject(state, "deviceIdentifier", elm327->dev_identifier);
        if (elm327->receive_address != null) cJSON_AddNumberToObject(state, "receiveAddress", *elm327->receive_address);
        cJSON_AddBoolToObject(state, "memoryEnabled", elm327->isMemoryEnabled);
        cJSON_AddNumberToObject(state, "activityMonitorCount", elm327->activity_monitor_count);
        cJSON_AddNumberToObject(state, "activityMonitorTimeout", elm327->activity_monitor_timeout);
        cJSON *can = cJSON_AddObjectToObject(state, "can");
        cJSON_AddBoolToObject(can, "autoFormat", elm327->can.auto_format);
        cJSON_AddBoolToObject(can, "extendedAddressing", elm327->can.extended_addressing);
        cJSON_AddNumberToObject(can, "extendedAddressingTargetAddress", elm327->can.extended_addressing_target_address);
        cJSON_AddNumberToObject(can, "priority29Bits", elm327->can.priority_29bits);
        cJSON_AddNumberToObject(can, "timeoutMultiplier", elm327->can.timeout_multiplier);
        cJSON_AddBoolToObject(can, "displayDlc", elm327->can.display_dlc);
        if (elm327->can.mask != null) {
            char *value = ad_buffer_to_hex_string(elm327->can.mask);
            if (value != null) {
                cJSON_AddStringToObject(can, "mask", value);
                free(value);
            }
        }
        if (elm327->can.filter != null) {
            char *value = ad_buffer_to_hex_string(elm327->can.filter);
            if (value != null) {
                cJSON_AddStringToObject(can, "filter", value);
                free(value);
            }
        }
        cJSON *iso = cJSON_AddObjectToObject(state, "iso");
        cJSON_AddBoolToObject(iso, "busInitialized", elm327->iso.bus_initialized);
        cJSON_AddNumberToObject(iso, "busInitStart", elm327->iso.bus_init_start);
        cJSON_AddNumberToObject(state, "nvmProtocol", elm327->nvm.protocol);
        cJSON_AddBoolToObject(state, "nvmProtocolAuto", elm327->nvm.protocol_is_auto);
        cJSON_AddNumberToObject(state, "nvmUserMemory", elm327->nvm.user_memory);
        if (elm327->custom_header != null) {
            char *value = ad_buffer_to_hex_string(elm327->custom_header);
            if (value != null) {
                cJSON_AddStringToObject(state, "customHeader", value);
                free(value);
            }
        }
        if (elm327->obd_buffer != null) {
            char *value = ad_buffer_to_hex_string(elm327->obd_buffer);
            if (value != null) {
                cJSON_AddStringToObject(state, "obdBuffer", value);
                free(value);
            }
        }
        if (elm327->programmable_parameters_defaults != null) {
            char *value = ad_buffer_to_hex_string(elm327->programmable_parameters_defaults);
            if (value != null) {
                cJSON_AddStringToObject(state, "programmableParametersDefaults", value);
                free(value);
            }
        }
        if (elm327->programmable_parameters_pending_load_type != null) {
            char *value = ad_buffer_to_hex_string(elm327->programmable_parameters_pending_load_type);
            if (value != null) {
                cJSON_AddStringToObject(state, "programmableParametersPendingLoadType", value);
                free(value);
            }
        }
        if (elm327->nvm.programmable_parameters != null) {
            char *value = ad_buffer_to_hex_string(elm327->nvm.programmable_parameters);
            if (value != null) {
                cJSON_AddStringToObject(state, "nvmProgrammableParameters", value);
                free(value);
            }
        }
        if (elm327->nvm.programmable_parameters_pending != null) {
            char *value = ad_buffer_to_hex_string(elm327->nvm.programmable_parameters_pending);
            if (value != null) {
                cJSON_AddStringToObject(state, "nvmProgrammableParametersPending", value);
                free(value);
            }
        }
        if (elm327->nvm.programmable_parameters_states != null) {
            char *value = ad_buffer_to_hex_string(elm327->nvm.programmable_parameters_states);
            if (value != null) {
                cJSON_AddStringToObject(state, "nvmProgrammableParameterStates", value);
                free(value);
            }
        }
    }
    char *result = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);
    return result;
}
int sim_load_from_json(Sim * sim, char * json_context) {
    cJSON * json = null;
    FILE *f = fopen(json_context, "r");
    if ( f ) {
        fseek(f, 0, SEEK_END);
        long len = ftell(f);
        fseek(f, 0, SEEK_SET);
        char *buf = (char *)malloc(len + 1);
        fread(buf, 1, len, f);
        buf[len] = 0;
        fclose(f);
        json = cJSON_Parse(buf);
        free(buf);
    } else {
        if (errno == ENOENT || errno == ENAMETOOLONG) {
            json = cJSON_Parse(json_context);
            if ( ! json ) {
                log_msg(LOG_ERROR, "Context '%s' is not a file and not a json string");
            }
        } else if (errno == EACCES) {
            log_msg(LOG_ERROR, "File '%s' exists but missing reading permission", json_context);
        }
    }
    if (!json) {
        log_msg(LOG_ERROR, "Impossible to get the flow from the json aborting ...");
        return GENERIC_FUNCTION_ERROR;
    }
    ad_list_SimECU_clear(LIST_SIM_ECU(sim->ecus));

    char * schema = cJSON_GetStringItem(json, "schema", "");
    if ( strncmp(schema, SIM_SCHEMA, strlen(SIM_SCHEMA)) != 0 ) {
        log_msg(LOG_ERROR, "schema invalid : %s", schema);
        return GENERIC_FUNCTION_ERROR;
    }
    double version = cJSON_GetNumberItem(json, "version");
    if ( version != SIM_SCHEMA_VERSION ) {
        log_msg(LOG_ERROR, "invalid version");
        return GENERIC_FUNCTION_ERROR;
    }
    cJSON * content = cJSON_GetObjectItem(json, "content");
    if ( content == null ) {
        log_msg(LOG_ERROR, "no content");
        return GENERIC_FUNCTION_ERROR;
    }
    if ( ! cJSON_IsObject(content) ) {
        log_msg(LOG_ERROR, "invalid content");
        return GENERIC_FUNCTION_ERROR;
    }
    cJSON * content_ecu = cJSON_GetObjectItem(content, "ecu");
    if ( ! cJSON_IsArray(content_ecu) ) {
        if ( ! cJSON_IsObject(content_ecu) ) {
            log_msg(LOG_ERROR, "invalid ecu");
            return GENERIC_FUNCTION_ERROR;
        }
        cJSON * arr = cJSON_CreateArray();
        cJSON_AddItemToArray(arr, content_ecu);
        content_ecu = arr;
    }
    for(int i = 0; i < cJSON_GetArraySize(content_ecu); i++) {
        cJSON * ecu_json = cJSON_GetArrayItem(content_ecu, i);
        final SimECU * ecu = sim_ecu_new(SIM_ECU_DEFAULT_ADDRESS);
        if ( ! ad_object_SimECU_from_json(ecu, ecu_json) ) {
            log_err("parsing of ecu : %s", cJSON_PrintUnformatted(ecu_json));
        }
        ad_list_SimECU_append(LIST_SIM_ECU(sim->ecus), ecu);
    }
    double ignition = cJSON_GetNumberItem(content, "ignition");
    if ( ignition != NAN ) {
        sim_ignition_set(sim, ignition);
    }
    return GENERIC_FUNCTION_SUCCESS;
}
