/**
 * Copyright (C) 2013 Iordan Iordanov
 *
 * This is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This software is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307,
 * USA.
 */

#include <libxml/uri.h>
#include <govirt/govirt.h>
#include <jni.h>
#include <android/bitmap.h>
#include <string.h>
#include <unistd.h>

#define ANDROID_SERVICE_C

#include "android-service.h"

#include "android-spice-widget.h"
#include "android-spicy.h"
#include "virt-viewer-file.h"
#include "libusb.h"
#include "usb-device-manager.h"
#include "channel-usbredir.h"
#include "usb-backend.h"
#include "android-clipboard.h"

static gboolean disconnect(gpointer user_data);

gboolean spice_main_loop_is_running(void);

int startVncSession(JNIEnv *env, const gchar *gport, const gchar *ghost, const gchar *ticket);

int startSpiceSession(
        const gboolean sound, const OvirtProxy *proxy, const OvirtVmDisplay *display, const gchar *gport,
        const gchar *gtlsport, const gchar *ghost, const gchar *ticket, const gchar *spice_host_subject,
        const gchar *proxyuri
);

int lookupVmAndStartScreenSession(
        JNIEnv *env, jobject obj, const gchar *uri, const gchar *user, const gchar *password,
        const gchar *ovirt_ca_file, const gboolean sound, const gboolean ssl_strict,
        const gboolean didPowerOn, const gchar *sso_token, OvirtCollection *vms,
        OvirtProxy *proxy, const char *vm_name
);

static guint session_generation = 0;

// Serializes running-check plus generation capture against the generation bump.
static GMutex dispatch_guard;

void spice_dispatch_guard_lock(void) {
    g_mutex_lock(&dispatch_guard);
}

void spice_dispatch_guard_unlock(void) {
    g_mutex_unlock(&dispatch_guard);
}

guint spice_session_generation() {
    return g_atomic_int_get(&session_generation);
}

