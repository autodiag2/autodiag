#ifndef __AD_JNI_COM_VEHICLE_SIGNAL_H
#define __AD_JNI_COM_VEHICLE_SIGNAL_H

#include "libautodiag/compile_target.h"
#include "libautodiag/com/vehicle_signal.h"

#ifdef OS_ANDROID
#include <jni.h>
#include <string.h>

jobject jni_create_sim_signal(JNIEnv *env, ad_object_vehicle_signal *signal);
JNIEXPORT jbyteArray JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_getObdSignalResponse(
    JNIEnv *env,
    jclass clazz,
    jstring path,
    jdouble value
);
JNIEXPORT jbyteArray JNICALL Java_com_github_autodiag2_elm327emu_libautodiag_getObdSignalResponseMask(
    JNIEnv *env,
    jclass clazz,
    jstring path
);

#endif

#endif