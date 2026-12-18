#include "libautodiag/jni/sim/elm327/elm327.h"
#include "libautodiag/jni/sim/ecu/generator/gui.h"
#include "libautodiag/jni/target_device.h"
#include "libautodiag/jni/sim/ecu/generator/byte_array.h"
#include "libautodiag/jni/com/vehicle_signal.h"

#ifdef OS_ANDROID
static SimELM327 *_sim = null;

/* Each replay owns its simulator. These handles never refer to _sim. */
JNIEXPORT jlong JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_createReplayEmu(
    JNIEnv *env, jobject thiz
) {
    return (jlong)(intptr_t)sim_elm327_new_detached();
}

JNIEXPORT jbyteArray JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_exchangeReplayEmu(
    JNIEnv *env, jobject thiz, jlong handle, jbyteArray request
) {
    SimELM327 *sim = (SimELM327 *)(intptr_t)handle;
    if (sim == null || request == null) return null;
    jsize size = (*env)->GetArrayLength(env, request);
    if (size <= 0) return (*env)->NewByteArray(env, 0);
    char *command = (char *)malloc((size_t)size + 1);
    if (command == null) return null;
    (*env)->GetByteArrayRegion(env, request, 0, size, (jbyte *)command);
    if ((*env)->ExceptionCheck(env)) {
        free(command);
        return null;
    }
    command[size] = 0;
    sim->response_capture = ad_buffer_new();
    bool modify_nvm = false;
    if (!sim_elm327_command_and_protocol_interpreter(sim, strdup(command), false, &modify_nvm)) {
        sim_elm327_reply(sim, command, ELMResponseStr[ELM_RESPONSE_UNKNOWN - ELMResponseOffset], true, false);
    }
    free(command);
    Buffer *response = sim->response_capture;
    jbyteArray result = (*env)->NewByteArray(env, response->size);
    if (result != null && response->size > 0) {
        (*env)->SetByteArrayRegion(env, result, 0, response->size, (jbyte *)response->buffer);
    }
    ad_buffer_free(response);
    sim->response_capture = null;
    return result;
}

JNIEXPORT jstring JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_replayEmuState(
    JNIEnv *env, jobject thiz, jlong handle
) {
    SimELM327 *sim = (SimELM327 *)(intptr_t)handle;
    if (sim == null) return null;
    char *json = sim_to_json((Sim *)sim);
    if (json == null) return null;
    jstring result = (*env)->NewStringUTF(env, json);
    free(json);
    return result;
}

JNIEXPORT void JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_destroyReplayEmu(
    JNIEnv *env, jobject thiz, jlong handle
) {
    sim_elm327_destroy_detached((SimELM327 *)(intptr_t)handle);
}