static void spice_session_setup_from_vv(VirtViewerFile *file, SpiceSession *session, gboolean enable_audio) {
    g_return_if_fail(VIRT_VIEWER_IS_FILE(file));
    g_return_if_fail(SPICE_IS_SESSION(session));

    if (virt_viewer_file_is_set(file, "host")) {
        gchar *val = virt_viewer_file_get_host(file);
        g_object_set(G_OBJECT(session), "host", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting host", val);
        g_free(val);
    }

    if (virt_viewer_file_is_set(file, "port")) {
        gchar *val = g_strdup_printf("%d", virt_viewer_file_get_port(file));
        g_object_set(G_OBJECT(session), "port", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting port", val);
        g_free(val);
    }
    if (virt_viewer_file_is_set(file, "tls-port")) {
        gchar *val = g_strdup_printf("%d", virt_viewer_file_get_tls_port(file));
        g_object_set(G_OBJECT(session), "tls-port", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting tls port", val);
        g_free(val);
    }
    if (virt_viewer_file_is_set(file, "password")) {
        gchar *val = virt_viewer_file_get_password(file);
        g_object_set(G_OBJECT(session), "password", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting password", "(not logged)");
        g_free(val);
    }

    if (virt_viewer_file_is_set(file, "tls-ciphers")) {
        gchar *val = virt_viewer_file_get_tls_ciphers(file);
        g_object_set(G_OBJECT(session), "ciphers", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting ciphers", val);
        g_free(val);
    }

    if (virt_viewer_file_is_set(file, "ca")) {
        gchar *ca = virt_viewer_file_get_ca(file);
        g_return_if_fail(ca != NULL);

        GByteArray *ba = g_byte_array_new_take((guint8 *) ca, strlen(ca) + 1);
        g_object_set(G_OBJECT(session), "ca", ba, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting ca", "(not logged)");
        g_byte_array_unref(ba);
    }

    if (virt_viewer_file_is_set(file, "host-subject")) {
        gchar *val = virt_viewer_file_get_host_subject(file);
        g_object_set(G_OBJECT(session), "cert-subject", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting cert-subject", val);
        g_free(val);
    }

    if (virt_viewer_file_is_set(file, "proxy")) {
        gchar *val = virt_viewer_file_get_proxy(file);
        g_object_set(G_OBJECT(session), "proxy", val, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting proxy", val);
        g_free(val);
    }

    if (virt_viewer_file_is_set(file, "enable-smartcard")) {
        g_object_set(G_OBJECT(session),
                     "enable-smartcard", virt_viewer_file_get_enable_smartcard(file), NULL);
    }

    if (virt_viewer_file_is_set(file, "enable-usbredir")) {
        g_object_set(G_OBJECT(session),
                     "enable-usbredir", virt_viewer_file_get_enable_usbredir(file), NULL);
    }

    if (virt_viewer_file_is_set(file, "color-depth")) {
        g_object_set(G_OBJECT(session),
                     "color-depth", virt_viewer_file_get_color_depth(file), NULL);
    }

    if (virt_viewer_file_is_set(file, "disable-effects")) {
        gchar **disabled = virt_viewer_file_get_disable_effects(file, NULL);
        g_object_set(G_OBJECT(session), "disable-effects", disabled, NULL);
        g_strfreev(disabled);
    }

    if (virt_viewer_file_is_set(file, "enable-usb-autoshare")) {
        //gboolean enabled = virt_viewer_file_get_enable_usb_autoshare(file);
        //SpiceGtkSession *gtk = spice_gtk_session_get(session);
        //g_object_set(G_OBJECT(gtk), "auto-usbredir", enabled, NULL);
    }

    if (virt_viewer_file_is_set(file, "secure-channels")) {
        gchar **channels = virt_viewer_file_get_secure_channels(file, NULL);
        g_object_set(G_OBJECT(session), "secure-channels", channels, NULL);
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting secure-channels", "");
        g_strfreev(channels);
    }

    if (virt_viewer_file_is_set(file, "disable-channels")) {
        //DEBUG_LOG("FIXME: disable-channels is not supported atm");
    }

    __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup", "setting enable_audio");
    g_object_set(session, "enable-audio", enable_audio, NULL);
}

void spice_session_setup(
        SpiceSession *session, const char *host, const char *port,
        const char *tls_port, const char *password, const char *ca_file,
        GByteArray *ca_cert, const char *cert_subj, const char *proxy,
        gboolean enable_audio
) {

    g_return_if_fail(SPICE_IS_SESSION(session));

    if (host) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting host", host);
        g_object_set(session, "host", host, NULL);
    }
    // If we receive "-1" for a port, we assume the port is not set.
    if (port && strcmp(port, "-1") != 0) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting port", port);
        g_object_set(session, "port", port, NULL);
    }
    if (tls_port && strcmp(tls_port, "-1") != 0) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting tls port", tls_port);
        g_object_set(session, "tls-port", tls_port, NULL);
    }
    if (password) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting password", "(not logged)");
        g_object_set(session, "password", password, NULL);
    }
    if (ca_file) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting ca-file", ca_file);
        g_object_set(session, "ca-file", ca_file, NULL);
    }
    if (ca_cert) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting ca", (char *) ca_cert->data);
        g_object_set(session, "ca", ca_cert, NULL);
    }
    if (cert_subj) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting cert-subject", cert_subj);
        g_object_set(session, "cert-subject", cert_subj, NULL);
    }
    if (proxy) {
        __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup, setting proxy", proxy);
        g_object_set(session, "proxy", proxy, NULL);
    }
    __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup", "setting enable_audio");
    g_object_set(session, "enable-audio", enable_audio, NULL);
    __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup", "disabling smartcard");
    g_object_set(session, "enable-smartcard", FALSE, NULL);
    __android_log_write(ANDROID_LOG_DEBUG, "spice_session_setup", "enabling usbredir");
    g_object_set(session, "enable-usbredir", TRUE, NULL);
}

/**
 * Implementation of the function used to trigger a disconnect.
 */
typedef struct {
    guint generation;
} DisconnectRequest;

static gboolean disconnect(gpointer user_data) {
    DisconnectRequest *request = (DisconnectRequest *) user_data;
    gboolean current = request->generation == spice_session_generation();
    g_free(request);
    if (!current || global_conn == NULL) {
        return FALSE;
    }
    __android_log_write(ANDROID_LOG_INFO, "disconnect", "Disconnecting the session.");
    connection_disconnect(global_conn);
    return FALSE;
}


/**
 * Called from the JVM, this function causes the SPICE client to disconnect from the server
 */
JNIEXPORT JNICALL

void Java_com_undatech_opaque_SpiceCommunicator_SpiceClientDisconnect(
        JNIEnv *env,
        jobject obj
) {
    __android_log_write(ANDROID_LOG_INFO, "spiceDisconnect", "Disconnecting.");
    spice_dispatch_guard_lock();
    if (!spice_main_loop_is_running()) {
        spice_dispatch_guard_unlock();
        return;
    }
    DisconnectRequest *request = g_new(DisconnectRequest, 1);
    request->generation = spice_session_generation();
    g_main_context_invoke(NULL, disconnect, request);
    spice_dispatch_guard_unlock();
}

gboolean getJvmAndMethodReferences(JNIEnv *env) {
    // Get a reference to the JVM to get JNIEnv from in (other) threads.
    jint rs = (*env)->GetJavaVM(env, &jvm);
    if (rs != JNI_OK) {
        __android_log_write(ANDROID_LOG_ERROR, "getJvmAndMethodReferences", "ERROR: Could not obtain jvm reference.");
        return FALSE;
    }

    // Find the jclass reference and get a Global reference for it for use in other threads.
    if (jni_connector_class == NULL) {
        jclass local_class = (*env)->FindClass(env, "com/undatech/opaque/SpiceCommunicator");
        if (local_class == NULL) {
            __android_log_write(ANDROID_LOG_ERROR, "getJvmAndMethodReferences",
                                "ERROR: Could not find SpiceCommunicator class.");
            return FALSE;
        }
        jni_connector_class = (jclass)((*env)->NewGlobalRef(env, local_class));
    }

    // Get global method IDs for callback methods.
    jni_settings_changed = (*env)->GetStaticMethodID(env, jni_connector_class, "OnSettingsChanged", "(IIII)V");
    jni_graphics_update = (*env)->GetStaticMethodID(env, jni_connector_class, "OnGraphicsUpdate", "(IIIII)V");
    jni_mouse_update = (*env)->GetStaticMethodID(env, jni_connector_class, "OnMouseUpdate", "(II)V");
    jni_mouse_mode = (*env)->GetStaticMethodID(env, jni_connector_class, "OnMouseMode", "(Z)V");
    jni_show_message = (*env)->GetStaticMethodID(env, jni_connector_class, "ShowMessage", "(Ljava/lang/String;)V");
    jni_remote_clipboard_changed = (*env)->GetStaticMethodID(env, jni_connector_class, "OnRemoteClipboardChanged",
                                                             "(Ljava/lang/String;)V");
    return TRUE;
}

static gchar *jstring_to_utf8_copy(JNIEnv *env, jstring str) {
    if (str == NULL) {
        return NULL;
    }
    const gchar *chars = (*env)->GetStringUTFChars(env, str, NULL);
    if (chars == NULL) {
        return NULL;
    }
    gchar *copy = g_strdup(chars);
    (*env)->ReleaseStringUTFChars(env, str, chars);
    return copy;
}

JNIEXPORT JNICALL

jint
Java_com_undatech_opaque_SpiceCommunicator_SpiceClientConnect(
        JNIEnv *env, jobject obj, jstring h, jstring p,
        jstring tp, jstring pw, jstring cf, jstring ca,
        jstring cs, jboolean sound
) {
    g_env = env;
    gchar *host = jstring_to_utf8_copy(env, h);
    gchar *port = jstring_to_utf8_copy(env, p);
    gchar *tls_port = jstring_to_utf8_copy(env, tp);
    gchar *password = jstring_to_utf8_copy(env, pw);
    gchar *ca_file = jstring_to_utf8_copy(env, cf);
    gchar *ca_cert = jstring_to_utf8_copy(env, ca);
    gchar *cert_subj = jstring_to_utf8_copy(env, cs);
    GByteArray *ba = NULL;
    int result = 0;

    if (!getJvmAndMethodReferences(env)) {
        result = -1;
        goto cleanup;
    }

    if (ca_cert != NULL) {
        ba = g_byte_array_new();
        g_byte_array_append(ba, (const guint8 *) ca_cert, strlen(ca_cert) + 1);
    }

    result = spiceClientConnect(host, port, tls_port, password, ca_file, ba, cert_subj, sound, NULL);

cleanup:
    g_byte_array_unref(ba);
    g_free(host);
    g_free(port);
    g_free(tls_port);
    g_free(password);
    g_free(ca_file);
    g_free(ca_cert);
    g_free(cert_subj);
    return result;
}


int spiceClientConnect(
        const gchar *h, const gchar *p, const gchar *tp,
        const gchar *pw, const gchar *cf, GByteArray *cc,
        const gchar *cs, const gboolean sound, const gchar *proxy
) {
    spice_util_set_debug(true);
    spice_connection *conn;

    soundEnabled = sound;
    conn = connection_new();
    spice_session_setup(conn->session, h, p, tp, pw, cf, cc, cs, proxy, sound);
    return connectSession(conn);
}

int spiceClientConnectVv(VirtViewerFile *vv_file, const gboolean sound) {
    spice_util_set_debug(true);
    spice_connection *conn;

    soundEnabled = sound;
    conn = connection_new();
    spice_session_setup_from_vv(vv_file, conn->session, sound);
    return connectSession(conn);
}

int connectSession(spice_connection *conn) {
    int result = 0;

    __android_log_write(ANDROID_LOG_INFO, "connectSession", "Calling connection_connect()");

    spice_clipboard_free(clipboard);
    clipboard = spice_clipboard_alloc();

    if (mainloop == NULL) {
        mainloop = g_main_loop_new(NULL, FALSE);
    }

    connection_connect(conn);
    if (connections > 0) {
        global_conn = conn;
        spice_dispatch_guard_lock();
        g_atomic_int_inc(&session_generation);
        spice_dispatch_guard_unlock();
        __android_log_write(ANDROID_LOG_INFO, "connectSession", "Starting main loop");
        g_main_loop_run(mainloop);
        __android_log_write(ANDROID_LOG_INFO, "connectSession", "Exiting main loop");
    } else {
        __android_log_write(ANDROID_LOG_ERROR, "connectSession", "Wrong hostname, port, or password.");
        result = 1;
    }

    return result;
}


JNIEXPORT JNICALL

jint JNI_OnLoad(JavaVM *vm, void *reserved) {
    // Keep libusb chatter at informational level.
    libusb_set_option(NULL, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_INFO);
    return (JNI_VERSION_1_6);
}

static gboolean parse_ovirt_uri(const gchar *uri_str, char **rest_uri, char **name) {
    char *vm_name = NULL;
    char *rel_path;
    xmlURIPtr uri;
    gchar **path_elements;
    guint element_count;

    g_return_val_if_fail(uri_str != NULL, FALSE);
    g_return_val_if_fail(rest_uri != NULL, FALSE);
    g_return_val_if_fail(name != NULL, FALSE);

    uri = xmlParseURI(uri_str);
    if (uri == NULL)
        return FALSE;

    if (g_strcmp0(uri->scheme, "ovirt") != 0) {
        xmlFreeURI(uri);
        return FALSE;
    }

    if (uri->path == NULL) {
        xmlFreeURI(uri);
        return FALSE;
    }

    /* extract VM name from path */
    path_elements = g_strsplit(uri->path, "/", -1);

    element_count = g_strv_length(path_elements);
    if (element_count == 0) {
        g_strfreev(path_elements);
        xmlFreeURI(uri);
        return FALSE;
    }
    vm_name = path_elements[element_count - 1];
    path_elements[element_count - 1] = NULL;

    /* build final URI */
    rel_path = g_strjoinv("/", path_elements);
    /* FIXME: how to decide between http and https? */
    *rest_uri = g_strdup_printf("https://%s/%s/api/", uri->server, rel_path);
    *name = vm_name;
    g_free(rel_path);
    g_strfreev(path_elements);
    xmlFreeURI(uri);

    g_debug("oVirt base URI: %s", *rest_uri);
    g_debug("oVirt VM name: %s", *name);

    return TRUE;
}


void clear_pending_exception(JNIEnv *env) {
    if (env == NULL) {
        return;
    }
    if ((*env)->ExceptionCheck(env)) {
        (*env)->ExceptionDescribe(env);
        (*env)->ExceptionClear(env);
    }
}

/* Every fire-and-forget callback into SpiceCommunicator runs through here. The calls
 * are best effort: a Java exception left pending would abort the next JNI call made
 * on these pooled, re-attaching threads, so the dispatcher logs and drops it. A failed
 * attach yields a NULL env, which likewise must never be dereferenced. */
void call_spice_communicator(jmethodID method, ...) {
    JNIEnv *env;
    gboolean attached = attachThreadToJvm(&env);
    if (method != NULL && env != NULL && !(*env)->ExceptionCheck(env)) {
        va_list args;
        va_start(args, method);
        (*env)->CallStaticVoidMethodV(env, jni_connector_class, method, args);
        va_end(args);
    }
    clear_pending_exception(env);
    if (attached) {
        detachThreadFromJvm();
    }
}

/* jstring builders for callback arguments. On failure the exception that ART may
 * leave pending is dropped here instead of poisoning a later call. */
jstring new_java_string(const gchar *text) {
    JNIEnv *env;
    gboolean attached = attachThreadToJvm(&env);
    jstring result = (text == NULL || env == NULL) ? NULL : (*env)->NewStringUTF(env, text);
    if (result == NULL) {
        clear_pending_exception(env);
    }
    if (attached) {
        detachThreadFromJvm();
    }
    return result;
}

jstring new_java_string_utf16(const jchar *chars, jsize len) {
    JNIEnv *env;
    gboolean attached = attachThreadToJvm(&env);
    jstring result = env == NULL ? NULL : (*env)->NewString(env, chars, len);
    if (result == NULL) {
        clear_pending_exception(env);
    }
    if (attached) {
        detachThreadFromJvm();
    }
    return result;
}

static jmethodID send_message_method(JNIEnv *env) {
    /* Cached; the benign race re-looks-up the same method. Sent messages can arrive
     * before connectSession has populated the other cached method IDs. */
    static jmethodID method = NULL;
    if (method == NULL && jni_connector_class != NULL) {
        method = (*env)->GetStaticMethodID(env, jni_connector_class,
                                           "sendMessageWithText", "(ILjava/lang/String;)V");
        clear_pending_exception(env);
    }
    return method;
}

void sendMessage(const int messageID, const gchar *message_text) {
    jstring messageText = new_java_string(message_text);
    JNIEnv *env;
    gboolean attached = attachThreadToJvm(&env);
    jmethodID method = env == NULL ? NULL : send_message_method(env);
    if (attached) {
        detachThreadFromJvm();
    }
    call_spice_communicator(method, messageID, messageText);
}

gboolean reportIfSslError(JNIEnv *env, const gchar *message) {
    gboolean ssl_failed = (g_strcmp0(message, "SSL handshake failed") == 0 ||
                           g_strcmp0(message, "Unacceptable TLS certificate") == 0);
    if (ssl_failed) {
        __android_log_write(ANDROID_LOG_ERROR, "reportIfSslError", "TLS Error.");
        sendMessage(26, message); /* Constants.OVIRT_SSL_HANDSHAKE_FAILURE */
    }
    return ssl_failed;
}

static gboolean authenticationCallback(
        RestProxy *proxy,
        RestProxyAuth *auth,
        gboolean retrying,
        gpointer
        user_data
) {
    __android_log_write(ANDROID_LOG_DEBUG, "authenticationCallback", "authenticationCallback called.");
    if (retrying) {
        __android_log_write(ANDROID_LOG_ERROR, "authenticationCallback", "Authentication has failed.");
        sendMessage(25, "Authentication Failure."); /* Constants.OVIRT_AUTH_FAILURE */
    } else {
        g_object_set(
                G_OBJECT(proxy), "username", oVirtUser, "password", oVirtPassword, NULL
        );
    }
    return !retrying;
}

static void send_vm_names_to_ui(JNIEnv *env, OvirtCollection *vms) {
    GHashTable *name_to_vm_map = ovirt_collection_get_resources(vms);
    if (g_hash_table_size(name_to_vm_map) == 0) {
        __android_log_write(ANDROID_LOG_ERROR, "send_vm_names_to_ui", "No VMs found for user.");
        sendMessage(28, "No available VMs found for user."); /* Constants.NO_VM_FOUND_FOR_USER */
    }

    GHashTableIter iter;
    gpointer vmname, vm;
    g_hash_table_iter_init(&iter, name_to_vm_map);

    // Get a reference to the static void method used to add VM names to SpiceCommunicator.
    jclass class = (*env)->FindClass(env, "com/undatech/opaque/SpiceCommunicator");
    jmethodID jniAddVm = (*env)->GetStaticMethodID(env, class, "AddVm", "(Ljava/lang/String;)V");

    while (g_hash_table_iter_next(&iter, &vmname, &vm)) {
        __android_log_write(ANDROID_LOG_DEBUG, "send_vm_names_to_ui", (char *) vmname);

        jstring vmName = new_java_string((const gchar *) vmname);
        if (vmName != NULL) {
            // Call back into SpiceCommunicator to add this VM to the list
            call_spice_communicator(jniAddVm, vmName);
        }
    }
}


JNIEXPORT JNICALL

jint
Java_com_undatech_opaque_SpiceCommunicator_StartSessionFromVvFile(
        JNIEnv *env, jobject obj, jstring vvFileName,
        jboolean sound
) {
    g_env = env;
    __android_log_write(ANDROID_LOG_INFO, "StartSessionFromVvFile", "Starting.");

    gchar *vv_file_name = NULL;
    VirtViewerFile *vv_file = NULL;
    GError *error = NULL;
    int result = 0;

    if (!getJvmAndMethodReferences(env)) {
        result = -1;
        goto error;
    }

    vv_file_name = jstring_to_utf8_copy(env, vvFileName);
    if (vv_file_name == NULL) {
        result = -1;
        goto error;
    }
    vv_file = virt_viewer_file_new(vv_file_name, &error);
    if (error) {
        __android_log_write(ANDROID_LOG_ERROR, "StartSessionFromVvFile", "Error creating vv_file object, error:");
        __android_log_write(ANDROID_LOG_ERROR, "StartSessionFromVvFile", error->message);
        sendMessage(29, error->message); /* Constants.VV_FILE_ERROR */
        result = -1;
        goto error;
    }

    result = spiceClientConnectVv(vv_file, sound);

    error:
    if (vv_file != NULL)
        g_object_unref(vv_file);
    if (error != NULL)
        g_error_free(error);
    if (vv_file_name != NULL)
        g_free(vv_file_name);
    return result;
}


JNIEXPORT JNICALL

jint Java_com_undatech_opaque_SpiceCommunicator_CreateOvirtSession(
        JNIEnv *env,
        jobject obj,
        jstring URI,
        jstring user,
        jstring pass,
        jstring sslCaFile,
        jboolean sound,
        jboolean ssl_strict,
        jstring ssoToken,
        jboolean onlyFetchVmNames
) {

    g_env = env;
    __android_log_write(ANDROID_LOG_INFO, "CreateOvirtSession", "Starting.");

    const gchar *uri = NULL;
    const gchar *username = NULL;
    const gchar *password = NULL;
    const gchar *ovirt_ca_file = NULL;
    const gchar *sso_token = NULL;

    uri = (*env)->GetStringUTFChars(env, URI, NULL);
    username = (*env)->GetStringUTFChars(env, user, NULL);
    password = (*env)->GetStringUTFChars(env, pass, NULL);
    ovirt_ca_file = (*env)->GetStringUTFChars(env, sslCaFile, NULL);
    if (ssoToken != NULL) {
        sso_token = (*env)->GetStringUTFChars(env, ssoToken, NULL);
    }

    return CreateOvirtSession(
            env, obj, uri, username, password, ovirt_ca_file, sound, ssl_strict, FALSE, sso_token, onlyFetchVmNames
    );
}

int CreateOvirtSession(
        JNIEnv *env,
        jobject obj,
        const gchar *uri,
        const gchar *user,
        const gchar *password,
        const gchar *ovirt_ca_file,
        const gboolean sound,
        const gboolean ssl_strict,
        const gboolean didPowerOn,
        const gchar *sso_token,
        const gboolean only_fetch_vm_names
) {
    g_env = env;
    OvirtApi *api = NULL;
    OvirtCollection *vms = NULL;
    OvirtProxy *proxy = NULL;
    GError *error = NULL;
    char *rest_uri = NULL;
    char *vm_name = NULL;
    int success = 0;

    if (!getJvmAndMethodReferences(env)) {
        success = -1;
        goto error;
    }

    if (only_fetch_vm_names) {
        rest_uri = g_strdup_printf("%s", uri);
    } else {
        if (!parse_ovirt_uri(uri, &rest_uri, &vm_name)) {
            __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "ERROR: Could not parse oVirt URI");
            goto error;
        }
        __android_log_write(ANDROID_LOG_DEBUG, "CreateOvirtSession", rest_uri);
        __android_log_write(ANDROID_LOG_DEBUG, "CreateOvirtSession", vm_name);
    }
    // Set the global variables oVirtUser and oVirtPassword to be used in the callback later.
    oVirtUser = user;
    oVirtPassword = password;

    proxy = ovirt_proxy_new(rest_uri);
    if (proxy == NULL) {
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "ERROR: Could not instantiate oVirt proxy");
        goto error;
    }
    g_signal_connect(G_OBJECT(proxy), "authenticate", G_CALLBACK(authenticationCallback), NULL);

    __android_log_write(ANDROID_LOG_DEBUG, "CreateOvirtSession", "Setting ssl-ca-file in ovirt proxy object");
    g_object_set(proxy, "ssl-ca-file", ovirt_ca_file, NULL);

    if (sso_token != NULL) {
        __android_log_write(ANDROID_LOG_DEBUG, "CreateOvirtSession", "Setting sso_token in ovirt proxy object");
        g_object_set(proxy, "sso_token", sso_token, NULL);
    }

    // If we've been instructed to not be strict about SSL checks, then set the
    // requisite property.
    if (!ssl_strict) {
        g_object_set(G_OBJECT(proxy), "ssl-strict", FALSE, NULL);
    }

    __android_log_write(ANDROID_LOG_INFO, "CreateOvirtSession", "Attempting to fetch API");
    api = ovirt_proxy_fetch_api(proxy, &error);
    if (error != NULL || api == NULL) {
        // If this is not an SSL error, report a general connection error.
        if (!reportIfSslError(env, error->message)) {
            __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "Connection failure.");
            sendMessage(5, error->message); /* Constants.SPICE_CONNECT_FAILURE */
        }
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "Failed to fetch API, error:");
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", error->message);
        g_debug("failed to fetch api: %s", error->message);
        goto error;
    }

    g_assert(api != NULL);
    __android_log_write(ANDROID_LOG_INFO, "CreateOvirtSession", "Attempting to fetch VMs");
    vms = ovirt_api_get_vms(api);
    g_assert(vms != NULL);
    ovirt_collection_fetch(vms, proxy, &error);
    if (error != NULL) {
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "Failed to fetch VMs, error:");
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", error->message);
        g_debug("failed to fetch VMs: %s", error->message);
        goto error;
    }

    if (only_fetch_vm_names) {
        send_vm_names_to_ui(env, vms);
    } else {
        success = lookupVmAndStartScreenSession(
                env, obj, uri, user, password, ovirt_ca_file, sound, ssl_strict, didPowerOn,
                sso_token, vms, proxy, vm_name);
    }

    error:
    if (rest_uri != NULL)
        g_free(rest_uri);
    if (vm_name != NULL)
        g_free(vm_name);
    if (error != NULL)
        g_error_free(error);
    if (proxy != NULL)
        g_object_unref(proxy);

    return success;
}

