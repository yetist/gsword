/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-content-view.c: read-only rich content view
 */

#include "gsword-content-view.h"
#include "gsword-html-document.h"
#include "gsword-html-sanitizer.h"
#include "gsword-webkit-context.h"

#include <webkit/webkit.h>

#include <string.h>

struct _GswordContentView {
    GObject parent_instance;

    GtkWidget *widget;
    gdouble zoom;
    gchar *last_search;
    gchar *last_text;

    WebKitWebView *web_view;
    WebKitFindController *find_controller;
    gchar *base_uri;
    gchar *pending_html;
    gchar *pending_base;
    gchar *pending_module;
    gchar *pending_title;
    gchar *pending_fragment;
    gchar *pending_language;
    gboolean pending_module_html;
    guint pending_timeout_id;
    gchar *document_script;
    gboolean script_handler_registered;
};

enum {
    SIGNAL_LINK_ACTIVATED,
    SIGNAL_LOAD_CHANGED,
    SIGNAL_CRASHED,
    SIGNAL_SCRIPT_MESSAGE,
    SIGNAL_FIND_RESULT,
    N_SIGNALS
};

static guint signals[N_SIGNALS];

G_DEFINE_TYPE(GswordContentView, gsword_content_view, G_TYPE_OBJECT)

static gboolean ensure_webkit_backend(GswordContentView *self);

static const gchar *
content_view_css(void)
{
    return gsword_webkit_context_get_css(
        gsword_webkit_context_get_default());
}

static void
on_script_message(WebKitUserContentManager *manager, JSCValue *value,
                  gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);
    gchar *message = jsc_value_to_string(value);

    (void)manager;

    if (message != NULL) {
        g_signal_emit(self, signals[SIGNAL_SCRIPT_MESSAGE], 0, message);
        g_free(message);
    }
}

static void
on_web_load_changed(WebKitWebView *web_view, WebKitLoadEvent load_event,
                    gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);

    (void)web_view;

    g_signal_emit(self, signals[SIGNAL_LOAD_CHANGED], 0,
                  load_event == WEBKIT_LOAD_FINISHED);
    if (load_event == WEBKIT_LOAD_FINISHED && self->document_script != NULL)
        webkit_web_view_evaluate_javascript(web_view, self->document_script,
                                            -1, "gsword", NULL, NULL, NULL,
                                            NULL);
}

static gboolean
on_decide_policy(WebKitWebView *web_view,
                 WebKitPolicyDecision *decision,
                 WebKitPolicyDecisionType decision_type,
                 gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);
    WebKitNavigationAction *action;
    WebKitURIRequest *request;
    const gchar *uri;

    (void)web_view;

    if (decision_type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION)
        return FALSE;

    action = webkit_navigation_policy_decision_get_navigation_action(
        WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    request = webkit_navigation_action_get_request(action);
    uri = request != NULL ? webkit_uri_request_get_uri(request) : NULL;
    if (uri == NULL)
        return FALSE;

    if (self->base_uri != NULL && g_strcmp0(uri, self->base_uri) == 0)
        return FALSE;
    if (g_str_has_prefix(uri, "about:"))
        return FALSE;

    g_signal_emit(self, signals[SIGNAL_LINK_ACTIVATED], 0, uri);
    webkit_policy_decision_ignore(decision);
    return TRUE;
}

static void
on_web_process_terminated(WebKitWebView *web_view,
                          WebKitWebProcessTerminationReason reason,
                          gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);

    (void)web_view;
    (void)reason;

    g_signal_emit(self, signals[SIGNAL_CRASHED], 0);
}

static void
webkit_set_document(GswordContentView *self,
                    const gchar *html,
                    const gchar *base_uri)
{
    g_free(self->base_uri);
    self->base_uri = g_strdup(base_uri != NULL ? base_uri
                                               : "gsword://app/document");
    webkit_web_view_load_html(self->web_view, html, self->base_uri);
}

static gchar *
build_text_document(const gchar *text)
{
    gchar *escaped;
    gchar *body;
    gchar *document;

    escaped = g_markup_escape_text(text != NULL ? text : "", -1);
    body = g_strdup_printf("<pre class=\"gsword-plain\">%s</pre>", escaped);
    document = gsword_html_document_build(NULL, NULL, body,
                                          "gsword://app/document", NULL,
                                          content_view_css());

    g_free(body);
    g_free(escaped);
    return document;
}

