/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * webkit-probe.c: WebKitGTK 6.0 technical probe for GSword
 *
 * This is a phase 0 verification tool, not part of the application. It
 * renders real SWORD module HTML in a WebKitWebView, serves module resources
 * through a custom gsword:// URI scheme, records startup and memory numbers,
 * checks link interception, and writes a PNG snapshot.
 *
 * Build it when webkitgtk-6.0 is available:
 *
 *   meson setup build
 *   meson compile -C build gsword-webkit-probe
 *
 * Run it under a virtual display when no desktop session is available:
 *
 *   xvfb-run -a -s "-screen 0 1440x1000x24" \
 *     env GDK_BACKEND=x11 GSK_RENDERER=cairo \
 *         WEBKIT_DISABLE_COMPOSITING_MODE=1 \
 *     ./build/examples/gsword-webkit-probe \
 *       --library ~/.sword --module Abbott --key "John 3:16" \
 *       --self-test --output /tmp/abbott.png
 */

#include <gtk/gtk.h>
#include <webkit/webkit.h>
#include <gsword/gsword.h>

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    GtkApplication *app;
    GtkWidget *window;
    WebKitWebView *view;
    GswManager *manager;
    GswModule *module;

    gchar *library;
    gchar *module_name;
    gchar *key;
    gchar *output;
    gchar *module_root;
    gchar *rendered_html;
    gchar *plain_text;
    gchar *expected_text;
    gchar *html;
    gsize html_size;

    gint width;
    gint height;
    gint quit_after;

    gboolean self_test;
    gboolean dump_html;
    gboolean require_images;
    gboolean failed;
    gboolean link_seen;
    gboolean page_loaded;
    gboolean finished;

    gint64 started_us;
    gint64 loaded_us;

    guint64 main_rss_kb;
    guint64 webkit_rss_kb;

    GString *checks;
} Probe;

static Probe probe;

static void
probe_cleanup(void)
{
    g_clear_pointer(&probe.html, g_free);
    g_clear_pointer(&probe.rendered_html, g_free);
    g_clear_pointer(&probe.plain_text, g_free);
    g_clear_pointer(&probe.expected_text, g_free);
    g_clear_pointer(&probe.module_root, g_free);
    if (probe.checks != NULL) {
        g_string_free(probe.checks, TRUE);
        probe.checks = NULL;
    }
    /* probe.module is owned by probe.manager. */
    probe.module = NULL;
    g_clear_object(&probe.manager);
}

static void
record_check(const gchar *name, gboolean ok, const gchar *format, ...)
{
    va_list args;
    gchar *detail;

    va_start(args, format);
    detail = g_strdup_vprintf(format, args);
    va_end(args);

    g_string_append_printf(probe.checks, "%s %s: %s\n",
                           ok ? "PASS" : "FAIL", name, detail);
    if (!ok)
        probe.failed = TRUE;
    g_free(detail);
}

static void
record_note(const gchar *format, ...)
{
    va_list args;
    gchar *detail;

    va_start(args, format);
    detail = g_strdup_vprintf(format, args);
    va_end(args);

    g_string_append_printf(probe.checks, "NOTE %s\n", detail);
    g_free(detail);
}

static guint64
read_process_rss_kb(pid_t pid)
{
    gchar *path = NULL;
    gchar *contents = NULL;
    gchar *line;
    guint64 result = 0;

    path = g_strdup_printf("/proc/%d/status", (gint)pid);
    if (!g_file_get_contents(path, &contents, NULL, NULL))
        goto out;

    line = strstr(contents, "\nVmRSS:");
    if (line != NULL) {
        line += strlen("\nVmRSS:");
        while (*line == ' ' || *line == '\t')
            line++;
        result = g_ascii_strtoull(line, NULL, 10);
    }

out:
    g_free(contents);
    g_free(path);
    return result;
}

static pid_t
read_process_parent(pid_t pid)
{
    gchar *path;
    gchar *contents = NULL;
    gchar *line;
    pid_t parent = 0;

    path = g_strdup_printf("/proc/%d/status", (gint)pid);
    if (!g_file_get_contents(path, &contents, NULL, NULL))
        goto out;

    line = strstr(contents, "\nPPid:");
    if (line != NULL) {
        line += strlen("\nPPid:");
        while (*line == ' ' || *line == '\t')
            line++;
        parent = (pid_t)g_ascii_strtoll(line, NULL, 10);
    }

out:
    g_free(contents);
    g_free(path);
    return parent;
}

/*
 * WebKit runs its web process behind bwrap, so it is a grandchild rather
 * than a direct child. Walk the parent chain instead of looking only at
 * PPid == getpid().
 */
static gboolean
process_is_descendant(pid_t pid, pid_t ancestor)
{
    pid_t current = pid;

    for (guint depth = 0; depth < 64 && current > 1; depth++) {
        pid_t parent;

        if (current == ancestor)
            return TRUE;
        parent = read_process_parent(current);
        if (parent == current || parent <= 0)
            return FALSE;
        current = parent;
    }
    return FALSE;
}