int lookupVmAndStartScreenSession(
        JNIEnv *env, jobject obj, const gchar *uri, const gchar *user, const gchar *password,
        const gchar *ovirt_ca_file, const gboolean sound, const gboolean ssl_strict,
        const gboolean didPowerOn, const gchar *sso_token, OvirtCollection *vms,
        OvirtProxy *proxy, const char *vm_name
) {
    OvirtVm *vm = NULL;
    OvirtVmDisplay *display = NULL;
    GError *error = NULL;

    OvirtVmDisplayType type;
    gchar *ghost = NULL;
    guint port;
    guint secure_port;
    gchar *ticket = NULL;
    gchar *spice_host_subject = NULL;
    gchar *proxyuri = NULL;
    gchar *gport = NULL;
    gchar *gtlsport = NULL;

    OvirtVmState state;
    int success = -1;

    // Try to look up the VM.
    __android_log_write(ANDROID_LOG_INFO, "CreateOvirtSession", "Looking up VM");
    vm = OVIRT_VM(ovirt_collection_lookup_resource(vms, vm_name));

    if (vm == NULL) {
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "VM returned was null");
        sendMessage(27,
                    "Could not find specified VM, please delete specified VM name and try again."); /* Constants.VM_LOOKUP_FAILED */
        goto error;
    }

    __android_log_write(ANDROID_LOG_INFO, "CreateOvirtSession", "Checking the state of the VM");
    g_object_get(G_OBJECT(vm), "state", &state, NULL);
    if (!didPowerOn && state == OVIRT_VM_STATE_DOWN) {
        ovirt_vm_start(vm, proxy, &error);
        if (error != NULL) {
            __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "Failed to start VM, error:");
            __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", error->message);
            g_debug("failed to start %s: %s", vm_name, error->message);
            // We still continue and attempt a connection even if powering on the VM fails.
        }
        // Wait a bit and then recursively create a new session setting didPowerOn to TRUE.
        sleep(15);
        CreateOvirtSession(env, obj, uri, user, password, ovirt_ca_file, sound, ssl_strict, TRUE, sso_token, FALSE);
        goto error;
    }

    if (!ovirt_vm_get_ticket(vm, proxy, &error)) {
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession",
                            "ERROR: Failed to get ticket for requested oVirt VM.");
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", vm_name);
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", error->message);
        g_debug("failed to get ticket for %s: %s", vm_name, error->message);
        sendMessage(5, error->message); /* Constants.SPICE_CONNECT_FAILURE */
        goto error;
    }

    g_object_get(G_OBJECT(vm), "display", &display, NULL);
    if (display == NULL) {
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession",
                            "ERROR: Failed to obtain requested oVirt VM display.");
        goto error;
    }

    g_object_get(G_OBJECT(display),
                 "type", &type,
                 "address", &ghost,
                 "port", &port,
                 "secure-port", &secure_port,
                 "ticket", &ticket,
                 "host-subject", &spice_host_subject,
                 "proxy-url", &proxyuri,
                 NULL);

    gport = g_strdup_printf("%d", port);
    gtlsport = g_strdup_printf("%d", secure_port);

    if (type != OVIRT_VM_DISPLAY_SPICE) {
        success = startVncSession(env, gport, ghost, ticket);
    } else {
        success = startSpiceSession(
                sound, proxy, display, gport, gtlsport, ghost, ticket, spice_host_subject, proxyuri
        );
    }

    error:
    if (ticket != NULL)
        g_free(ticket);
    if (gport != NULL)
        g_free(gport);
    if (gtlsport != NULL)
        g_free(gtlsport);
    if (ghost != NULL)
        g_free(ghost);
    if (error != NULL)
        g_error_free(error);
    if (display != NULL)
        g_object_unref(display);
    if (vm != NULL)
        g_object_unref(vm);

    return success;
}

