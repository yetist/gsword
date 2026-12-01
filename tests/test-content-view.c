/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-content-view.c: GswordContentView backend tests
 */

#include "gsword-content-view.h"
#include "gsword-webkit-context.h"

#include <webkit/webkit.h>
#include <jsc/jsc.h>

#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <string.h>

typedef struct {
    GtkApplication *app;
    GtkWidget *window;
    GswordContentView *view;
    gchar *module_dir;
    gchar *link_uri;
    gchar *script_message;
    gboolean load_finished;
    gboolean find_found;
    guint find_count;
} Fixture;

static Fixture fixture;

static const gchar one_pixel_png[] =
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mNk"
    "+A8AAQUBAScY42YAAAAASUVORK5CYII=";

static void
test_plain_text(void)
{
    GswordContentView *view;
    gchar *text;

    view = gsword_content_view_new();
    g_assert_nonnull(view);
    g_assert_nonnull(gsword_content_view_get_widget(view));

    gsword_content_view_set_text(view, "alpha beta");
    text = gsword_content_view_dup_text(view);
    g_assert_cmpstr(text, ==, "alpha beta");
    g_free(text);

    gsword_content_view_set_html(view,
        "<p>hello <b>world</b></p><script>bad()</script>", NULL);
    text = gsword_content_view_dup_text(view);
    g_assert_nonnull(strstr(text, "hello world"));
    g_assert_null(strstr(text, "bad"));
    g_free(text);

    gsword_content_view_set_zoom(view, 1.5);
    gsword_content_view_find(view, "hello", TRUE);
    gsword_content_view_find_next(view);
    gsword_content_view_find_stop(view);

    g_object_unref(view);
}

static gboolean
write_test_image(const gchar *path)
{
    gsize length = 0;
    guchar *data = g_base64_decode(one_pixel_png, &length);
    gboolean written;

    written = g_file_set_contents(path, (const gchar *)data,
                                  (gssize)length, NULL);
    g_free(data);
    return written;
}

static void
test_html_backend(void);

static WebKitWebView *
fixture_web_view(void)
{
    GtkWidget *root = gsword_content_view_get_widget(fixture.view);
    GtkWidget *child = gtk_stack_get_visible_child(GTK_STACK(root));

    return WEBKIT_WEB_VIEW(child);
}

static void
on_link_activated(GswordContentView *view, const gchar *uri,
                  gpointer user_data)
{
    (void)view;
    (void)user_data;

    g_free(fixture.link_uri);
    fixture.link_uri = g_strdup(uri);
}

static void
on_script_message(GswordContentView *view, const gchar *message,
                  gpointer user_data)
{
    (void)view;
    (void)user_data;

    g_free(fixture.script_message);
    fixture.script_message = g_strdup(message);
}

static gboolean
on_timeout(gpointer user_data)
{
    (void)user_data;

    g_assertion_message_expr(NULL, __FILE__, __LINE__, G_STRFUNC,
                             "WebKit content view timed out");
    return G_SOURCE_REMOVE;
}

static gboolean
on_link_checked(gpointer user_data)
{
    (void)user_data;

    g_assert_nonnull(fixture.link_uri);
    g_assert_nonnull(strstr(fixture.link_uri, "gsword://verse/John.3.16"));

    gsword_content_view_find_stop(fixture.view);
    g_application_quit(G_APPLICATION(fixture.app));
    return G_SOURCE_REMOVE;
}

static void
on_link_clicked(GObject *source, GAsyncResult *result, gpointer user_data)
{
    GError *error = NULL;
    JSCValue *value;

    (void)user_data;

    value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source),
                                                        result, &error);
    g_assert_no_error(error);
    g_assert_nonnull(value);
    g_object_unref(value);

    g_timeout_add(200, on_link_checked, NULL);
}

static void
on_dom_evaluated(GObject *source, GAsyncResult *result, gpointer user_data)
{
    GError *error = NULL;
    JSCValue *value;
    JSCValue *property;
    gchar *text;
    gint image_width;
    gboolean has_script;

    (void)user_data;

    value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source),
                                                        result, &error);
    g_assert_no_error(error);
    g_assert_nonnull(value);

    property = jsc_value_object_get_property(value, "text");
    text = jsc_value_to_string(property);
    g_object_unref(property);
    g_assert_nonnull(text);
    g_assert_nonnull(strstr(text, "Hello module"));
    g_assert_null(strstr(text, "bad()"));
    g_free(text);

    property = jsc_value_object_get_property(value, "imageWidth");
    image_width = jsc_value_to_int32(property);
    g_object_unref(property);
    g_assert_cmpint(image_width, ==, 1);

    property = jsc_value_object_get_property(value, "hasScript");
    has_script = jsc_value_to_boolean(property);
    g_object_unref(property);
    g_assert_false(has_script);
    g_assert_cmpstr(fixture.script_message, ==, "ready");
    g_assert_true(fixture.find_found);
    g_assert_cmpuint(fixture.find_count, >=, 1);
    gsword_content_view_find_next(fixture.view);

    g_object_unref(value);

    webkit_web_view_evaluate_javascript(
        fixture_web_view(),
        "document.getElementById('link').click(); true",
        -1, NULL, NULL, NULL, on_link_clicked, NULL);
}

