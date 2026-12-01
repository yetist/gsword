/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-webkit-context.c: shared WebKitGTK context and gsword:// scheme
 */

#include "gsword-webkit-context.h"
#include "gsword-html-document.h"
#include "gsword-webkit-path.h"

#include <webkit/webkit.h>
#include <gio/gio.h>
#include <string.h>
#include <stdlib.h>

struct _GswordWebKitContext {
    GObject parent_instance;

    GHashTable *module_roots; /* name -> absolute root */
    gchar *css;
};

G_DEFINE_TYPE(GswordWebKitContext, gsword_webkit_context, G_TYPE_OBJECT)

static GswordWebKitContext *default_context;

GswordWebKitContext *
gsword_webkit_context_get_default(void)
{
    if (g_once_init_enter(&default_context)) {
        GswordWebKitContext *context =
            g_object_new(GSWORD_TYPE_WEBKIT_CONTEXT, NULL);

        g_once_init_leave(&default_context, context);
    }
    return default_context;
}

static gchar *
content_type_for_path(const gchar *path)
{
    const gchar *dot = strrchr(path, '.');
    gboolean uncertain = FALSE;
    gchar *guessed;
    gchar *mime;

    if (dot != NULL) {
        if (g_ascii_strcasecmp(dot, ".css") == 0)
            return g_strdup("text/css");
        if (g_ascii_strcasecmp(dot, ".svg") == 0)
            return g_strdup("image/svg+xml");
        if (g_ascii_strcasecmp(dot, ".png") == 0)
            return g_strdup("image/png");
        if (g_ascii_strcasecmp(dot, ".jpg") == 0 ||
            g_ascii_strcasecmp(dot, ".jpeg") == 0)
            return g_strdup("image/jpeg");
        if (g_ascii_strcasecmp(dot, ".gif") == 0)
            return g_strdup("image/gif");
        if (g_ascii_strcasecmp(dot, ".webp") == 0)
            return g_strdup("image/webp");
        if (g_ascii_strcasecmp(dot, ".html") == 0 ||
            g_ascii_strcasecmp(dot, ".htm") == 0)
            return g_strdup("text/html");
        if (g_ascii_strcasecmp(dot, ".woff") == 0)
            return g_strdup("font/woff");
        if (g_ascii_strcasecmp(dot, ".woff2") == 0)
            return g_strdup("font/woff2");
    }

    guessed = g_content_type_guess(path, NULL, 0, &uncertain);
    mime = guessed != NULL ? g_content_type_get_mime_type(guessed) : NULL;
    g_free(guessed);
    return mime != NULL ? mime : g_strdup("application/octet-stream");
}

static void
serve_memory(WebKitURISchemeRequest *request,
             const gchar *data,
             gsize length,
             const gchar *content_type)
{
    GInputStream *stream;
    gpointer copy;

    copy = g_malloc(length);
    memcpy(copy, data, length);
    stream = g_memory_input_stream_new_from_data(copy, length, g_free);
    webkit_uri_scheme_request_finish(request, stream, (gint64)length,
                                     content_type);
    g_object_unref(stream);
}

static void
serve_file(WebKitURISchemeRequest *request, const gchar *path)
{
    GError *error = NULL;
    GFile *file;
    GFileInfo *info;
    GFileInputStream *stream;
    gchar *content_type;

    file = g_file_new_for_path(path);
    info = g_file_query_info(file,
                             G_FILE_ATTRIBUTE_STANDARD_SIZE ","
                             G_FILE_ATTRIBUTE_STANDARD_TYPE,
                             G_FILE_QUERY_INFO_NONE, NULL, &error);
    if (info == NULL) {
        webkit_uri_scheme_request_finish_error(request, error);
        g_error_free(error);
        g_object_unref(file);
        return;
    }

    stream = g_file_read(file, NULL, &error);
    if (stream == NULL) {
        webkit_uri_scheme_request_finish_error(request, error);
        g_error_free(error);
        g_object_unref(info);
        g_object_unref(file);
        return;
    }

    content_type = content_type_for_path(path);
    webkit_uri_scheme_request_finish(request, G_INPUT_STREAM(stream),
                                     g_file_info_get_size(info),
                                     content_type);
    g_free(content_type);
    g_object_unref(stream);
    g_object_unref(info);
    g_object_unref(file);
}

static void
serve_not_found(WebKitURISchemeRequest *request, const gchar *what)
{
    GError *error;

    error = g_error_new(G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
                        "gsword resource not found: %s", what);
    webkit_uri_scheme_request_finish_error(request, error);
    g_error_free(error);
}

