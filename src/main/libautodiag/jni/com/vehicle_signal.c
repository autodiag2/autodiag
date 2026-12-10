#include <stdlib.h>
#include "libautodiag/jni/com/vehicle_signal.h"
#include "libautodiag/expr.h"

#ifdef OS_ANDROID

jobject jni_create_sim_signal(JNIEnv *env, ad_object_vehicle_signal *signal) {
    static jclass sim_signal_cls = NULL;
    static jmethodID sim_signal_ctor = NULL;

    if (sim_signal_cls == NULL) {
        jclass local = (*env)->FindClass(
            env,
            "com/github/autodiag2/elm327emu/SimSignal"
        );
        if (local == NULL) {
            return NULL;
        }

        sim_signal_cls = (*env)->NewGlobalRef(env, local);
        (*env)->DeleteLocalRef(env, local);

        sim_signal_ctor = (*env)->GetMethodID(
            env,
            sim_signal_cls,
            "<init>",
            "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DDDLjava/lang/String;)V"
        );
        if (sim_signal_ctor == NULL) {
            return NULL;
        }
    }

    const char *path = ad_object_vehicle_signal_get_exec_path(signal);
    const char *name = signal->name != NULL ? signal->name : "";
    const char *unit = signal->unit != NULL ? signal->unit : "";
    const char *category = signal->category != NULL ? signal->category : "";
    double min = signal->rv_min;
    double max = signal->rv_max;
    double step = 1.0;

    jstring path_j = (*env)->NewStringUTF(env, path != NULL ? path : "");
    jstring name_j = (*env)->NewStringUTF(env, name);
    jstring unit_j = (*env)->NewStringUTF(env, unit);
    jstring category_j = (*env)->NewStringUTF(env, category);

    jobject obj = (*env)->NewObject(
        env,
        sim_signal_cls,
        sim_signal_ctor,
        path_j,
        name_j,
        unit_j,
        min,
        max,
        step,
        category_j
    );

    (*env)->DeleteLocalRef(env, path_j);
    (*env)->DeleteLocalRef(env, name_j);
    (*env)->DeleteLocalRef(env, unit_j);
    (*env)->DeleteLocalRef(env, category_j);

    return obj;
}

JNIEXPORT jobjectArray JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_getSimSignals(JNIEnv *env, jclass clazz) {
    jclass sim_signal_cls = (*env)->FindClass(env, "com/github/autodiag2/elm327emu/SimSignal");
    if (sim_signal_cls == null) {
        return null;
    }

    jmethodID sim_signal_ctor = (*env)->GetMethodID(
        env,
        sim_signal_cls,
        "<init>",
        "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;DDDLjava/lang/String;)V"
    );
    if (sim_signal_ctor == null) {
        (*env)->DeleteLocalRef(env, sim_signal_cls);
        return null;
    }

    ad_object_hashmap_string_vehicle_signal * signals = ad_signals_get();
    if (signals == null) {
        jobjectArray out = (*env)->NewObjectArray(env, 0, sim_signal_cls, null);
        (*env)->DeleteLocalRef(env, sim_signal_cls);
        return out;
    }

    jobjectArray out = (*env)->NewObjectArray(env, signals->size, sim_signal_cls, null);
    if (out == null) {
        (*env)->DeleteLocalRef(env, sim_signal_cls);
        return null;
    }

    for (int i = 0; i < signals->size; i++) {
        jobject sim_signal = jni_create_sim_signal(env, signals->values[i]);
        (*env)->SetObjectArrayElement(env, out, i, sim_signal);
        (*env)->DeleteLocalRef(env, sim_signal);
    }
    (*env)->DeleteLocalRef(env, sim_signal_cls);
    return out;
}


static int jni_saej1979_pid_for_signal(ad_object_vehicle_signal *signal, byte *pid) {
    if (signal == NULL || signal->standard == NULL ||
        strcmp(signal->standard, "SAEJ1979") != 0 ||
        signal->input_formula == NULL) {
        return 0;
    }

    for (int candidate = 0; candidate <= 0xFF; candidate++) {
        char pattern[16];
        snprintf(pattern, sizeof(pattern), "${0}%02X${1}", candidate);
        if (strstr(signal->input_formula, pattern) != NULL) {
            *pid = (byte)candidate;
            return 1;
        }
    }

    return 0;
}