int startSpiceSession(const gboolean sound, const OvirtProxy *proxy, const OvirtVmDisplay *display, const gchar *gport,
                      const gchar *gtlsport, const gchar *ghost, const gchar *ticket, const gchar *spice_host_subject,
                      const gchar *proxyuri) {
    int success;
    GByteArray *ca_cert;
    g_object_get(G_OBJECT(display), "ca-cert", &ca_cert, NULL);
    if (ca_cert == NULL) {
        // If no certificate is available in display, try the one from the proxy.
        g_object_get(G_OBJECT(proxy), "ca-cert", &ca_cert, NULL);
    }

    // We are ready to start the SPICE connection.
    success = spiceClientConnect(ghost, gport, gtlsport, ticket, NULL, ca_cert, spice_host_subject, sound,
                                 proxyuri);
    return success;
}

int startVncSession(JNIEnv *env, const gchar *gport, const gchar *ghost, const gchar *ticket) {
    __android_log_write(ANDROID_LOG_INFO, "CreateOvirtSession",
                        "VNC display type, trying to launch external app.");
    int success = 0;
    // Get a reference to the static void method used to add VM names to SpiceCommunicator.
    jclass class = (*env)->FindClass(env, "com/undatech/opaque/SpiceCommunicator");
    jmethodID launchVncViewer = (*env)->GetStaticMethodID(env, class, "LaunchVncViewer",
                                                          "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)V");
    jstring vncAddress = new_java_string(ghost);
    jstring vncPort = new_java_string(gport);
    jstring vncPassword = new_java_string(ticket);
    if (vncAddress != NULL && vncPort != NULL && vncPassword != NULL) {
        // Call back into SpiceCommunicator to start external app
        call_spice_communicator(launchVncViewer, vncAddress, vncPort, vncPassword);
    } else {
        __android_log_write(ANDROID_LOG_ERROR, "CreateOvirtSession", "One of the parameters was null");
        success = -1;
    }
    return success;
}