static void
webkit_set_text(GswordContentView *self, const gchar *text)
{
    gchar *document = build_text_document(text);

    webkit_set_document(self, document, "gsword://app/document");
    g_free(document);
}

static void
clear_pending_document(GswordContentView *self)
{
    g_clear_pointer(&self->pending_html, g_free);
    g_clear_pointer(&self->pending_base, g_free);
    g_clear_pointer(&self->pending_module, g_free);
    g_clear_pointer(&self->pending_title, g_free);
    g_clear_pointer(&self->pending_fragment, g_free);
    g_clear_pointer(&self->pending_language, g_free);
    self->pending_module_html = FALSE;
}

static void
load_pending_document(GswordContentView *self)
{
    if (self->pending_timeout_id != 0) {
        g_source_remove(self->pending_timeout_id);
        self->pending_timeout_id = 0;
    }
    if (self->pending_module_html) {
        gchar *base = gsword_html_document_module_uri(self->pending_module);
        gchar *document = gsword_html_document_build(
            self->pending_title, self->pending_language,
            self->pending_fragment, base, self->pending_module,
            content_view_css());

        webkit_set_document(self, document, base);
        g_free(document);
        g_free(base);
    } else if (self->pending_html != NULL) {
        webkit_set_document(self, self->pending_html, self->pending_base);
    }
    clear_pending_document(self);
}

static void maybe_load_pending_document(GswordContentView *self);

static gboolean
pending_timeout(gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);

    self->pending_timeout_id = 0;
    maybe_load_pending_document(self);
    return G_SOURCE_REMOVE;
}

static void
schedule_pending_load(GswordContentView *self)
{
    if (self->pending_timeout_id == 0)
        self->pending_timeout_id = g_timeout_add(50, pending_timeout, self);
}

static void
maybe_load_pending_document(GswordContentView *self)
{
    if (self->pending_timeout_id != 0) {
        g_source_remove(self->pending_timeout_id);
        self->pending_timeout_id = 0;
    }
    if (self->pending_html == NULL && !self->pending_module_html)
        return;
    if (!gtk_widget_get_mapped(self->widget))
        return;
    if (gtk_widget_get_width(self->widget) <= 0 ||
        gtk_widget_get_height(self->widget) <= 0) {
        schedule_pending_load(self);
        return;
    }
    if (self->web_view == NULL && !ensure_webkit_backend(self))
        return;
    if (gtk_widget_get_width(GTK_WIDGET(self->web_view)) <= 0 ||
        gtk_widget_get_height(GTK_WIDGET(self->web_view)) <= 0) {
        schedule_pending_load(self);
        return;
    }
    load_pending_document(self);
}

static void
on_content_view_map(GtkWidget *widget, gpointer user_data)
{
    (void)widget;
    maybe_load_pending_document(GSWORD_CONTENT_VIEW(user_data));
}

static void
on_content_view_size_changed(GObject *object, GParamSpec *pspec,
                             gpointer user_data)
{
    (void)object;
    (void)pspec;
    maybe_load_pending_document(GSWORD_CONTENT_VIEW(user_data));
}

GtkWidget *
gsword_content_view_get_widget(GswordContentView *self)
{
    g_return_val_if_fail(GSWORD_IS_CONTENT_VIEW(self), NULL);

    return self->widget;
}

gchar *
gsword_content_view_dup_text(GswordContentView *self)
{
    g_return_val_if_fail(GSWORD_IS_CONTENT_VIEW(self), NULL);

    return g_strdup(self->last_text != NULL ? self->last_text : "");
}

void
gsword_content_view_set_manager(GswordContentView *self, GswManager *manager)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (manager != NULL) {
        gsword_webkit_context_register_manager(
            gsword_webkit_context_get_default(), manager);
    }
}

void
gsword_content_view_set_text(GswordContentView *self, const gchar *text)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));
    if (self->widget == NULL)
        return;

    g_free(self->last_text);
    self->last_text = g_strdup(text != NULL ? text : "");
    g_clear_pointer(&self->last_search, g_free);
    clear_pending_document(self);

    if (self->web_view != NULL) {
        webkit_set_text(self, text);
        return;
    }
    if (!gtk_widget_get_mapped(self->widget) ||
        gtk_widget_get_width(self->widget) <= 0 ||
        gtk_widget_get_height(self->widget) <= 0) {
        self->pending_html = build_text_document(text);
        self->pending_base = g_strdup("gsword://app/document");
        schedule_pending_load(self);
        return;
    }
    if (ensure_webkit_backend(self))
        webkit_set_text(self, text);
}

