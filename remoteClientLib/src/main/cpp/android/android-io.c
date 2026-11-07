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

#include <android/bitmap.h>

#include "android-spice-widget.h"
#include "android-spice-widget-priv.h"
#include "win32keymap.h"
#include "android-io.h"
#include "android-service.h"
#include "spice/vd_agent.h"

JNIEXPORT void JNICALL
Java_com_undatech_opaque_SpiceCommunicator_UpdateBitmap (JNIEnv* env, jobject obj, jobject bitmap, gint x, gint y, gint width, gint height) {
    uchar* pixels;
    if (global_display == NULL) {
        return;
    }
    SpiceDisplayPrivate *d = SPICE_DISPLAY_GET_PRIVATE(global_display);

    AndroidBitmapInfo info;
    // AndroidBitmap_* report failure by leaving a Java exception pending; this thread
    // stays attached, so drop it rather than poisoning the next JVM entry.
    if (AndroidBitmap_getInfo(env, bitmap, &info) < 0) {
        clear_pending_exception(env);
        return;
    }

    if (AndroidBitmap_lockPixels(env, bitmap, (void**)&pixels) < 0) {
        clear_pending_exception(env);
        __android_log_write(ANDROID_LOG_ERROR, "android-io", "AndroidBitmap_lockPixels() failed!");
        return;
    }

    int slen = d->stride;
    int dlen = info.stride;
    uchar *sourcepix = (uchar*) &d->data[(slen * y) + (x * 4)];
    uchar *destpix   = (uchar*) &pixels[(dlen * y) + (x * 4)];

    for (int i = 0; i < height; i++) {
        for (int j = 0; j < width * 4; j += 4) {
            destpix[j + 0] = sourcepix[j + 2];
            destpix[j + 1] = sourcepix[j + 1];
            destpix[j + 2] = sourcepix[j + 0];
            destpix[j + 3] = 0xff;
        }
        sourcepix = sourcepix + slen;
        destpix   = destpix + dlen;
    }

    AndroidBitmap_unlockPixels(env, bitmap);
}

int win32key2spice (int keycode)
{
    int newKeyCode = keymap_win322xtkbd[keycode];
    /*
    char buf[100];
    snprintf (buf, 100, "Converted win32 key: %d to linux key: %d", keycode, newKeyCode);
    __android_log_write(ANDROID_LOG_DEBUG, "android-io", buf);
    */
    return newKeyCode;
}

static int update_mask (int button, gboolean down) {
    static int mask;
    int update = 0;
    if (button == SPICE_MOUSE_BUTTON_LEFT)
        update = SPICE_MOUSE_BUTTON_MASK_LEFT;
    else if (button == SPICE_MOUSE_BUTTON_MIDDLE)
        update = SPICE_MOUSE_BUTTON_MASK_MIDDLE;
    else if (button == SPICE_MOUSE_BUTTON_RIGHT)
        update = SPICE_MOUSE_BUTTON_MASK_RIGHT;
    if (down) {
        mask |= update;
    } else {
        mask &= ~update;
    }
    return mask;
}


/* JNI functions related to input (keyboard, mouse), and output (display). */
/***************************************************************************/


/* spice-gtk calls from JNI methods must run on the thread running the session's
 * GMainLoop; work queued onto it self-drops once the loop stops or a newer session starts. */

typedef struct {
    guint generation;
} SpiceMainLoopRequest;

static void invoke_on_spice_main_loop(GSourceFunc func, gpointer data, GDestroyNotify free_fn) {
    spice_dispatch_guard_lock();
    if (!spice_main_loop_is_running()) {
        spice_dispatch_guard_unlock();
        if (free_fn != NULL) {
            free_fn(data);
        } else {
            g_free(data);
        }
        return;
    }
    ((SpiceMainLoopRequest *) data)->generation = spice_session_generation();
    g_main_context_invoke(NULL, func, data);
    spice_dispatch_guard_unlock();
}

typedef struct {
    guint generation;
    gint x, y;
} SpiceResolutionRequest;

typedef struct {
    guint generation;
    gboolean down;
    jint keycode;
} SpiceKeyEventRequest;

typedef struct {
    guint generation;
    jint x, y, type;
    gboolean relative;
} SpiceButtonEventRequest;

typedef struct {
    guint generation;
    gchar *text;
} SpiceClipboardRequest;