static gboolean
run_dom_checks(gpointer user_data)
{
    (void)user_data;

    g_assert_true(WEBKIT_IS_WEB_VIEW(fixture_web_view()));
    webkit_web_view_evaluate_javascript(
        fixture_web_view(),
        "(() => {\n"
        "  const img = document.getElementById('pic');\n"
        "  return {\n"
        "    text: document.body.innerText,\n"
        "    imageWidth: img ? img.naturalWidth : 0,\n"
        "    hasScript: document.querySelector('script') !== null\n"
        "  };\n"
        "})()\n",
        -1, NULL, NULL, NULL, on_dom_evaluated, NULL);
    return G_SOURCE_REMOVE;
}

static void
on_find_result(GswordContentView *view, gboolean found, guint count,
               gpointer user_data)
{
    (void)view;
    (void)user_data;

    fixture.find_found = found;
    fixture.find_count = count;
}

static void
on_load_changed(GswordContentView *view, gboolean finished,
                gpointer user_data)
{
    (void)view;
    (void)user_data;

    if (!finished || fixture.load_finished)
        return;

    fixture.load_finished = TRUE;
    gsword_content_view_find(fixture.view, "Hello", TRUE);
    g_timeout_add(300, run_dom_checks, NULL);
}

static void
test_html_backend(void)
{
    gchar *image;
    gchar *fragment;
    gchar *plain;

    fixture.view = gsword_content_view_new();
    g_assert_nonnull(fixture.view);

    fixture.module_dir = g_dir_make_tmp("gsword-content-XXXXXX", NULL);
    g_assert_nonnull(fixture.module_dir);

    image = g_build_filename(fixture.module_dir, "pic.png", NULL);
    g_assert_true(write_test_image(image));

    gsword_webkit_context_register_module(
        gsword_webkit_context_get_default(), "ProbeTest", fixture.module_dir);

    fixture.window = gtk_application_window_new(fixture.app);
    gtk_window_set_default_size(GTK_WINDOW(fixture.window), 800, 600);
    gtk_window_set_child(GTK_WINDOW(fixture.window),
                         gsword_content_view_get_widget(fixture.view));
    gtk_window_present(GTK_WINDOW(fixture.window));

    g_signal_connect(fixture.view, "load-changed",
                     G_CALLBACK(on_load_changed), NULL);
    g_signal_connect(fixture.view, "link-activated",
                     G_CALLBACK(on_link_activated), NULL);
    g_signal_connect(fixture.view, "script-message",
                     G_CALLBACK(on_script_message), NULL);
    g_signal_connect(fixture.view, "find-result",
                     G_CALLBACK(on_find_result), NULL);
    gsword_content_view_add_document_script(fixture.view,
        "window.webkit.messageHandlers.gsword.postMessage('ready');");

    gsword_content_view_set_zoom(fixture.view, 1.2);

    fragment =
        "<p id=\"hello\">Hello module</p>"
        "<script>document.getElementById('hello').textContent = 'bad()';"
        "</script>"
        "<img id=\"pic\" src=\"/pic.png\" alt=\"pixel\">"
        "<a id=\"link\" href=\"gsword://verse/John.3.16\">go</a>";
    gsword_content_view_set_module_html(fixture.view, "ProbeTest",
                                        "Content view test", fragment);

    plain = gsword_content_view_dup_text(fixture.view);
    g_assert_nonnull(strstr(plain, "Hello module"));
    g_assert_null(strstr(plain, "bad()"));
    g_free(plain);

    g_timeout_add_seconds(15, on_timeout, NULL);

    g_free(image);
}

static void
on_activate(GtkApplication *app, gpointer user_data)
{
    (void)user_data;

    fixture.app = app;
    test_plain_text();
    test_html_backend();
}

static void
cleanup_fixture(void)
{
    g_clear_object(&fixture.view);
    g_clear_pointer(&fixture.link_uri, g_free);
    g_clear_pointer(&fixture.script_message, g_free);

    if (fixture.module_dir != NULL) {
        gchar *image = g_build_filename(fixture.module_dir, "pic.png", NULL);

        g_remove(image);
        g_rmdir(fixture.module_dir);
        g_free(image);
        g_free(fixture.module_dir);
    }
}

int
main(int argc, char **argv)
{
    GtkApplication *app;
    gint status;

    g_test_init(&argc, &argv, NULL);

    app = gtk_application_new("org.gsword.ContentViewTest",
                              G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(on_activate), NULL);
    status = g_application_run(G_APPLICATION(app), 0, NULL);
    g_object_unref(app);
    cleanup_fixture();

    return status;
}