static void
on_uri_scheme_request(WebKitURISchemeRequest *request, gpointer user_data)
{
    GswordWebKitContext *self = GSWORD_WEBKIT_CONTEXT(user_data);
    const gchar *uri = webkit_uri_scheme_request_get_uri(request);
    GUri *parsed;
    GError *error = NULL;
    const gchar *host;
    const gchar *path;
    gchar *decoded = NULL;

    parsed = g_uri_parse(uri, G_URI_FLAGS_NONE, &error);
    if (parsed == NULL) {
        serve_not_found(request, uri);
        g_clear_error(&error);
        return;
    }

    host = g_uri_get_host(parsed);
    path = g_uri_get_path(parsed);
    if (path != NULL)
        decoded = g_uri_unescape_string(path, NULL);

    if (g_strcmp0(host, "app") == 0 && decoded != NULL) {
        if (g_strcmp0(decoded, "/theme.css") == 0) {
            serve_memory(request, self->css, strlen(self->css), "text/css");
        } else if (g_strcmp0(decoded, "/document") == 0) {
            static const gchar empty_document[] =
                "<!doctype html><html><head><meta charset=\"utf-8\">"
                "</head><body></body></html>";

            serve_memory(request, empty_document, strlen(empty_document),
                         "text/html");
        } else {
            serve_not_found(request, uri);
        }
        g_free(decoded);
        g_uri_unref(parsed);
        return;
    }

    if (g_strcmp0(host, "module") == 0 && decoded != NULL) {
        const gchar *relative = decoded;
        const gchar *slash;
        gchar *module_name;

        while (*relative == '/')
            relative++;
        slash = strchr(relative, '/');
        if (slash == NULL) {
            serve_not_found(request, uri);
            g_free(decoded);
            g_uri_unref(parsed);
            return;
        }

        module_name = g_strndup(relative, (gsize)(slash - relative));
        relative = slash + 1;

        {
            const gchar *root = g_hash_table_lookup(self->module_roots,
                                                    module_name);
            gchar *resolved = root != NULL
                            ? gsword_webkit_resolve_module_path(root, relative)
                            : NULL;

            if (resolved == NULL)
                serve_not_found(request, uri);
            else {
                serve_file(request, resolved);
                g_free(resolved);
            }
        }

        g_free(module_name);
        g_free(decoded);
        g_uri_unref(parsed);
        return;
    }

    serve_not_found(request, uri);
    g_free(decoded);
    g_uri_unref(parsed);
}

void
gsword_webkit_context_register_module(GswordWebKitContext *self,
                                      const gchar *name,
                                      const gchar *data_path)
{
    gchar *root;
    gchar *real;
    gchar *stored;

    g_return_if_fail(GSWORD_IS_WEBKIT_CONTEXT(self));
    g_return_if_fail(name != NULL);

    root = gsword_webkit_module_root_from_data_path(data_path);
    if (root == NULL)
        return;

    real = realpath(root, NULL);
    g_free(root);
    if (real == NULL)
        return;

    stored = g_strdup(real);
    free(real);
    g_hash_table_replace(self->module_roots, g_strdup(name), stored);
}

void
gsword_webkit_context_register_manager(GswordWebKitContext *self,
                                       GswManager *manager)
{
    GPtrArray *infos;

    g_return_if_fail(GSWORD_IS_WEBKIT_CONTEXT(self));
    g_return_if_fail(GSW_IS_MANAGER(manager));

    infos = gsw_manager_get_module_infos(manager);
    for (guint i = 0; i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);

        gsword_webkit_context_register_module(
            self,
            gsw_module_info_get_name(info),
            gsw_module_info_get_absolute_data_path(info));
    }
    g_ptr_array_unref(infos);
}

gboolean
gsword_webkit_context_has_module(GswordWebKitContext *self,
                                 const gchar *name)
{
    g_return_val_if_fail(GSWORD_IS_WEBKIT_CONTEXT(self), FALSE);

    return name != NULL &&
           g_hash_table_contains(self->module_roots, name);
}

void
gsword_webkit_context_set_css(GswordWebKitContext *self, const gchar *css)
{
    g_return_if_fail(GSWORD_IS_WEBKIT_CONTEXT(self));

    g_free(self->css);
    self->css = g_strdup(css != NULL ? css
                                    : gsword_html_document_default_css());
}

const gchar *
gsword_webkit_context_get_css(GswordWebKitContext *self)
{
    g_return_val_if_fail(GSWORD_IS_WEBKIT_CONTEXT(self), NULL);

    return self->css;
}

static void
gsword_webkit_context_dispose(GObject *object)
{
    GswordWebKitContext *self = GSWORD_WEBKIT_CONTEXT(object);

    g_clear_pointer(&self->module_roots, g_hash_table_unref);
    g_clear_pointer(&self->css, g_free);

    G_OBJECT_CLASS(gsword_webkit_context_parent_class)->dispose(object);
}

static void
gsword_webkit_context_class_init(GswordWebKitContextClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);

    object_class->dispose = gsword_webkit_context_dispose;
}

static void
gsword_webkit_context_init(GswordWebKitContext *self)
{
    WebKitWebContext *context = webkit_web_context_get_default();
    WebKitSecurityManager *security_manager;

    self->module_roots = g_hash_table_new_full(g_str_hash, g_str_equal,
                                               g_free, g_free);
    self->css = g_strdup(gsword_html_document_default_css());

    webkit_web_context_register_uri_scheme(context, "gsword",
                                           on_uri_scheme_request,
                                           g_object_ref(self),
                                           g_object_unref);
    security_manager = webkit_web_context_get_security_manager(context);
    webkit_security_manager_register_uri_scheme_as_local(security_manager,
                                                         "gsword");
    webkit_security_manager_register_uri_scheme_as_cors_enabled(
        security_manager, "gsword");
    webkit_web_context_set_spell_checking_enabled(context, FALSE);
}