static void spice_clipboard_request_free(gpointer data) {
    SpiceClipboardRequest *req = (SpiceClipboardRequest *) data;
    g_free(req->text);
    g_free(req);
}

static gboolean spice_request_resolution(gpointer data) {
    SpiceResolutionRequest *req = (SpiceResolutionRequest *) data;
    SpiceDisplay* display = global_display;
    if (req->generation != spice_session_generation() || display == NULL) {
        g_free(req);
        return FALSE;
    }
    SpiceDisplayPrivate *d = SPICE_DISPLAY_GET_PRIVATE(display);
    if (SPICE_IS_MAIN_CHANNEL(d->main)) {
        spice_main_channel_update_display_enabled(d->main, get_display_id(display), TRUE, FALSE);
        spice_main_channel_update_display(d->main, get_display_id(display), 0, 0, req->x, req->y, TRUE);
        spice_main_channel_send_monitor_config(d->main);
    }
    g_free(req);
    return FALSE;
}

JNIEXPORT void JNICALL
Java_com_undatech_opaque_SpiceCommunicator_SpiceRequestResolution(JNIEnv* env, jobject obj, jint x, jint y) {
    __android_log_write(ANDROID_LOG_INFO, "android-io", "SpiceRequestResolution");
    SpiceResolutionRequest *req = g_new(SpiceResolutionRequest, 1);
    req->x = x;
    req->y = y;
    invoke_on_spice_main_loop(spice_request_resolution, req, NULL);
}

static gboolean spice_key_event(gpointer data) {
    SpiceKeyEventRequest *req = (SpiceKeyEventRequest *) data;
    SpiceDisplay* display = global_display;
    if (req->generation != spice_session_generation() || display == NULL) {
        g_free(req);
        return FALSE;
    }
    SpiceDisplayPrivate* d = SPICE_DISPLAY_GET_PRIVATE(display);

    SPICE_DEBUG("%s %s: keycode: %d", __FUNCTION__, "Key", req->keycode);

    if (d->inputs) {
        send_key(display, req->keycode, req->down ? 1 : 0);
    }
    g_free(req);
    return FALSE;
}

JNIEXPORT void JNICALL
Java_com_undatech_opaque_SpiceCommunicator_SpiceKeyEvent(JNIEnv * env, jobject  obj, jboolean down, jint hardware_keycode) {
    SpiceKeyEventRequest *req = g_new(SpiceKeyEventRequest, 1);
    req->down = down;
    req->keycode = hardware_keycode;
    invoke_on_spice_main_loop(spice_key_event, req, NULL);
}

static gboolean spice_button_event(gpointer data) {
    SpiceButtonEventRequest *req = (SpiceButtonEventRequest *) data;
    SpiceDisplay* display = global_display;
    if (req->generation != spice_session_generation() || display == NULL) {
        g_free(req);
        return FALSE;
    }
    SpiceDisplayPrivate *d = SPICE_DISPLAY_GET_PRIVATE(display);

    if (d->inputs) {
        gboolean down = (req->type & PTRFLAGS_DOWN) != 0;
        int mouseButton = req->type &~ PTRFLAGS_DOWN;
        int newMask = update_mask (mouseButton, down);

        switch (d->mouse_mode) {
        case SPICE_MOUSE_MODE_CLIENT:
            //__android_log_write(ANDROID_LOG_DEBUG, "android-io", "spice mouse mode client");
            if (req->relative) {
                __android_log_write(ANDROID_LOG_ERROR, "android-io",
                                            "Relative mouse events sent in mouse mode client.");
                uiCallbackMouseMode(false);
            } else if (req->x >= 0 && req->x < d->width && req->y >= 0 && req->y < d->height) {
                spice_inputs_position(d->inputs, req->x, req->y, d->channel_id, newMask);
            } else {
                __android_log_write(ANDROID_LOG_ERROR, "android-io",
                                            "Absolute coordinates outside server resolution.");
            }
            break;
        case SPICE_MOUSE_MODE_SERVER:
            //__android_log_write(ANDROID_LOG_DEBUG, "android-io", "spice mouse mode server");
            if (!req->relative) {
                __android_log_write(ANDROID_LOG_ERROR, "android-io",
                                            "Absolute mouse event sent in mouse mode server");
                uiCallbackMouseMode(true);
            } else {
                spice_inputs_motion(d->inputs, req->x, req->y, newMask);
                d->mouse_last_x = d->mouse_last_x == -1 ? 0 : d->mouse_last_x - req->x;
                d->mouse_last_y = d->mouse_last_y == -1 ? 0 : d->mouse_last_y - req->y;
            }
            break;
        default:
            g_warn_if_reached();
            break;
        }

        if (mouseButton != SPICE_MOUSE_BUTTON_INVALID) {
            if (down) {
                //__android_log_write(ANDROID_LOG_DEBUG, "android-io", "Button press");
                spice_inputs_button_press(d->inputs, mouseButton, newMask);
            } else {
                //__android_log_write(ANDROID_LOG_DEBUG, "android-io", "Button release");
                spice_inputs_button_release(d->inputs, mouseButton, newMask);
            }
        }
    }
    g_free(req);
    return FALSE;
}