void
gsword_content_view_set_html(GswordContentView *self,
                             const gchar *html,
                             const gchar *base_uri)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));
    if (self->widget == NULL)
        return;

    g_free(self->last_text);
    self->last_text = gsword_html_to_text(html);
    g_clear_pointer(&self->last_search, g_free);
    clear_pending_document(self);

    if (!gtk_widget_get_mapped(self->widget) ||
        gtk_widget_get_width(self->widget) <= 0 ||
        gtk_widget_get_height(self->widget) <= 0) {
        self->pending_html = g_strdup(html != NULL ? html : "");
        self->pending_base = g_strdup(base_uri);
        schedule_pending_load(self);
        return;
    }
    if (ensure_webkit_backend(self))
        webkit_set_document(self, html != NULL ? html : "", base_uri);
}

void
gsword_content_view_set_module_html_with_language(
    GswordContentView *self, const gchar *module_name, const gchar *title,
    const gchar *fragment, const gchar *language)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));
    g_return_if_fail(module_name != NULL);
    if (self->widget == NULL)
        return;

    g_free(self->last_text);
    self->last_text = gsword_html_to_text(fragment);
    g_clear_pointer(&self->last_search, g_free);
    clear_pending_document(self);

    if (!gtk_widget_get_mapped(self->widget) ||
        gtk_widget_get_width(self->widget) <= 0 ||
        gtk_widget_get_height(self->widget) <= 0) {
        self->pending_module_html = TRUE;
        self->pending_module = g_strdup(module_name);
        self->pending_title = g_strdup(title);
        self->pending_fragment = g_strdup(fragment);
        self->pending_language = g_strdup(language);
        schedule_pending_load(self);
        return;
    }
    if (ensure_webkit_backend(self)) {
        gchar *base = gsword_html_document_module_uri(module_name);
        gchar *document = gsword_html_document_build(
            title, language, fragment, base, module_name,
            content_view_css());

        webkit_set_document(self, document, base);
        g_free(document);
        g_free(base);
    }
}

void
gsword_content_view_set_module_html(GswordContentView *self,
                                    const gchar *module_name,
                                    const gchar *title,
                                    const gchar *fragment)
{
    gsword_content_view_set_module_html_with_language(
        self, module_name, title, fragment, NULL);
}

void
gsword_content_view_add_document_script(GswordContentView *self,
                                        const gchar *script)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    g_free(self->document_script);
    self->document_script = g_strdup(script);
}

void
gsword_content_view_evaluate_javascript(GswordContentView *self,
                                        const gchar *script)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (self->web_view != NULL && script != NULL)
        webkit_web_view_evaluate_javascript(self->web_view, script, -1,
                                            "gsword", NULL, NULL, NULL, NULL);
}

void
gsword_content_view_copy_selection(GswordContentView *self)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (self->web_view != NULL)
        webkit_web_view_execute_editing_command(self->web_view, "Copy");
}

void
gsword_content_view_set_zoom(GswordContentView *self, gdouble zoom)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    self->zoom = CLAMP(zoom, 0.5, 4.0);
    if (self->web_view != NULL)
        webkit_web_view_set_zoom_level(self->web_view, self->zoom);
}

void
gsword_content_view_find(GswordContentView *self,
                         const gchar *text,
                         gboolean forward)
{
    gboolean new_search;

    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (text == NULL || *text == '\0') {
        gsword_content_view_find_stop(self);
        return;
    }

    new_search = self->last_search == NULL ||
                 g_strcmp0(self->last_search, text) != 0;
    if (new_search) {
        g_free(self->last_search);
        self->last_search = g_strdup(text);
    }
    if (self->web_view == NULL)
        return;

    {
        WebKitFindController *controller =
            webkit_web_view_get_find_controller(self->web_view);

        if (new_search) {
            guint32 options = WEBKIT_FIND_OPTIONS_CASE_INSENSITIVE |
                              WEBKIT_FIND_OPTIONS_WRAP_AROUND;

            if (!forward)
                options |= WEBKIT_FIND_OPTIONS_BACKWARDS;
            webkit_find_controller_search(controller, text, options, 1000);
        } else if (forward) {
            webkit_find_controller_search_next(controller);
        } else {
            webkit_find_controller_search_previous(controller);
        }
    }
}