#define  LOGD(...)  __android_log_print(ANDROID_LOG_DEBUG, "android-service", __VA_ARGS__)
#define  LOGI(...)  __android_log_print(ANDROID_LOG_INFO, "android-service", __VA_ARGS__)
#define  LOGE(...)  __android_log_print(ANDROID_LOG_ERROR, "android-service", __VA_ARGS__)

/* spice-gtk session, channel and USB APIs must run on connectSession()'s main loop
 * thread, so these entry points dispatch onto it; stale records free themselves unrun. */
typedef int16_t (*SpiceMainLoopCall)(gpointer);

gboolean spice_main_loop_is_running() {
    return mainloop != NULL && g_main_loop_is_running(mainloop);
}

#define SPICE_MAIN_LOOP_CALL_TIMEOUT_US (5 * G_USEC_PER_SEC)

typedef struct {
    SpiceMainLoopCall function;
    gpointer data;
    int16_t result;
    guint generation;
    gboolean finished;
    gboolean caller_gone;
    GMutex mutex;
    GCond cond;
} SpiceMainLoopCallRecord;

static gboolean spice_run_main_loop_call(gpointer user_data) {
    SpiceMainLoopCallRecord *call = (SpiceMainLoopCallRecord *) user_data;
    int16_t result = -1;

    g_mutex_lock(&call->mutex);
    gboolean stale = call->caller_gone || call->generation != spice_session_generation();
    g_mutex_unlock(&call->mutex);

    if (!stale) {
        result = call->function(call->data);
    }
    g_free(call->data);

    g_mutex_lock(&call->mutex);
    call->result = result;
    call->finished = TRUE;
    if (call->caller_gone) {
        g_mutex_unlock(&call->mutex);
        g_mutex_clear(&call->mutex);
        g_cond_clear(&call->cond);
        g_free(call);
    } else {
        g_cond_broadcast(&call->cond);
        g_mutex_unlock(&call->mutex);
    }
    return G_SOURCE_REMOVE;
}