static guint64
read_webkit_children_rss_kb(void)
{
    GDir *dir;
    const gchar *entry;
    guint64 total = 0;
    pid_t self = getpid();

    dir = g_dir_open("/proc", 0, NULL);
    if (dir == NULL)
        return 0;

    while ((entry = g_dir_read_name(dir)) != NULL) {
        gchar *status_path;
        gchar *contents = NULL;
        gchar *name_line;
        pid_t pid;

        if (!g_ascii_isdigit(entry[0]))
            continue;

        pid = (pid_t)g_ascii_strtoll(entry, NULL, 10);
        status_path = g_build_filename("/proc", entry, "status", NULL);
        if (g_file_get_contents(status_path, &contents, NULL, NULL)) {
            name_line = g_str_has_prefix(contents, "Name:")
                        ? contents
                        : strstr(contents, "\nName:");
            if (name_line != NULL) {
                if (*name_line == '\n')
                    name_line++;
                name_line += strlen("Name:");
                while (*name_line == ' ' || *name_line == '\t')
                    name_line++;
                if (g_str_has_prefix(name_line, "WebKit") &&
                    process_is_descendant(pid, self))
                    total += read_process_rss_kb(pid);
            }
        }
        g_free(contents);
        g_free(status_path);
    }

    g_dir_close(dir);
    return total;
}

static gchar *
normalize_whitespace(const gchar *text)
{
    GString *out;
    gboolean space = FALSE;

    if (text == NULL)
        return g_strdup("");

    out = g_string_new(NULL);
    for (const gchar *p = text; *p != '\0'; p = g_utf8_next_char(p)) {
        gunichar c = g_utf8_get_char(p);

        if (g_unichar_isspace(c)) {
            space = TRUE;
            continue;
        }
        if (space && out->len > 0)
            g_string_append_c(out, ' ');
        space = FALSE;
        g_string_append_unichar(out, c);
    }
    return g_string_free(out, FALSE);
}

/*
 * Resolve a module-relative path against a module root. This is the security
 * boundary for gsword://module/<name>/<path>: reject absolute paths, parent
 * segments, symlink escapes, and missing files.
 */
static gchar *
resolve_module_path(const gchar *module_root, const gchar *relative)
{
    gchar **parts;
    gchar *candidate = NULL;
    gchar *root_real = NULL;
    gchar *candidate_real = NULL;
    gchar *result = NULL;

    if (module_root == NULL || relative == NULL)
        return NULL;

    while (*relative == '/')
        relative++;
    if (*relative == '\0')
        return NULL;

    parts = g_strsplit(relative, "/", -1);
    for (guint i = 0; parts[i] != NULL; i++) {
        if (g_strcmp0(parts[i], "..") == 0) {
            g_strfreev(parts);
            return NULL;
        }
    }
    g_strfreev(parts);

    candidate = g_build_filename(module_root, relative, NULL);
    root_real = realpath(module_root, NULL);
    candidate_real = realpath(candidate, NULL);
    if (root_real == NULL || candidate_real == NULL)
        goto out;

    if (!g_str_has_prefix(candidate_real, root_real))
        goto out;
    if (candidate_real[strlen(root_real)] != '\0' &&
        candidate_real[strlen(root_real)] != G_DIR_SEPARATOR)
        goto out;
    if (!g_file_test(candidate_real, G_FILE_TEST_IS_REGULAR))
        goto out;

    result = g_strdup(candidate_real);

out:
    free(root_real);
    free(candidate_real);
    g_free(candidate);
    return result;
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
        g_object_unref(file);
        return;
    }

    stream = g_file_read(file, NULL, &error);
    if (stream == NULL) {
        webkit_uri_scheme_request_finish_error(request, error);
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
                        "gsword probe: not found: %s", what);
    webkit_uri_scheme_request_finish_error(request, error);
    g_error_free(error);
}

static const gchar probe_css[] =
    ":root {\n"
    "  color-scheme: light dark;\n"
    "  --probe-css: loaded;\n"
    "}\n"
    "html, body { margin: 0; padding: 0; }\n"
    "body {\n"
    "  max-width: 54rem;\n"
    "  margin: 0 auto;\n"
    "  padding: 1.75rem 2rem 3rem;\n"
    "  font-family: system-ui, sans-serif;\n"
    "  line-height: 1.65;\n"
    "}\n"
    "header { border-bottom: 1px solid #8884; margin-bottom: 1.5rem;\n"
    "         padding-bottom: .75rem; }\n"
    ".eyebrow { margin: 0 0 .25rem; font-size: .75rem; letter-spacing: .08em;\n"
    "           text-transform: uppercase; opacity: .55; }\n"
    "h1 { font-size: 1.35rem; margin: 0 0 .35rem; }\n"
    ".meta { margin: 0; font-size: .85rem; opacity: .65; }\n"
    "main { font-size: 1.05rem; }\n"
    "main img { max-width: 100%; height: auto; }\n"
    ".gsw-heading { font-weight: 600; margin: 1rem 0 .25rem; }\n"
    ".gsw-strongs, .gsw-morph { font-size: .78em; opacity: .65;\n"
    "                           margin-left: .15em; }\n"
    ".gsw-crossref { color: #3584e4; }\n"
    ".gsw-footnote { color: #777; font-size: .85em; }\n"
    ".gsw-words-of-christ { color: #c01c28; }\n"
    ".gsw-word { white-space: normal; }\n"
    "footer { margin-top: 2rem; padding-top: 1rem;\n"
    "         border-top: 1px dashed #8884; font-size: .85rem; opacity: .8; }\n"
    "footer img { width: 16rem; max-width: 100%; height: auto; }\n";