JNIEXPORT jbyteArray JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_getObdSignalResponse(
    JNIEnv *env,
    jclass clazz,
    jstring path_j,
    jdouble value
) {
    if (path_j == NULL) {
        return NULL;
    }

    const char *path = (*env)->GetStringUTFChars(env, path_j, NULL);
    if (path == NULL) {
        return NULL;
    }

    ad_object_vehicle_signal *signal = ad_signal_get((char *)path);
    byte pid = 0;
    char *error = NULL;
    Buffer *data = NULL;
    jbyteArray response = NULL;

    if (jni_saej1979_pid_for_signal(signal, &pid) && signal->rv_formula != NULL) {
        data = ad_expr_reduce_invert(value, signal->rv_formula, &error);
        if (data != NULL && data->size <= 4093) {
            jsize response_size = (jsize)data->size + 2;
            response = (*env)->NewByteArray(env, response_size);
            if (response != NULL) {
                jbyte header[2] = {0x41, (jbyte)pid};
                (*env)->SetByteArrayRegion(env, response, 0, 2, header);
                if (data->size > 0) {
                    (*env)->SetByteArrayRegion(
                        env,
                        response,
                        2,
                        (jsize)data->size,
                        (jbyte *)data->buffer
                    );
                }
            }
        }
    }

    if (data != NULL) {
        ad_buffer_free(data);
    }
    free(error);
    (*env)->ReleaseStringUTFChars(env, path_j, path);
    return response;
}

JNIEXPORT jbyteArray JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_getObdSignalResponseMask(
    JNIEnv *env,
    jclass clazz,
    jstring path_j
) {
    if (path_j == NULL) {
        return NULL;
    }

    const char *path = (*env)->GetStringUTFChars(env, path_j, NULL);
    if (path == NULL) {
        return NULL;
    }

    ad_object_vehicle_signal *signal = ad_signal_get((char *)path);
    Buffer *minimum = NULL;
    char *minimum_error = NULL;
    jbyteArray response = NULL;

    if (signal != NULL && signal->standard != NULL &&
        strcmp(signal->standard, "SAEJ1979") == 0 &&
        signal->rv_formula != NULL && signal->rv_max >= signal->rv_min) {
        minimum = ad_expr_reduce_invert(signal->rv_min, signal->rv_formula, &minimum_error);

        if (minimum != NULL && minimum->size <= 4093) {
            jsize response_size = (jsize)minimum->size + 2;
            jbyte *mask = (jbyte *)calloc((size_t)response_size, sizeof(jbyte));
            int valid = mask != NULL;
            for (int sample_index = 0; valid && sample_index < 256; sample_index++) {
                double value = signal->rv_min +
                    (signal->rv_max - signal->rv_min) * ((double)sample_index / 255.0);
                char *sample_error = NULL;
                Buffer *sample = ad_expr_reduce_invert(value, signal->rv_formula, &sample_error);
                if (sample == NULL || sample->size != minimum->size) {
                    valid = 0;
                } else {
                    for (int i = 0; i < minimum->size; i++) {
                        mask[i + 2] |= (jbyte)(minimum->buffer[i] ^ sample->buffer[i]);
                    }
                }
                if (sample != NULL) {
                    ad_buffer_free(sample);
                }
                free(sample_error);
            }
            for (int delta = 1; valid && delta <= 32; delta++) {
                double low = signal->rv_min + delta;
                double high = signal->rv_max - delta;
                double values[2] = {low, high};
                for (int side = 0; side < 2; side++) {
                    if (values[side] < signal->rv_min || values[side] > signal->rv_max) {
                        continue;
                    }
                    char *sample_error = NULL;
                    Buffer *sample = ad_expr_reduce_invert(values[side], signal->rv_formula, &sample_error);
                    if (sample == NULL || sample->size != minimum->size) {
                        valid = 0;
                    } else {
                        for (int i = 0; i < minimum->size; i++) {
                            mask[i + 2] |= (jbyte)(minimum->buffer[i] ^ sample->buffer[i]);
                        }
                    }
                    if (sample != NULL) {
                        ad_buffer_free(sample);
                    }
                    free(sample_error);
                }
            }
            if (valid) {
                response = (*env)->NewByteArray(env, response_size);
                if (response != NULL) {
                    (*env)->SetByteArrayRegion(env, response, 0, response_size, mask);
                }
            }
            free(mask);
        }
    }

    if (minimum != NULL) {
        ad_buffer_free(minimum);
    }
    free(minimum_error);
    (*env)->ReleaseStringUTFChars(env, path_j, path);
    return response;
}

#endif