static int16_t call_on_spice_main_loop(SpiceMainLoopCall function, gpointer data) {
    spice_dispatch_guard_lock();
    if (!spice_main_loop_is_running()) {
        spice_dispatch_guard_unlock();
        LOGE("%s: session main loop is not running, dropping call", __FUNCTION__);
        g_free(data);
        return -1;
    }
    guint generation = spice_session_generation();
    spice_dispatch_guard_unlock();

    if (g_main_context_is_owner(g_main_context_default())) {
        int16_t result = function(data);
        g_free(data);
        return result;
    }

    SpiceMainLoopCallRecord *call = g_new0(SpiceMainLoopCallRecord, 1);
    call->function = function;
    call->data = data;
    call->result = -1;
    call->generation = generation;
    g_mutex_init(&call->mutex);
    g_cond_init(&call->cond);

    g_main_context_invoke(NULL, spice_run_main_loop_call, call);

    gint64 deadline = g_get_monotonic_time() + SPICE_MAIN_LOOP_CALL_TIMEOUT_US;
    g_mutex_lock(&call->mutex);
    while (!call->finished) {
        if (!g_cond_wait_until(&call->cond, &call->mutex, deadline)) {
            if (!call->finished) {
                LOGE("%s: main loop did not run the call within the timeout", __FUNCTION__);
                call->caller_gone = TRUE;
            }
            break;
        }
    }
    int16_t result = call->result;
    gboolean caller_owns_record = !call->caller_gone;
    g_mutex_unlock(&call->mutex);

    if (caller_owns_record) {
        g_mutex_clear(&call->mutex);
        g_cond_clear(&call->cond);
        g_free(call);
    }
    return result;
}