static const gchar probe_svg[] =
    "<svg xmlns='http://www.w3.org/2000/svg' width='320' height='72' "
    "viewBox='0 0 320 72'>\n"
    "  <rect x='1' y='1' width='318' height='70' rx='10' fill='#3584e4'/>\n"
    "  <text x='16' y='31' fill='white' font-family='sans-serif' "
    "font-size='16' font-weight='600'>gsword:// scheme OK</text>\n"
    "  <text x='16' y='53' fill='#d7e7ff' font-family='sans-serif' "
    "font-size='12'>served from WebKitURISchemeRequest</text>\n"
    "</svg>\n";

static void
on_uri_scheme_request(WebKitURISchemeRequest *request, gpointer user_data)
{
    const gchar *uri = webkit_uri_scheme_request_get_uri(request);
    GUri *parsed;
    GError *error = NULL;
    const gchar *host;
    const gchar *path;
    gchar *decoded = NULL;

    (void)user_data;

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
            serve_memory(request, probe_css, strlen(probe_css), "text/css");
        } else if (g_strcmp0(decoded, "/probe-image.svg") == 0) {
            serve_memory(request, probe_svg, strlen(probe_svg),
                         "image/svg+xml");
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
        gchar *resolved;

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

        if (g_strcmp0(module_name, probe.module_name) != 0) {
            g_printerr("probe: rejecting module URI for '%s' while rendering "
                       "'%s': %s\n", module_name, probe.module_name, uri);
            serve_not_found(request, uri);
        } else {
            resolved = resolve_module_path(probe.module_root, relative);
            if (resolved == NULL) {
                g_printerr("probe: rejecting unsafe module path: %s\n", uri);
                serve_not_found(request, uri);
            } else {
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

static gchar *
rewrite_module_urls(const gchar *html, const gchar *module_name)
{
    GRegex *regex;
    gchar *escaped_name;
    gchar *replacement;
    gchar *result;

    escaped_name = g_uri_escape_string(module_name, NULL, FALSE);
    regex = g_regex_new("(src|href)=([\"'])/", G_REGEX_CASELESS, 0, NULL);
    replacement = g_strdup_printf("\\1=\\2gsword://module/%s/", escaped_name);
    result = g_regex_replace(regex, html, -1, 0, replacement, 0, NULL);

    g_free(replacement);
    g_regex_unref(regex);
    g_free(escaped_name);
    return result;
}

static gboolean
enable_render_options(GswModule *module)
{
    static const gchar *const names[] = {
        "Images",
        "Footnotes",
        "Headings",
        "Italic Headings",
        "Cross-references",
        "Strong's Numbers",
        "Morphological Tags",
        "Morphology",
        "Red Letter Words",
        "Words of Christ in Red",
        "Lemmas",
        "Glosses",
        NULL
    };
    gboolean any = FALSE;

    for (guint i = 0; names[i] != NULL; i++) {
        if (gsw_module_get_option(module, names[i]) != NULL) {
            if (gsw_module_set_option(module, names[i], "On"))
                any = TRUE;
        }
    }
    return any;
}

static gchar *
module_root_for(GswModule *module)
{
    GswModuleInfo *info = gsw_module_get_info(module);
    const gchar *path;

    if (info == NULL)
        return NULL;
    path = gsw_module_info_get_absolute_data_path(info);
    if (path == NULL)
        return NULL;
    if (g_file_test(path, G_FILE_TEST_IS_DIR))
        return g_strdup(path);
    return g_path_get_dirname(path);
}

static gchar *
build_document(void)
{
    GswModuleInfo *info = gsw_module_get_info(probe.module);
    const gchar *name = gsw_module_get_name(probe.module);
    const gchar *key = gsw_module_get_key_text(probe.module);
    const gchar *description = info != NULL
                               ? gsw_module_info_get_description(info)
                               : NULL;
    const gchar *language = info != NULL
                            ? gsw_module_info_get_language(info)
                            : NULL;
    gchar *name_escaped = g_markup_escape_text(name, -1);
    gchar *key_escaped = g_markup_escape_text(key != NULL ? key : "", -1);
    gchar *title = g_strdup_printf("%s — %s", name, key != NULL ? key : "");
    gchar *title_escaped = g_markup_escape_text(title, -1);
    gchar *description_escaped =
        g_markup_escape_text(description != NULL ? description : "", -1);
    gchar *module_uri = g_uri_escape_string(name, NULL, FALSE);
    gchar *html;

    html = g_strdup_printf(
        "<!doctype html>\n"
        "<html lang=\"%s\">\n"
        "<head>\n"
        "  <meta charset=\"utf-8\">\n"
        "  <meta name=\"viewport\" content=\"width=device-width, "
        "initial-scale=1\">\n"
        "  <base href=\"gsword://module/%s/\">\n"
        "  <link rel=\"stylesheet\" href=\"gsword://app/theme.css\">\n"
        "  <title>%s</title>\n"
        "</head>\n"
        "<body>\n"
        "  <header>\n"
        "    <p class=\"eyebrow\">GSword WebKitGTK 6.0 probe</p>\n"
        "    <h1>%s — %s</h1>\n"
        "    <p class=\"meta\">%s</p>\n"
        "  </header>\n"
        "  <main id=\"content\">\n"
        "%s\n"
        "  </main>\n"
        "  <footer id=\"probe\">\n"
        "    <p><a id=\"probe-link\" "
        "href=\"gsword://verse/John.3.16\">internal link probe</a></p>\n"
        "    <p><img id=\"probe-image\" src=\"gsword://app/probe-image.svg\" "
        "alt=\"scheme probe\"></p>\n"
        "  </footer>\n"
        "</body>\n"
        "</html>\n",
        language != NULL ? language : "en",
        module_uri,
        title_escaped,
        name_escaped,
        key_escaped,
        description_escaped,
        probe.rendered_html != NULL ? probe.rendered_html : "");

    g_free(module_uri);
    g_free(description_escaped);
    g_free(title_escaped);
    g_free(title);
    g_free(key_escaped);
    g_free(name_escaped);
    return html;
}

static gboolean
prepare_probe(void)
{
    GError *error = NULL;
    GswModuleInfo *info;
    GswModuleType type;

    if (probe.library != NULL)
        probe.manager = gsw_manager_new_for_path(probe.library, &error);
    else
        probe.manager = gsw_manager_new(&error);
    if (probe.manager == NULL) {
        g_printerr("probe: cannot open library: %s\n",
                   error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
        return FALSE;
    }

    if (probe.module_name == NULL)
        probe.module_name = g_strdup("KJV");

    probe.module = gsw_manager_get_module(probe.manager, probe.module_name);
    if (probe.module == NULL) {
        g_printerr("probe: module not found: %s\n", probe.module_name);
        return FALSE;
    }

    info = gsw_module_get_info(probe.module);
    type = info != NULL ? gsw_module_info_get_module_type(info)
                        : GSW_MODULE_TYPE_UNKNOWN;

    if (probe.key == NULL) {
        switch (type) {
        case GSW_MODULE_TYPE_LEXDICTS:
            probe.key = g_strdup("G1");
            break;
        case GSW_MODULE_TYPE_GENBOOKS:
        case GSW_MODULE_TYPE_MAPS:
            probe.key = g_strdup("Introduction");
            break;
        default:
            probe.key = g_strdup("John 3:16");
            break;
        }
    }

    enable_render_options(probe.module);

    if (!gsw_module_set_key_text(probe.module, probe.key, &error)) {
        g_printerr("probe: cannot set key '%s': %s\n", probe.key,
                   error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
    }

    if (!gsw_module_has_entry(probe.module)) {
        g_printerr("probe: no entry at key '%s'\n",
                   gsw_module_get_key_text(probe.module));
        return FALSE;
    }

    probe.rendered_html = gsw_module_get_render_html(probe.module, &error);
    if (probe.rendered_html == NULL) {
        g_printerr("probe: cannot render HTML: %s\n",
                   error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
        return FALSE;
    }

    probe.plain_text = gsw_module_get_text(probe.module, &error);
    if (probe.plain_text == NULL) {
        g_printerr("probe: warning: cannot get plain text: %s\n",
                   error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
        probe.plain_text = g_strdup("");
    }

    probe.module_root = module_root_for(probe.module);
    if (probe.module_root == NULL) {
        g_printerr("probe: warning: module data path is unknown\n");
        probe.module_root = g_strdup("/nonexistent");
    }

    {
        gchar *rewritten = rewrite_module_urls(probe.rendered_html,
                                               probe.module_name);
        g_free(probe.rendered_html);
        probe.rendered_html = rewritten;
    }

    probe.expected_text = normalize_whitespace(probe.plain_text);
    if (g_utf8_strlen(probe.expected_text, -1) > 120) {
        gchar *shortened = g_utf8_substring(probe.expected_text, 0, 120);
        g_free(probe.expected_text);
        probe.expected_text = shortened;
    }

    probe.html = build_document();
    probe.html_size = strlen(probe.html);
    return TRUE;
}

static gboolean
resolve_path_self_checks(void)
{
    gchar *escaped;
    gboolean ok;

    escaped = resolve_module_path(probe.module_root, "../etc/passwd");
    ok = escaped == NULL;
    record_check("scheme/reject-parent", ok,
                 "resolve_module_path(root, \"../etc/passwd\")");
    g_free(escaped);

    escaped = resolve_module_path(probe.module_root,
                                  "images/../../etc/passwd");
    ok = escaped == NULL;
    record_check("scheme/reject-nested-parent", ok,
                 "resolve_module_path(root, \"images/../../etc/passwd\")");
    g_free(escaped);

    escaped = resolve_module_path(probe.module_root, "/etc/passwd");
    ok = escaped == NULL;
    record_check("scheme/reject-absolute", ok,
                 "resolve_module_path(root, \"/etc/passwd\")");
    g_free(escaped);

    return !probe.failed;
}

static void
print_measurements(void)
{
    gdouble load_ms = (gdouble)(probe.loaded_us - probe.started_us) / 1000.0;

    g_print("\n=== GSword WebKitGTK probe ===\n");
    g_print("WebKitGTK:        %u.%u.%u\n",
            webkit_get_major_version(),
            webkit_get_minor_version(),
            webkit_get_micro_version());
    g_print("GTK:              %u.%u.%u\n",
            gtk_get_major_version(),
            gtk_get_minor_version(),
            gtk_get_micro_version());
    g_print("library:          %s\n",
            probe.library != NULL ? probe.library : "(default)");
    g_print("module:           %s (%s)\n",
            gsw_module_get_name(probe.module),
            probe.key != NULL ? probe.key : "");
    g_print("entry key:        %s\n", gsw_module_get_key_text(probe.module));
    g_print("rendered HTML:    %" G_GSIZE_FORMAT " bytes\n",
            strlen(probe.rendered_html != NULL ? probe.rendered_html : ""));
    g_print("document:         %" G_GSIZE_FORMAT " bytes\n", probe.html_size);
    g_print("startup to load:  %.1f ms\n", load_ms);
    g_print("main RSS:         %" G_GUINT64_FORMAT " KiB\n", probe.main_rss_kb);
    g_print("WebKit children:  %" G_GUINT64_FORMAT " KiB\n",
            probe.webkit_rss_kb);
    g_print("total RSS:        %" G_GUINT64_FORMAT " KiB\n",
            probe.main_rss_kb + probe.webkit_rss_kb);
    g_print("checks:\n%s", probe.checks->str);
}

static void finish_probe(void);

static void
snapshot_finished(GObject *source, GAsyncResult *result, gpointer user_data)
{
    GError *error = NULL;
    GdkTexture *texture;
    gboolean saved;

    (void)user_data;

    texture = webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(source),
                                                  result, &error);
    if (texture == NULL) {
        record_check("snapshot", FALSE, "%s",
                     error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
        finish_probe();
        return;
    }

    saved = gdk_texture_save_to_png(texture, probe.output);
    record_check("snapshot", saved, "%s (%dx%d)", probe.output,
                 gdk_texture_get_width(texture),
                 gdk_texture_get_height(texture));
    g_object_unref(texture);
    finish_probe();
}

static void
take_snapshot(void)
{
    if (probe.output == NULL) {
        finish_probe();
        return;
    }

    webkit_web_view_get_snapshot(probe.view,
                                 WEBKIT_SNAPSHOT_REGION_VISIBLE,
                                 WEBKIT_SNAPSHOT_OPTIONS_NONE,
                                 NULL, snapshot_finished, NULL);
}

static gboolean
after_link_click(gpointer user_data)
{
    (void)user_data;

    record_check("link/intercept", probe.link_seen,
                 "gsword://verse/John.3.16 navigation decision");
    take_snapshot();
    return G_SOURCE_REMOVE;
}

static void
on_link_click_evaluated(GObject *source, GAsyncResult *result,
                        gpointer user_data)
{
    GError *error = NULL;
    JSCValue *value;

    (void)user_data;

    value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source),
                                                        result, &error);
    if (value == NULL) {
        record_check("link/click", FALSE, "%s",
                     error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
        take_snapshot();
        return;
    }
    g_object_unref(value);
    g_timeout_add(300, after_link_click, NULL);
}

static const gchar checks_script[] =
    "(() => {\n"
    "  const main = document.querySelector('main');\n"
    "  const img = document.getElementById('probe-image');\n"
    "  const style = getComputedStyle(document.body);\n"
    "  const moduleImages = Array.from(document.querySelectorAll('main img'));\n"
    "  return {\n"
    "    title: document.title,\n"
    "    text: main ? main.innerText : '',\n"
    "    imageWidth: img ? img.naturalWidth : 0,\n"
    "    imageComplete: img ? img.complete : false,\n"
    "    cssLoaded: (style.getPropertyValue('--probe-css') || '').trim(),\n"
    "    moduleImageCount: moduleImages.length,\n"
    "    moduleImageWidths: moduleImages.map(i => i.naturalWidth).join(','),\n"
    "    moduleImageSources: moduleImages.map(i => i.currentSrc || i.src).join(' ')\n"
    "  };\n"
    "})()\n";

static void
on_checks_evaluated(GObject *source, GAsyncResult *result, gpointer user_data)
{
    GError *error = NULL;
    JSCValue *value;
    JSCValue *property;
    gchar *text = NULL;
    gchar *normalized = NULL;
    gchar *css = NULL;
    gchar *widths = NULL;
    gchar *sources = NULL;
    gint image_width = 0;
    gboolean image_complete = FALSE;
    gint module_image_count = 0;

    (void)user_data;

    value = webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(source),
                                                        result, &error);
    if (value == NULL) {
        record_check("dom/evaluate", FALSE, "%s",
                     error != NULL ? error->message : "unknown error");
        g_clear_error(&error);
        take_snapshot();
        return;
    }

    property = jsc_value_object_get_property(value, "text");
    text = jsc_value_to_string(property);
    if (text == NULL)
        text = g_strdup("");
    g_object_unref(property);

    property = jsc_value_object_get_property(value, "imageWidth");
    image_width = jsc_value_to_int32(property);
    g_object_unref(property);

    property = jsc_value_object_get_property(value, "imageComplete");
    image_complete = jsc_value_to_boolean(property);
    g_object_unref(property);

    property = jsc_value_object_get_property(value, "cssLoaded");
    css = jsc_value_to_string(property);
    if (css == NULL)
        css = g_strdup("");
    g_object_unref(property);

    property = jsc_value_object_get_property(value, "moduleImageCount");
    module_image_count = jsc_value_to_int32(property);
    g_object_unref(property);

    property = jsc_value_object_get_property(value, "moduleImageWidths");
    widths = jsc_value_to_string(property);
    if (widths == NULL)
        widths = g_strdup("");
    g_object_unref(property);

    property = jsc_value_object_get_property(value, "moduleImageSources");
    sources = jsc_value_to_string(property);
    if (sources == NULL)
        sources = g_strdup("");
    g_object_unref(property);

    normalized = normalize_whitespace(text);

    record_check("dom/text", normalized[0] != '\0',
                 "%" G_GSIZE_FORMAT " characters of main text",
                 strlen(normalized));
    record_check("css/scheme", g_strcmp0(css, "loaded") == 0,
                 "gsword://app/theme.css applied (--probe-css=%s)",
                 css != NULL ? css : "");
    record_check("image/scheme", image_width > 0 && image_complete,
                 "gsword://app/probe-image.svg naturalWidth=%d complete=%d",
                 image_width, image_complete);

    if (probe.expected_text[0] != '\0') {
        gboolean found = g_strstr_len(normalized, -1,
                                      probe.expected_text) != NULL;
        record_check("dom/text-match", found,
                     "rendered text contains first %" G_GSIZE_FORMAT
                     " characters of gsw_module_get_text()",
                     strlen(probe.expected_text));
    }

    if (module_image_count > 0) {
        gboolean all_loaded = TRUE;
        gchar **parts = g_strsplit(widths, ",", -1);

        for (guint i = 0; parts[i] != NULL; i++) {
            if (parts[i][0] == '\0' || g_ascii_strtoll(parts[i], NULL, 10) <= 0)
                all_loaded = FALSE;
        }
        g_strfreev(parts);

        record_check("module/images", all_loaded,
                     "%d module image(s) loaded via gsword://module/ "
                     "(widths=%s)", module_image_count,
                     widths != NULL ? widths : "");
        if (sources != NULL && sources[0] != '\0')
            record_note("image sources: %s", sources);
    } else if (probe.require_images) {
        record_check("module/images", FALSE,
                     "no images found in rendered entry");
    } else {
        record_note("module/images: none in this entry");
    }

    g_free(sources);
    g_free(widths);
    g_free(css);
    g_free(normalized);
    g_free(text);
    g_object_unref(value);

    webkit_web_view_evaluate_javascript(probe.view,
        "document.getElementById('probe-link').click(); true",
        -1, NULL, NULL, NULL, on_link_click_evaluated, NULL);
}

static gboolean
run_checks(gpointer user_data)
{
    (void)user_data;

    probe.main_rss_kb = read_process_rss_kb(getpid());
    probe.webkit_rss_kb = read_webkit_children_rss_kb();
    resolve_path_self_checks();

    webkit_web_view_evaluate_javascript(probe.view, checks_script, -1,
                                        NULL, NULL, NULL,
                                        on_checks_evaluated, NULL);
    return G_SOURCE_REMOVE;
}

static void
finish_probe(void)
{
    if (probe.finished)
        return;
    probe.finished = TRUE;

    print_measurements();
    if (probe.self_test)
        g_print("\nself-test: %s\n", probe.failed ? "FAILED" : "PASSED");

    g_application_quit(G_APPLICATION(probe.app));
}

static gboolean
quit_probe(gpointer user_data)
{
    (void)user_data;
    finish_probe();
    return G_SOURCE_REMOVE;
}

static gboolean
decide_policy(WebKitWebView *web_view,
              WebKitPolicyDecision *decision,
              WebKitPolicyDecisionType decision_type,
              gpointer user_data)
{
    WebKitNavigationAction *action;
    WebKitURIRequest *request;
    const gchar *uri;

    (void)web_view;
    (void)user_data;

    if (decision_type != WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION)
        return FALSE;

    action = webkit_navigation_policy_decision_get_navigation_action(
        WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    request = webkit_navigation_action_get_request(action);
    uri = request != NULL ? webkit_uri_request_get_uri(request) : NULL;

    if (uri == NULL)
        return FALSE;

    /* The probe document itself is served from gsword://app/document. */
    if (g_str_has_prefix(uri, "gsword://app/"))
        return FALSE;

    if (g_str_has_prefix(uri, "gsword://verse/") ||
        g_str_has_prefix(uri, "gsword://strong/") ||
        g_str_has_prefix(uri, "gsword://note/") ||
        g_str_has_prefix(uri, "gsword://module/") ||
        g_str_has_prefix(uri, "gsword://external/")) {
        g_print("probe: intercepted internal link: %s\n", uri);
        probe.link_seen = TRUE;
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }

    if (g_str_has_prefix(uri, "gsword://")) {
        g_print("probe: blocked unknown gsword link: %s\n", uri);
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }

    if (g_str_has_prefix(uri, "http://") ||
        g_str_has_prefix(uri, "https://")) {
        g_print("probe: external link blocked in probe: %s\n", uri);
        webkit_policy_decision_ignore(decision);
        return TRUE;
    }

    return FALSE;
}

static void
on_load_changed(WebKitWebView *web_view, WebKitLoadEvent load_event,
                gpointer user_data)
{
    (void)web_view;
    (void)user_data;

    if (load_event == WEBKIT_LOAD_STARTED)
        g_print("probe: load started\n");

    if (load_event != WEBKIT_LOAD_FINISHED)
        return;

    if (probe.page_loaded)
        return;
    probe.page_loaded = TRUE;
    probe.loaded_us = g_get_monotonic_time();
    g_print("probe: load finished: %s\n", webkit_web_view_get_uri(probe.view));
    g_timeout_add(400, run_checks, NULL);
}

static gboolean
on_load_failed(WebKitWebView *web_view, WebKitLoadEvent load_event,
               const gchar *failing_uri, GError *error, gpointer user_data)
{
    (void)web_view;
    (void)load_event;
    (void)user_data;

    g_printerr("probe: load failed: %s: %s\n", failing_uri, error->message);
    probe.failed = TRUE;
    finish_probe();
    return TRUE;
}

static void
on_web_process_terminated(WebKitWebView *web_view,
                          WebKitWebProcessTerminationReason reason,
                          gpointer user_data)
{
    (void)web_view;
    (void)user_data;

    g_printerr("probe: web process terminated (reason=%d)\n", (gint)reason);
    probe.failed = TRUE;
    finish_probe();
}

static void
on_activate(GtkApplication *app, gpointer user_data)
{
    GtkWidget *window;
    GtkWidget *scrolled;
    WebKitWebContext *context;

    (void)user_data;

    window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "GSword WebKitGTK probe");
    gtk_window_set_default_size(GTK_WINDOW(window), probe.width, probe.height);

    context = webkit_web_context_get_default();
    webkit_web_context_register_uri_scheme(context, "gsword",
                                           on_uri_scheme_request, NULL, NULL);

    probe.view = WEBKIT_WEB_VIEW(webkit_web_view_new());
    g_signal_connect(probe.view, "load-changed",
                     G_CALLBACK(on_load_changed), NULL);
    g_signal_connect(probe.view, "load-failed",
                     G_CALLBACK(on_load_failed), NULL);
    g_signal_connect(probe.view, "web-process-terminated",
                     G_CALLBACK(on_web_process_terminated), NULL);
    g_signal_connect(probe.view, "decide-policy",
                     G_CALLBACK(decide_policy), NULL);

    gtk_widget_set_vexpand(GTK_WIDGET(probe.view), TRUE);
    scrolled = gtk_scrolled_window_new();
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled),
                                  GTK_WIDGET(probe.view));
    gtk_window_set_child(GTK_WINDOW(window), scrolled);
    probe.window = window;

    webkit_web_view_load_html(probe.view, probe.html, "gsword://app/document");

    gtk_window_present(GTK_WINDOW(window));

    if (probe.quit_after > 0)
        g_timeout_add_seconds((guint)probe.quit_after, quit_probe, NULL);
}

static void
print_usage(const gchar *program)
{
    g_print(
        "Usage: %s [OPTIONS]\n"
        "\n"
        "Render a SWORD module entry in WebKitGTK 6.0 and report probe data.\n"
        "\n"
        "Options:\n"
        "  --library=PATH       SWORD library prefix (default: GSWORD_LIBRARY "
        "or user library)\n"
        "  --module=NAME        module name (default: KJV)\n"
        "  --key=TEXT           module key (default depends on module type)\n"
        "  --output=FILE        save a PNG snapshot to FILE\n"
        "  --width=N            window width (default: 1100)\n"
        "  --height=N           window height (default: 800)\n"
        "  --quit-after=SECONDS quit automatically after N seconds\n"
        "  --self-test          enable checks and set the exit status\n"
        "  --require-images     fail when the entry contains no images\n"
        "  --dump-html          print generated HTML and exit (no GUI)\n"
        "  --version            print WebKitGTK version and exit\n"
        "  --help               show this help\n",
        program);
}

int
main(int argc, char **argv)
{
    GError *error = NULL;
    GOptionContext *option_context;
    gchar *library = NULL;
    gchar *module = NULL;
    gchar *key = NULL;
    gchar *output = NULL;
    gint width = 1100;
    gint height = 800;
    gint quit_after = 0;
    gboolean self_test = FALSE;
    gboolean dump_html = FALSE;
    gboolean require_images = FALSE;
    gboolean show_version = FALSE;
    gint status;

    const GOptionEntry entries[] = {
        { "library", 0, 0, G_OPTION_ARG_FILENAME, &library,
          "SWORD library prefix", "PATH" },
        { "module", 0, 0, G_OPTION_ARG_STRING, &module,
          "module name", "NAME" },
        { "key", 0, 0, G_OPTION_ARG_STRING, &key,
          "module key", "TEXT" },
        { "output", 0, 0, G_OPTION_ARG_FILENAME, &output,
          "PNG snapshot path", "FILE" },
        { "width", 0, 0, G_OPTION_ARG_INT, &width,
          "window width", "N" },
        { "height", 0, 0, G_OPTION_ARG_INT, &height,
          "window height", "N" },
        { "quit-after", 0, 0, G_OPTION_ARG_INT, &quit_after,
          "quit after N seconds", "SECONDS" },
        { "self-test", 0, 0, G_OPTION_ARG_NONE, &self_test,
          "run checks and set exit status", NULL },
        { "require-images", 0, 0, G_OPTION_ARG_NONE, &require_images,
          "fail when the entry has no images", NULL },
        { "dump-html", 0, 0, G_OPTION_ARG_NONE, &dump_html,
          "print generated HTML and exit", NULL },
        { "version", 0, 0, G_OPTION_ARG_NONE, &show_version,
          "print WebKitGTK version and exit", NULL },
        { NULL }
    };

    probe.started_us = g_get_monotonic_time();
    probe.checks = g_string_new(NULL);

    option_context = g_option_context_new("- WebKitGTK 6.0 probe");
    g_option_context_add_main_entries(option_context, entries, NULL);
    if (!g_option_context_parse(option_context, &argc, &argv, &error)) {
        g_printerr("%s\n", error->message);
        g_clear_error(&error);
        g_option_context_free(option_context);
        g_string_free(probe.checks, TRUE);
        return 2;
    }
    g_option_context_free(option_context);

    if (show_version) {
        g_print("WebKitGTK %u.%u.%u\n",
                webkit_get_major_version(),
                webkit_get_minor_version(),
                webkit_get_micro_version());
        g_free(library);
        g_free(module);
        g_free(key);
        g_free(output);
        g_string_free(probe.checks, TRUE);
        return 0;
    }

    if (argc > 1) {
        print_usage(argv[0]);
        g_free(library);
        g_free(module);
        g_free(key);
        g_free(output);
        g_string_free(probe.checks, TRUE);
        return 2;
    }

    if (library == NULL)
        library = g_strdup(g_getenv("GSWORD_LIBRARY"));

    probe.library = library;
    probe.module_name = module;
    probe.key = key;
    probe.output = output;
    probe.width = MAX(width, 320);
    probe.height = MAX(height, 240);
    probe.quit_after = MAX(quit_after, 0);
    probe.self_test = self_test;
    probe.dump_html = dump_html;
    probe.require_images = require_images;

    if (!prepare_probe()) {
        probe_cleanup();
        return 1;
    }

    if (probe.dump_html) {
        g_print("%s", probe.html);
        probe_cleanup();
        return 0;
    }

    probe.app = gtk_application_new("org.gsword.WebkitProbe",
                                    G_APPLICATION_NON_UNIQUE);
    g_signal_connect(probe.app, "activate", G_CALLBACK(on_activate), NULL);
    status = g_application_run(G_APPLICATION(probe.app), 0, NULL);
    g_clear_object(&probe.app);
    probe_cleanup();

    if (status != 0)
        return status;
    return probe.failed ? 1 : 0;
}