void
gsword_content_view_find_next(GswordContentView *self)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (self->last_search != NULL)
        gsword_content_view_find(self, self->last_search, TRUE);
}

void
gsword_content_view_find_previous(GswordContentView *self)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (self->last_search != NULL)
        gsword_content_view_find(self, self->last_search, FALSE);
}

void
gsword_content_view_find_stop(GswordContentView *self)
{
    g_return_if_fail(GSWORD_IS_CONTENT_VIEW(self));

    if (self->web_view != NULL) {
        WebKitFindController *controller =
            webkit_web_view_get_find_controller(self->web_view);

        webkit_find_controller_search_finish(controller);
    }
    g_clear_pointer(&self->last_search, g_free);
}

static void
on_widget_destroy(GtkWidget *widget, gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);

    (void)widget;

    if (self->web_view != NULL) {
        g_signal_handlers_disconnect_by_data(self->web_view, self);
        self->web_view = NULL;
    }
    self->find_controller = NULL;
    g_clear_pointer(&self->base_uri, g_free);
    g_clear_pointer(&self->document_script, g_free);
    if (self->pending_timeout_id != 0) {
        g_source_remove(self->pending_timeout_id);
        self->pending_timeout_id = 0;
    }
    clear_pending_document(self);

    self->widget = NULL;
}

static void
gsword_content_view_dispose(GObject *object)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(object);

    if (self->web_view != NULL) {
        g_signal_handlers_disconnect_by_data(self->web_view, self);
        webkit_web_view_stop_loading(self->web_view);
        self->web_view = NULL;
    }
    self->find_controller = NULL;
    g_clear_pointer(&self->base_uri, g_free);
    g_clear_pointer(&self->document_script, g_free);
    if (self->pending_timeout_id != 0) {
        g_source_remove(self->pending_timeout_id);
        self->pending_timeout_id = 0;
    }
    clear_pending_document(self);

    self->widget = NULL;
    g_clear_pointer(&self->last_search, g_free);
    g_clear_pointer(&self->last_text, g_free);

    G_OBJECT_CLASS(gsword_content_view_parent_class)->dispose(object);
}

static void
gsword_content_view_class_init(GswordContentViewClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);

    object_class->dispose = gsword_content_view_dispose;

    signals[SIGNAL_LINK_ACTIVATED] =
        g_signal_new("link-activated",
                     G_TYPE_FROM_CLASS(klass),
                     G_SIGNAL_RUN_LAST,
                     0, NULL, NULL, NULL,
                     G_TYPE_NONE, 1, G_TYPE_STRING);
    signals[SIGNAL_LOAD_CHANGED] =
        g_signal_new("load-changed",
                     G_TYPE_FROM_CLASS(klass),
                     G_SIGNAL_RUN_LAST,
                     0, NULL, NULL, NULL,
                     G_TYPE_NONE, 1, G_TYPE_BOOLEAN);
    signals[SIGNAL_CRASHED] =
        g_signal_new("crashed",
                     G_TYPE_FROM_CLASS(klass),
                     G_SIGNAL_RUN_LAST,
                     0, NULL, NULL, NULL,
                     G_TYPE_NONE, 0);
    signals[SIGNAL_FIND_RESULT] =
        g_signal_new("find-result",
                     G_TYPE_FROM_CLASS(klass),
                     G_SIGNAL_RUN_LAST,
                     0, NULL, NULL, NULL,
                     G_TYPE_NONE, 2, G_TYPE_BOOLEAN, G_TYPE_UINT);
    signals[SIGNAL_SCRIPT_MESSAGE] =
        g_signal_new("script-message",
                     G_TYPE_FROM_CLASS(klass),
                     G_SIGNAL_RUN_LAST,
                     0, NULL, NULL, NULL,
                     G_TYPE_NONE, 1, G_TYPE_STRING);
}

static void
gsword_content_view_init(GswordContentView *self)
{
    self->zoom = 1.0;
}

static void
on_find_found(WebKitFindController *controller, guint match_count,
              gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);

    (void)controller;
    g_signal_emit(self, signals[SIGNAL_FIND_RESULT], 0, TRUE, match_count);
}

static void
on_find_failed(WebKitFindController *controller, gpointer user_data)
{
    GswordContentView *self = GSWORD_CONTENT_VIEW(user_data);

    (void)controller;
    g_signal_emit(self, signals[SIGNAL_FIND_RESULT], 0, FALSE, 0);
}