typedef struct {
    jint fileDescriptor;
} FdRequest;

/* Strong refs for a pending async op; the manager's session property is weak. */
typedef struct {
    SpiceUsbDevice *device;
    SpiceUsbDeviceManager *manager;
    SpiceSession *session;
} UsbAsyncRefs;

static UsbAsyncRefs *usb_async_refs_new(SpiceUsbDeviceManager *manager,
                                        SpiceSession *session,
                                        SpiceUsbDevice *device) {
    UsbAsyncRefs *refs = g_new(UsbAsyncRefs, 1);
    refs->device = g_boxed_copy(SPICE_TYPE_USB_DEVICE, device);
    refs->manager = g_object_ref(manager);
    refs->session = g_object_ref(session);
    return refs;
}

static void usb_async_refs_free(UsbAsyncRefs *refs) {
    g_object_unref(refs->manager);
    g_object_unref(refs->session);
    g_boxed_free(SPICE_TYPE_USB_DEVICE, refs->device);
    g_free(refs);
}

static void connect_cb(GObject *gobject, GAsyncResult *res, gpointer user_data) {
    LOGD("%s: start", __FUNCTION__);
    SpiceUsbDeviceManager *manager = SPICE_USB_DEVICE_MANAGER(gobject);
    UsbAsyncRefs *refs = (UsbAsyncRefs *) user_data;
    GError *err = NULL;
    spice_usb_device_manager_connect_device_finish(manager, res, &err);
    if (err) {
        LOGE("%s: failed to redirect device, error: %s", __FUNCTION__, err->message);
        g_error_free(err);
    } else {
        LOGI("%s: successfully redirected device", __FUNCTION__);
    }
    usb_async_refs_free(refs);
}