JNIEXPORT void JNICALL
Java_com_undatech_opaque_SpiceCommunicator_SpiceButtonEvent(JNIEnv * env, jobject  obj, jint x,
                                                            jint y, jint metaState, jint type,
                                                            jboolean relative) {
    SpiceButtonEventRequest *req = g_new(SpiceButtonEventRequest, 1);
    req->x = x;
    req->y = y;
    req->type = type;
    req->relative = relative;
    invoke_on_spice_main_loop(spice_button_event, req, NULL);
}

static gboolean spice_client_cut_text(gpointer data) {
    SpiceClipboardRequest *req = (SpiceClipboardRequest *) data;
    SpiceDisplay* display = global_display;
    if (req->generation != spice_session_generation() || display == NULL) {
        spice_clipboard_request_free(req);
        return FALSE;
    }
    SpiceDisplayPrivate *d = SPICE_DISPLAY_GET_PRIVATE(display);
    if (SPICE_IS_MAIN_CHANNEL(d->main)) {
        spice_clipboard_selection_grab(d->main, (const guchar *) req->text, strlen(req->text));
    }
    spice_clipboard_request_free(req);
    return FALSE;
}

JNIEXPORT void JNICALL
Java_com_undatech_opaque_SpiceCommunicator_SpiceClientCutText(JNIEnv *env, jobject obj, jstring text) {
    __android_log_write(ANDROID_LOG_INFO, "android-io", "SpiceClientCutText");
    // GetStringChars + g_utf16_to_utf8, not GetStringUTFChars: JNI's "UTF-8" is
    // modified UTF-8 (CESU-8), which mangles non-BMP characters such as emoji.
    jsize len = (*env)->GetStringLength(env, text);
    if (len == 0) {
        return;
    }
    const jchar *chars = (*env)->GetStringChars(env, text, NULL);
    if (chars == NULL) {
        return;
    }
    GError *error = NULL;
    gchar *utf8 = g_utf16_to_utf8((const gunichar2 *) chars, len, NULL, NULL, &error);
    (*env)->ReleaseStringChars(env, text, chars);
    if (utf8 == NULL) {
        __android_log_print(ANDROID_LOG_ERROR, "android-io", "UTF-16 to UTF-8 conversion failed: %s",
                            error != NULL ? error->message : "unknown");
        g_clear_error(&error);
        return;
    }
    SpiceClipboardRequest *req = g_new(SpiceClipboardRequest, 1);
    req->text = utf8;
    invoke_on_spice_main_loop(spice_client_cut_text, req, spice_clipboard_request_free);
}

/* Callbacks to the UI layer to draw screen updates and invalidate part of the screen,
 * or to request a new bitmap. Dispatching and exception handling live in
 * call_spice_communicator. */

void uiCallbackInvalidate (SpiceDisplayPrivate *d, gint x, gint y, gint w, gint h) {
    // Tell the UI that it needs to send in the bitmap to be updated and to redraw.
    call_spice_communicator(jni_graphics_update, 0, x, y, w, h);
}

void uiCallbackSettingsChanged (gint instance, gint width, gint height, gint bpp) {
    // Ask for a new bitmap from the UI.
    call_spice_communicator(jni_settings_changed, instance, width, height, bpp);
}

void uiCallbackMouseMode(gboolean relative) {
    call_spice_communicator(jni_mouse_mode, relative);
}

void uiCallbackShowMessage(const gchar *message_text) {
    __android_log_write(ANDROID_LOG_DEBUG, "android-io", "uiCallbackShowMessage");
    jstring jmessage = new_java_string(message_text);
    if (jmessage != NULL) {
        call_spice_communicator(jni_show_message, jmessage);
    }
}