static gboolean
ensure_webkit_backend(GswordContentView *self)
{
    WebKitSettings *settings;
    WebKitWebView *view;

    if (self->web_view != NULL)
        return TRUE;
    if (self->widget == NULL)
        return FALSE;

    gsword_webkit_context_get_default();

    view = WEBKIT_WEB_VIEW(webkit_web_view_new());
    settings = webkit_settings_new();
    /*
     * JavaScript stays enabled so the application can use
     * webkit_web_view_evaluate_javascript() for the reader bridge. Module
     * scripts are removed by the sanitizer and the document CSP forbids
     * script execution.
     */
    webkit_settings_set_enable_javascript(settings, TRUE);
    webkit_settings_set_enable_webgl(settings, FALSE);
    webkit_settings_set_enable_media(settings, FALSE);
    webkit_settings_set_enable_media_stream(settings, FALSE);
    webkit_settings_set_enable_mediasource(settings, FALSE);
    webkit_settings_set_enable_encrypted_media(settings, FALSE);
    webkit_settings_set_enable_page_cache(settings, FALSE);
    webkit_settings_set_enable_html5_local_storage(settings, FALSE);
    webkit_settings_set_enable_developer_extras(
        settings, g_getenv("GSWORD_WEBKIT_INSPECTOR") != NULL);
    webkit_web_view_set_settings(view, settings);
    g_object_unref(settings);

    gtk_widget_set_hexpand(GTK_WIDGET(view), TRUE);
    gtk_widget_set_vexpand(GTK_WIDGET(view), TRUE);
    {
        GdkRGBA background = { 1.0, 1.0, 1.0, 1.0 };

        webkit_web_view_set_background_color(view, &background);
    }

    g_signal_connect(view, "load-changed",
                     G_CALLBACK(on_web_load_changed), self);
    g_signal_connect(view, "decide-policy",
                     G_CALLBACK(on_decide_policy), self);
    g_signal_connect(view, "web-process-terminated",
                     G_CALLBACK(on_web_process_terminated), self);
    self->find_controller = webkit_web_view_get_find_controller(view);
    g_signal_connect(self->find_controller, "found-text",
                     G_CALLBACK(on_find_found), self);
    g_signal_connect(self->find_controller, "failed-to-find-text",
                     G_CALLBACK(on_find_failed), self);
    {
        WebKitUserContentManager *manager =
            webkit_web_view_get_user_content_manager(view);

        if (!self->script_handler_registered) {
            webkit_user_content_manager_register_script_message_handler(
                manager, "gsword", "gsword");
            g_signal_connect(manager, "script-message-received::gsword",
                             G_CALLBACK(on_script_message), self);
            self->script_handler_registered = TRUE;
        }
    }

    self->web_view = view;
    gtk_stack_add_child(GTK_STACK(self->widget), GTK_WIDGET(view));
    gtk_widget_set_visible(GTK_WIDGET(view), TRUE);
    gtk_stack_set_visible_child(GTK_STACK(self->widget), GTK_WIDGET(view));
    webkit_web_view_set_zoom_level(view, self->zoom);
    g_clear_pointer(&self->last_search, g_free);
    return TRUE;
}

GswordContentView *
gsword_content_view_new(void)
{
    GswordContentView *self;

    self = g_object_new(GSWORD_TYPE_CONTENT_VIEW, NULL);
    self->widget = gtk_stack_new();
    gtk_widget_set_hexpand(self->widget, TRUE);
    gtk_widget_set_vexpand(self->widget, TRUE);
    gtk_stack_set_transition_type(GTK_STACK(self->widget),
                                  GTK_STACK_TRANSITION_TYPE_NONE);
    gtk_stack_set_hhomogeneous(GTK_STACK(self->widget), FALSE);
    gtk_stack_set_vhomogeneous(GTK_STACK(self->widget), FALSE);
    g_signal_connect_object(self->widget, "destroy",
                            G_CALLBACK(on_widget_destroy), self, 0);
    g_signal_connect_object(self->widget, "map",
                            G_CALLBACK(on_content_view_map), self, 0);
    g_signal_connect_object(self->widget, "notify::width",
                            G_CALLBACK(on_content_view_size_changed), self, 0);
    g_signal_connect_object(self->widget, "notify::height",
                            G_CALLBACK(on_content_view_size_changed), self, 0);

    return self;
}