// Returns the live session's USB device manager, or NULL with the reason logged.
static SpiceUsbDeviceManager *session_usb_manager(const char *where) {
    if (global_conn == NULL || global_conn->session == NULL ||
        !SPICE_IS_SESSION(global_conn->session)) {
        LOGE("%s: spice session not ready", where);
        return NULL;
    }
    GError *err = NULL;
    LOGD("%s: calling spice_usb_device_manager_get", where);
    SpiceUsbDeviceManager *manager = spice_usb_device_manager_get(global_conn->session, &err);
    if (manager == NULL) {
        LOGE("%s: spice_usb_device_manager_get returned null manager", where);
        g_clear_error(&err);
        return NULL;
    }
    if (err != NULL) {
        LOGE("%s: spice_usb_device_manager_get returned error: %s", where, err->message);
        g_clear_error(&err);
        return NULL;
    }
    return manager;
}

static int16_t attach_usb_device_by_fd_on_main_loop(gpointer user_data) {
    FdRequest *request = (FdRequest *) user_data;
    GError *err = NULL;

    SpiceUsbDeviceManager *manager = session_usb_manager(__FUNCTION__);
    if (manager == NULL) {
        return 0;
    }
    if (g_hash_table_contains(global_conn->usbDevices, GINT_TO_POINTER(request->fileDescriptor))) {
        LOGE("%s: a USB device is already attached on fd %d", __FUNCTION__, request->fileDescriptor);
        return 0;
    }

    LOGI("%s: Allocating USB device via spice_usb_allocate_device_for_file_descriptor", __FUNCTION__);
    SpiceUsbDevice *device = spice_usb_device_manager_allocate_device_for_file_descriptor(manager,
                                                                                          request->fileDescriptor,
                                                                                          &err);
    if (device == NULL) {
        LOGE("%s: spice_usb_allocate_device_for_file_descriptor returned null", __FUNCTION__);
        g_clear_error(&err);
        return 0;
    } else if (err != NULL) {
        LOGE("%s: spice_usb_allocate_device_for_file_descriptor returned error: %s", __FUNCTION__,
             err->message);
        g_clear_error(&err);
        return 0;
    }

    /* Keeps the device addressable for detach. */
    g_hash_table_insert(global_conn->usbDevices, GINT_TO_POINTER(request->fileDescriptor), device);
    LOGI("%s: Attaching USB device via spice_usb_device_manager_connect_device_async", __FUNCTION__);
    spice_usb_device_manager_connect_device_async(manager, device, NULL, connect_cb,
                                                  usb_async_refs_new(manager, global_conn->session,
                                                                     device));
    return 1;
}

static void disconnect_cb(GObject *gobject, GAsyncResult *res, gpointer user_data) {
    LOGD("%s: start", __FUNCTION__);
    SpiceUsbDeviceManager *manager = SPICE_USB_DEVICE_MANAGER(gobject);
    UsbAsyncRefs *refs = (UsbAsyncRefs *) user_data;
    GError *err = NULL;
    spice_usb_device_manager_disconnect_device_finish(manager, res, &err);
    if (err) {
        LOGE("%s: failed to disconnect device, error: %s", __FUNCTION__, err->message);
        g_error_free(err);
    } else {
        LOGI("%s: successfully disconnected device", __FUNCTION__);
    }
    usb_async_refs_free(refs);
}

static int16_t detach_usb_device_by_fd_on_main_loop(gpointer user_data) {
    FdRequest *request = (FdRequest *) user_data;

    SpiceUsbDeviceManager *manager = session_usb_manager(__FUNCTION__);
    if (manager == NULL) {
        return 0;
    }

    SpiceUsbDevice *device = g_hash_table_lookup(global_conn->usbDevices,
                                                 GINT_TO_POINTER(request->fileDescriptor));
    if (device == NULL) {
        LOGE("%s: USB device not found in hash table, not detaching", __FUNCTION__);
        return 0;
    }

    /* disconnect_device_async silently no-ops for an unconnected device; drop the entry. */
    if (!spice_usb_device_manager_is_device_connected(manager, device)) {
        LOGE("%s: no connected USB device on fd %d", __FUNCTION__, request->fileDescriptor);
        g_hash_table_remove(global_conn->usbDevices, GINT_TO_POINTER(request->fileDescriptor));
        return 0;
    }

    g_hash_table_remove(global_conn->usbDevices, GINT_TO_POINTER(request->fileDescriptor));
    LOGI("%s: Detaching USB device via spice_usb_device_manager_disconnect_device_async", __FUNCTION__);
    spice_usb_device_manager_disconnect_device_async(manager, device, NULL, disconnect_cb,
                                                     usb_async_refs_new(manager, global_conn->session,
                                                                        device));
    return 1;
}

JNIEXPORT JNICALL

jboolean Java_com_undatech_opaque_SpiceCommunicator_SpiceAttachUsbDeviceByFileDescriptor(
        JNIEnv *env,
        jobject obj,
        jint fileDescriptor
) {
    FdRequest *request = g_new(FdRequest, 1);
    request->fileDescriptor = fileDescriptor;
    return call_on_spice_main_loop(attach_usb_device_by_fd_on_main_loop, request) == 1;
}

JNIEXPORT JNICALL

jboolean Java_com_undatech_opaque_SpiceCommunicator_SpiceDetachUsbDeviceByFileDescriptor(
        JNIEnv *env,
        jobject obj,
        jint fileDescriptor
) {
    FdRequest *request = g_new(FdRequest, 1);
    request->fileDescriptor = fileDescriptor;
    return call_on_spice_main_loop(detach_usb_device_by_fd_on_main_loop, request) == 1;
}