SimELM327* jni_sim_elm327_get() {
    if ( _sim == null ) {
        _sim = sim_elm327_new();
    }
    assert(_sim != null);
    return _sim;
}
JNIEXPORT jstring JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_launchEmu(JNIEnv *env, jobject thiz, jstring path, jstring kind) {
    
    const char *nativePath = (*env)->GetStringUTFChars(env, path, null);
    jni_data_dir_set(strdup(nativePath));
    (*env)->ReleaseStringUTFChars(env, path, nativePath);

    const char *kindStr = (*env)->GetStringUTFChars(env, kind, null);

    SimELM327 *sim = jni_sim_elm327_get();
    sim->device_type = sim_elm327_device_type_from_str((char*)kindStr);

    (*env)->ReleaseStringUTFChars(env, kind, kindStr);

    sim_elm327_loop_as_daemon(sim);
    sim_elm327_loop_daemon_wait_ready(sim);

    if (!sim->device_location) {
        return null;
    }

    return (*env)->NewStringUTF(env, sim->device_location);
}
JNIEXPORT jobjectArray JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_getProtocols(
    JNIEnv *env,
    jobject thiz
) {
    const int first = ELM327_PROTO_SAE_J1850_1;
    const int last  = ELM327_PROTO_USER2_CAN;
    const int count = last - first + 1;

    jclass stringClass = (*env)->FindClass(env, "java/lang/String");
    if (!stringClass)
        return NULL;

    jobjectArray array = (*env)->NewObjectArray(env, count, stringClass, NULL);
    if (!array)
        return NULL;

    int idx = 0;
    for (int i = first; i <= last; i++, idx++) {
        const char *proto = elm327_protocol_to_string(i);
        if (!proto)
            proto = "";

        jstring jproto = (*env)->NewStringUTF(env, proto);
        (*env)->SetObjectArrayElement(env, array, idx, jproto);
        (*env)->DeleteLocalRef(env, jproto);
    }
    (*env)->DeleteLocalRef(env, stringClass);
    return array;
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_setProtocol(
    JNIEnv *env,
    jobject thiz,
    jint protocol
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim)
        return;

    sim->default_protocol = protocol;
    sim->protocolRunning = protocol;
    sim->nvm.protocol = protocol;
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_setIgnitionState(
    JNIEnv *env,
    jobject thiz,
    jint state
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim)
        return;

    sim->ignitionState = 0 < state;
}
JNIEXPORT jint JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_getIgnitionState(
    JNIEnv *env,
    jobject thiz
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim)
        return false;

    return sim->ignitionState;
}
JNIEXPORT jstring JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_getEol(
    JNIEnv *env,
    jobject thiz
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim || !sim->eol) {
        return (*env)->NewStringUTF(env, "\r\n");
    }

    return (*env)->NewStringUTF(env, sim->eol);
}
JNIEXPORT jint JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_getProtocol(JNIEnv *env, jobject thiz) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim)
        return -1;
    return sim->protocolRunning;
}
JNIEXPORT jstring JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_getProtocolString(
    JNIEnv *env,
    jobject thiz,
    jint protocol
) {
    const char *name = elm327_protocol_to_string((ELM327_PROTO)protocol);
    if (name == NULL) {
        return (*env)->NewStringUTF(env, protocol == 0 ? "Automatic" : "");
    }
    return (*env)->NewStringUTF(env, name);
}
JNIEXPORT jstring JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_simToJson(
    JNIEnv *env,
    jobject thiz
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (sim == NULL) {
        return NULL;
    }
    char *json = sim_to_json((Sim*)sim);
    if (json == NULL) {
        return NULL;
    }
    jstring result = (*env)->NewStringUTF(env, json);
    free(json);
    return result;
}
JNIEXPORT void JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_removeEcuByAddress(JNIEnv *env, jobject thiz, jbyte address) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim)
        return;

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);

    if (ecu == NULL) {
        return;
    }
    ad_list_SimECU_remove(sim->ecus, ecu);
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_setResponseByteArrayByAddress(
    JNIEnv *env,
    jobject thiz,
    jbyte address,
    jobject callbackObject
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim) return;

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);

    if (ecu == NULL) {
        ecu = sim_ecu_new((byte)address);
        ad_list_SimECU_append(sim->ecus, ecu);
    }

    // create new byte array generator (JNI callback is handled inside)
    ecu->generator = sim_ecu_generator_new_byte_array(callbackObject);
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_setResponseGuiByAddress(
    JNIEnv *env,
    jobject thiz,
    jbyte address
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim) return;

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);

    if (ecu == NULL) {
        ecu = sim_ecu_new((byte)address);
        ad_list_SimECU_append(sim->ecus, ecu);
    }

    ecu->generator = sim_ecu_generator_new_gui(address);
}
JNIEXPORT jstring JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_simEcuToJson(
    JNIEnv *env,
    jobject thiz,
    jbyte address
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (sim == NULL) {
        return NULL;
    }

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);
    if (ecu == NULL) {
        return NULL;
    }

    cJSON *jsonObj = ad_object_SimECU_to_json(ecu);
    if (jsonObj == NULL) {
        return NULL;
    }

    char *jsonStr = cJSON_PrintUnformatted(jsonObj);
    cJSON_Delete(jsonObj);

    if (jsonStr == NULL) {
        return NULL;
    }

    jstring result = (*env)->NewStringUTF(env, jsonStr);
    free(jsonStr);

    return result;
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_simEcuLoadFromJson(
    JNIEnv *env,
    jobject thiz,
    jbyte address,
    jstring json
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim) return;

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);
    if (!ecu) {
        log_err("ECU 0x%02x not found", (byte)address);
        return;
    }
    const char * json_str = (*env)->GetStringUTFChars(env, json, null);
    if ( json_str == null ) {
        log_err("cannot retrieve string");
        return;
    }
    cJSON * jsonOBj = cJSON_Parse(json_str);
    (*env)->ReleaseStringUTFChars(env, json, json_str);
    if ( jsonOBj == null || !cJSON_IsObject(jsonOBj) ) {
        log_err("json parse error");
        return;
    }
    ad_object_SimECU_from_json(ecu, jsonOBj);
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_setResponseTypeByAddress(
    JNIEnv *env,
    jobject thiz,
    jbyte address,
    jstring type
) {
    jstring empty = (*env)->NewStringUTF(env, "");

    Java_com_github_autodiag2_elm327emu_libautodiag_setResponseTypeContextByAddress(
        env,
        thiz,
        address,
        type,
        empty
    );

    (*env)->DeleteLocalRef(env, empty);
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_setResponseTypeContextByAddress(
    JNIEnv *env,
    jobject thiz,
    jbyte address,
    jstring type,
    jstring context
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim) return;

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);

    if (ecu == NULL) {
        ecu = sim_ecu_new((byte)address);
        ad_list_SimECU_append(sim->ecus, ecu);
    }

    if (type == null || context == null) {
        log_msg(LOG_ERROR, "Generator type and context must not be null");
        return;
    }

    const char * typeStr = (*env)->GetStringUTFChars(env, type, null);
    if (typeStr == null || (*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return;
    }

    const char * contextStr = (*env)->GetStringUTFChars(env, context, null);
    if (contextStr == null || (*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        (*env)->ReleaseStringUTFChars(env, type, typeStr);
        return;
    }

    SimECUGenerator *generator = null;
    if ( strcasecmp(typeStr, "replay") == 0 ) {
        generator = sim_ecu_generator_new_replay();
    } else if ( strcasecmp(typeStr, "random") == 0 ) {
        generator = sim_ecu_generator_new_random();
    } else if ( strcasecmp(typeStr, "cycle") == 0 ) {
        generator = sim_ecu_generator_new_cycle();
    } else if ( strcasecmp(typeStr, "citroen_c5_x7") == 0 ) {
        generator = sim_ecu_generator_new_citroen_c5_x7();
    } else {
        log_msg(LOG_ERROR, "Unknown generator type '%s'", typeStr);
    }

    if (generator != null) {
        bool res = generator->context_load_from_string(generator, (char*)contextStr);
        if ( !res ) {
            log_msg(LOG_ERROR, "Failed to load context from string '%s' for generator type '%s'", contextStr, typeStr);
        } else {
            ecu->generator = generator;
        }
    }
    (*env)->ReleaseStringUTFChars(env, type, typeStr);
    (*env)->ReleaseStringUTFChars(env, context, contextStr);
}
typedef struct {
    JavaVM *jvm;
    jobject callback;
} SignalReceivedCallback;

static void signal_received_callback(SimECUGenerator * generator, ad_object_vehicle_signal *signal, double value)
{
    SignalReceivedCallback *ctx = generator->signal_received_userdata;
    if (ctx == null || ctx->jvm == null || ctx->callback == null) {
        return;
    }

    JNIEnv *env = get_env();
    if (env == null) {
        return;
    }

    jclass cls = (*env)->GetObjectClass(env, ctx->callback);
    if (cls == null || (*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        return;
    }
    jmethodID mid = (*env)->GetMethodID(
        env,
        cls,
        "onSignalReceived",
        "(Lcom/github/autodiag2/elm327emu/SimSignal;D)V"
    );
    if (mid == null || (*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        (*env)->DeleteLocalRef(env, cls);
        return;
    }

    jobject jSignal = jni_create_sim_signal(env, signal);
    if (jSignal == null || (*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
        (*env)->DeleteLocalRef(env, cls);
        if (jSignal != null) {
            (*env)->DeleteLocalRef(env, jSignal);
        }
        return;
    }

    (*env)->CallVoidMethod(env, ctx->callback, mid, jSignal, value);
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionClear(env);
    }

    (*env)->DeleteLocalRef(env, jSignal);
    (*env)->DeleteLocalRef(env, cls);
}
JNIEXPORT void JNICALL
Java_com_github_autodiag2_elm327emu_libautodiag_registerOnSignalReceived(
    JNIEnv *env,
    jobject thiz,
    jbyte address,
    jobject callbackObject
) {
    SimELM327 *sim = jni_sim_elm327_get();
    if (!sim) return;

    SimECU *ecu = ad_list_SimECU_search_by_address(sim->ecus, (byte)address);

    if (ecu == NULL) {
        ecu = sim_ecu_new((byte)address);
        ad_list_SimECU_append(sim->ecus, ecu);
    }

    SignalReceivedCallback *ctx = malloc(sizeof(*ctx));

    (*env)->GetJavaVM(env, &ctx->jvm);
    ctx->callback = (*env)->NewGlobalRef(env, callbackObject);

    ecu->generator->signal_received_userdata = ctx;

    ehh_register(
        ecu->generator->onSignalReceived,
        signal_received_callback
    );

}
#endif
