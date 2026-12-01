/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-page.c: scripture reader page for the gsword window
 */

#include "reader-page.h"
#include "gsword-ui.h"
#include "reader-toolbar.h"
#include "reader-page-private.h"
#include "reader-html.h"
#include "reference-selection.h"
#include "study-panel.h"
#include "window-private.h"

#include <glib/gi18n.h>

#include <string.h>

G_DEFINE_TYPE(GswordReaderPage, gsword_reader_page, GSWORD_TYPE_PAGE)

static void apply_active_verse(GswordReaderPage *page);
static void select_verse_range(GswordReaderPage *page, gint anchor,
                               gint verse);
static void select_verse(GswordReaderPage *page, gint verse);
static void record_current_history(GswordReaderPage *page);
static void schedule_scroll_to_active(GswordReaderPage *page);
static gboolean verse_is_visible(GswordReaderPage *page, gint verse);

static const gchar reader_bridge_script[] =
    "document.addEventListener('click', function(event) {\n"
    "  if (event.target.closest('a')) return;\n"
    "  var element = event.target.closest('.gsword-verse');\n"
    "  if (!element || !element.id || element.id.charAt(0) !== 'v') return;\n"
    "  var verse = element.id.substring(1);\n"
    "  var message = (event.shiftKey ? 'range:' : 'verse:') + verse;\n"
    "  window.webkit.messageHandlers.gsword.postMessage(message);\n"
    "  event.preventDefault();\n"
    "}, true);\n"
    "document.addEventListener('contextmenu', function(event) {\n"
    "  var element = event.target.closest('.gsword-verse');\n"
    "  if (!element || !element.id || element.id.charAt(0) !== 'v') return;\n"
    "  var verse = element.id.substring(1);\n"
    "  window.webkit.messageHandlers.gsword.postMessage(\n"
    "    'context:' + verse + ':' + Math.round(event.clientX) + ':' +\n"
    "    Math.round(event.clientY));\n"
    "  event.preventDefault();\n"
    "}, true);\n"
    "window.gswordOpenContextMenu = function() {\n"
    "  var element = document.querySelector('.gsword-verse[aria-current=\"true\"]');\n"
    "  if (!element) element = document.querySelector('.gsword-verse');\n"
    "  if (!element || !element.id || element.id.charAt(0) !== 'v') return;\n"
    "  var rect = element.getBoundingClientRect();\n"
    "  window.webkit.messageHandlers.gsword.postMessage(\n"
    "    'context:' + element.id.substring(1) + ':' +\n"
    "    Math.round(rect.left + 12) + ':' +\n"
    "    Math.round(rect.top + rect.height / 2));\n"
    "};\n"
    "document.addEventListener('click', function(event) {\n"
    "  var marker = event.target.closest('.gsword-crossref-marker, .gsword-crossref-inline');\n"
    "  if (!marker) return;\n"
    "  var href = marker.getAttribute('href') || '';\n"
    "  var slash = href.lastIndexOf('/');\n"
    "  var verse = parseInt(href.substring(slash + 1), 10);\n"
    "  if (!verse) return;\n"
    "  window.webkit.messageHandlers.gsword.postMessage(\n"
    "    'xref:' + verse + ':' + Math.round(event.clientX) + ':' +\n"
    "    Math.round(event.clientY));\n"
    "  event.preventDefault();\n"
    "}, true);\n"
    "document.addEventListener('click', function(event) {\n"
    "  if (event.target.closest('.gsword-crossref-marker, .gsword-crossref-inline')) return;\n"
    "  window.webkit.messageHandlers.gsword.postMessage('xref-close');\n"
    "}, true);\n";

static void
apply_reader_typography(GswordReaderPage *page)
{
    GSettings *settings;
    gdouble font_scale = 1.0;
    gchar *script;

    if (page == NULL || page->html_view == NULL)
        return;
    settings = gsword_window_get_settings(READER_WINDOW(page));
    if (settings != NULL)
        font_scale = g_settings_get_double(settings, "font-scale");
    if (font_scale <= 0.0)
        font_scale = 1.0;
    font_scale = CLAMP(font_scale, 0.75, 2.5);
    script = g_strdup_printf(
        "document.documentElement.style.setProperty("
        "'--gsword-reading-width','%dpx');"
        "document.documentElement.style.setProperty("
        "'--gsword-paragraph-spacing','%dpx');"
        "document.documentElement.style.setProperty("
        "'--gsword-font-scale','%.3f');",
        page->reading_width, page->paragraph_spacing, font_scale);
    gsword_content_view_evaluate_javascript(page->html_view, script);
    g_free(script);
}

static void
on_reader_font_scale_changed(GSettings *settings, const gchar *key,
                             gpointer user_data)
{
    (void)settings;
    (void)key;
    apply_reader_typography(user_data);
}

static gboolean
reader_show_strongs(GswordWindow *window)
{
    GSettings *settings = gsword_window_get_settings(window);

    return settings != NULL
         ? g_settings_get_boolean(settings, "reader-show-strongs") : TRUE;
}

static gboolean
reader_show_headings(GswordWindow *window)
{
    GSettings *settings = gsword_window_get_settings(window);

    return settings != NULL
         ? g_settings_get_boolean(settings, "reader-show-headings") : TRUE;
}

static void
set_text(GswordReaderPage *page, const gchar *text)
{
    gsword_content_view_set_text(page->html_view, text);
}

static void
update_reference_compact(GswordReaderPage *page)
{
    gint window_width;
    gint available_width;
    gboolean compact;

    if (page->toolbar == NULL)
        return;
    window_width = gtk_widget_get_width(GTK_WIDGET(READER_WINDOW(page)));
    if (window_width <= 0)
        return;

    /*
     * Do not use the scrolled window width here: the full reference chooser
     * has a large minimum width and can keep the scrolled window wide even
     * after the window shrinks.  That prevents the compact switch from ever
     * firing.  Use the window width instead.
     *
     * Below 1000px the module sidebar is an overlay and does not consume
     * content width.  Above 1000px it is inline and takes roughly 260px.
     */
    available_width = window_width;
    if (window_width > 1000 && gsword_window_get_sidebar_visible(READER_WINDOW(page)))
        available_width -= 260;
    compact = available_width < 900;
    gsword_reader_toolbar_set_compact(page->toolbar, compact);
}

static gboolean
update_reference_compact_idle(gpointer user_data)
{
    GswordReaderPage *page = user_data;

    page->compact_idle_id = 0;
    update_reference_compact(page);
    return G_SOURCE_REMOVE;
}

static gboolean
update_reference_compact_timeout(gpointer user_data)
{
    update_reference_compact(user_data);
    return G_SOURCE_CONTINUE;
}

static void
on_reader_size_changed(GObject *object, GParamSpec *pspec,
                       gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)object;
    (void)pspec;
    update_reference_compact(page);
}

static void
on_reader_mapped(GtkWidget *widget, gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)widget;
    if (page->compact_idle_id != 0)
        g_source_remove(page->compact_idle_id);
    page->compact_idle_id = g_idle_add(update_reference_compact_idle, page);
    schedule_scroll_to_active(user_data);
}

gint
gsword_reader_page_get_paragraph_spacing(GswordReaderPage *page)
{
    return page != NULL ? page->paragraph_spacing : 0;
}

void
gsword_reader_page_set_paragraph_spacing(GswordReaderPage *page, gint spacing)
{
    GSettings *settings;

    if (page == NULL)
        return;
    page->paragraph_spacing = CLAMP(spacing, 0, 24);
    settings = gsword_window_get_settings(READER_WINDOW(page));
    if (settings != NULL)
        g_settings_set_int(settings, "reader-paragraph-spacing",
                           page->paragraph_spacing);
    apply_reader_typography(page);
}

gint
gsword_reader_page_get_reading_width(GswordReaderPage *page)
{
    return page != NULL ? page->reading_width : 760;
}

void
gsword_reader_page_set_reading_width(GswordReaderPage *page, gint width)
{
    GSettings *settings;

    if (page == NULL)
        return;
    page->reading_width = CLAMP(width, 480, 1200);
    settings = gsword_window_get_settings(READER_WINDOW(page));
    if (settings != NULL)
        g_settings_set_int(settings, "reader-width", page->reading_width);
    apply_reader_typography(page);
}

static void
on_empty_manage_modules(GtkButton *button, gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)button;
    gsword_window_open_library(READER_WINDOW(page));
}

static void
save_last_position(GswordReaderPage *page)
{
    GSettings *settings = gsword_window_get_settings(READER_WINDOW(page));
    GswModule *module = gsword_window_get_module(READER_WINDOW(page));
    const gchar *name;
    gchar *key;

    if (settings == NULL || module == NULL)
        return;
    name = gsw_module_get_name(module);
    key = gsword_reader_page_current_storage_key(page);
    if (name != NULL)
        g_settings_set_string(settings, "last-module", name);
    if (key != NULL)
        g_settings_set_string(settings, "last-key", key);
    g_free(key);
}

static void
record_current_history(GswordReaderPage *page)
{
    GswordWindow *self;
    GswModule *module;
    GswKey *key;
    gchar *reference;
    gchar *display;
    GswVerseKey *verse_key;

    if (page == NULL || page->history == NULL || page->history_navigating)
        return;
    self = READER_WINDOW(page);
    module = gsword_window_get_module(self);
    if (module == NULL)
        return;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) != GSW_KEY_KIND_VERSE)
        return;
    verse_key = (GswVerseKey *)key;
    reference = gsw_verse_key_get_osis_ref(verse_key);
    if (reference == NULL)
        return;
    display = g_strdup_printf("%s %d:%d",
                              gsw_verse_key_get_book_name(verse_key),
                              gsw_verse_key_get_chapter(verse_key),
                              MAX(gsw_verse_key_get_verse(verse_key), 1));
    gsword_reader_history_push(page->history,
                               gsw_module_get_name(module),
                               reference, display);
    gsword_reader_toolbar_update_history(page->toolbar);
    g_free(display);
    g_free(reference);
}

static void
on_html_load_changed(GswordContentView *view, gboolean finished,
                     gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)view;
    if (!finished)
        return;
    apply_reader_typography(page);
    apply_active_verse(page);
    gsword_reader_page_apply_highlights(page);
    if (page->find_bar != NULL && gtk_widget_get_visible(page->find_bar)) {
        const gchar *text = gtk_editable_get_text(
            GTK_EDITABLE(page->find_entry));

        if (text != NULL && *text != '\0')
            gsword_content_view_find(page->html_view, text, TRUE);
    }
    schedule_scroll_to_active(page);
}

static void
on_html_script_message(GswordContentView *view, const gchar *message,
                       gpointer user_data)
{
    GswordReaderPage *page = user_data;
    gint verse;

    (void)view;
    if (g_str_has_prefix(message, "verse:")) {
        verse = (gint)g_ascii_strtoll(message + 6, NULL, 10);
        if (verse > 0)
            select_verse(page, verse);
    } else if (g_str_has_prefix(message, "range:")) {
        gint anchor;

        verse = (gint)g_ascii_strtoll(message + 6, NULL, 10);
        if (verse < 1)
            return;
        anchor = page->range_active && page->range_start > 0
               ? page->range_start
               : page->active_verse;
        select_verse_range(page, anchor, verse);
    } else if (g_str_has_prefix(message, "context:")) {
        gchar **parts = g_strsplit(message + 8, ":", 3);

        if (parts[0] != NULL && parts[1] != NULL && parts[2] != NULL) {
            gint x = (gint)g_ascii_strtoll(parts[1], NULL, 10);
            gint y = (gint)g_ascii_strtoll(parts[2], NULL, 10);
            gint width;
            gint height;

            verse = (gint)g_ascii_strtoll(parts[0], NULL, 10);
            if (verse > 0) {
                gint first = MIN(page->range_start, page->range_end);
                gint last = MAX(page->range_start, page->range_end);
                GtkWidget *widget = gsword_content_view_get_widget(
                    page->html_view);

                width = widget != NULL ? gtk_widget_get_width(widget) : 0;
                height = widget != NULL ? gtk_widget_get_height(widget) : 0;
                if (width <= 0 || height <= 0) {
                    x = 0;
                    y = 0;
                } else {
                    x = CLAMP(x, 0, width - 1);
                    y = CLAMP(y, 0, height - 1);
                }
                if (!page->range_active || verse < first || verse > last)
                    select_verse(page, verse);
                gsword_reader_page_show_context_menu(page, x, y);
            }
        }
        g_strfreev(parts);
    } else if (g_strcmp0(message, "xref-close") == 0) {
        if (page->crossref_menu != NULL)
            gtk_popover_popdown(page->crossref_menu);
    } else if (g_str_has_prefix(message, "xref:")) {
        gchar **parts = g_strsplit(message + 5, ":", 3);

        if (parts[0] != NULL && parts[1] != NULL && parts[2] != NULL) {
            gint x = (gint)g_ascii_strtoll(parts[1], NULL, 10);
            gint y = (gint)g_ascii_strtoll(parts[2], NULL, 10);
            gint width;
            gint height;

            verse = (gint)g_ascii_strtoll(parts[0], NULL, 10);
            if (verse > 0) {
                GtkWidget *widget = gsword_content_view_get_widget(
                    page->html_view);

                width = widget != NULL ? gtk_widget_get_width(widget) : 0;
                height = widget != NULL ? gtk_widget_get_height(widget) : 0;
                if (width <= 0 || height <= 0) {
                    x = 0;
                    y = 0;
                } else {
                    x = CLAMP(x, 0, width - 1);
                    y = CLAMP(y, 0, height - 1);
                }
                select_verse(page, verse);
                gsword_reader_page_show_crossref_menu(page, x, y);
            }
        }
        g_strfreev(parts);
    } else if (g_str_has_prefix(message, "copy-result:")) {
        gsword_reader_page_copy_result(page, message + 12);
    }
}

static void
on_html_link_activated(GswordContentView *view, const gchar *uri,
                       gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)view;
    gsword_window_handle_link(READER_WINDOW(page), uri,
                              GSWORD_LINK_SOURCE_READER);
}

void
gsword_reader_page_update_favorite(GswordReaderPage *page)
{
    if (page != NULL && page->toolbar != NULL)
        gsword_reader_toolbar_update_favorite(page->toolbar);
}

void
gsword_reader_page_refresh(GswordReaderPage *page)
{
    GswordWindow *self;
    GswModule *module;
    GError *error = NULL;
    gchar *text;
    gchar *status;

    if (page == NULL)
        return;
    self = READER_WINDOW(page);
    module = gsword_window_get_module(self);
    gsword_reader_page_clear_range(page);
    if (module == NULL) {
        set_text(page,
            _("No modules found.\n\nInstall SWORD modules or start gsword with "
              "--library PATH."));
        gsword_window_set_status(self, _("No modules found"));
        gtk_widget_set_visible(page->empty_bar, TRUE);
        gsword_reader_toolbar_set_available(page->toolbar, FALSE);
        gsword_reader_page_sync_reference_chooser(page);
        gsword_window_refresh_search_index(self);
        return;
    }
    gtk_widget_set_visible(page->empty_bar, FALSE);
    gsword_reader_toolbar_set_available(page->toolbar, TRUE);

    if (gsw_key_get_kind(gsw_module_get_key(module)) ==
        GSW_KEY_KIND_VERSE) {
        GswVerseKey *key = (GswVerseKey *)gsw_module_get_key(module);

        if (gsw_verse_key_get_book(key) >= 1 &&
            gsw_verse_key_get_chapter(key) >= 1) {
            GswordStudyPanel *study =
                gsword_reader_page_get_study_panel(page);
            GswModule *commentary = study != NULL
                ? gsword_study_panel_get_commentary_module(study) : NULL;

            text = gsword_reader_html_document_with_options(
                module, commentary, reader_show_strongs(self),
                reader_show_headings(self));
            if (text != NULL) {
                gsword_content_view_set_html(page->html_view, text, NULL);
                g_free(text);
            } else {
                set_text(page, _("Cannot render this chapter."));
            }
        } else {
            text = gsw_module_get_render_html(module, &error);
            if (text != NULL) {
                gsword_content_view_set_module_html(
                    page->html_view, gsw_module_get_name(module), NULL,
                    text);
                g_free(text);
            } else {
                gsword_window_show_error(self, _("Cannot read entry"),
                                         error);
                return;
            }
        }
    } else {
        text = gsw_module_get_render_html(module, &error);
        if (text != NULL) {
            gsword_content_view_set_module_html(
                page->html_view, gsw_module_get_name(module), NULL, text);
            g_free(text);
        } else {
            gsword_window_show_error(self, _("Cannot read entry"), error);
            return;
        }
    }

    status = g_strdup(gsw_module_get_name(module));
    gsword_window_set_status(self, status);
    g_free(status);

    gsword_study_panel_refresh(page->study_panel);
    gsword_window_refresh_search_index(self);
    gsword_reader_page_sync_reference_chooser(page);
    if (page->toolbar != NULL)
        gsword_reader_toolbar_update_favorite(page->toolbar);
    gsword_window_sync_workspace_from_reader(self);
    save_last_position(page);
    record_current_history(page);
}

void
gsword_reader_page_set_show_strongs(GswordReaderPage *page, gboolean show)
{
    gboolean range_active;
    gint range_start;
    gint range_end;

    if (page == NULL)
        return;
    range_active = page->range_active;
    range_start = page->range_start;
    range_end = page->range_end;
    gsword_reader_page_refresh(page);
    if (range_active)
        select_verse_range(page, range_start, range_end);
    (void)show;
}

void
gsword_reader_page_set_show_headings(GswordReaderPage *page, gboolean show)
{
    gboolean range_active;
    gint range_start;
    gint range_end;

    if (page == NULL)
        return;
    range_active = page->range_active;
    range_start = page->range_start;
    range_end = page->range_end;
    gsword_reader_page_refresh(page);
    if (range_active)
        select_verse_range(page, range_start, range_end);
    (void)show;
}

gboolean
gsword_reader_page_set_key_text(GswordReaderPage *page, const gchar *text)
{
    GswordWindow *self;
    GswModule *module;
    GError *error = NULL;
    gchar *normalized;

    if (page == NULL)
        return FALSE;
    self = READER_WINDOW(page);
    module = gsword_window_get_module(self);
    if (module == NULL)
        return FALSE;
    normalized = gsword_window_normalize_reference(text);
    if (!gsw_module_set_key_text(module, normalized, &error)) {
        gsword_window_show_error(self, _("Cannot set key"), error);
        g_free(normalized);
        return FALSE;
    }
    g_free(normalized);
    gsword_reader_page_refresh(page);
    return TRUE;
}

void
gsword_reader_page_set_initial_key(GswordReaderPage *page)
{
    GswModule *module;

    if (page == NULL)
        return;
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module == NULL)
        return;

    if (gsw_key_get_kind(gsw_module_get_key(module)) ==
        GSW_KEY_KIND_VERSE) {
        if (gsw_module_set_key_text(module, "Gen 1:1", NULL))
            return;
        if (gsw_module_set_key_text(module, "Matt 1:1", NULL))
            return;
    }
    gsw_module_set_position(module, GSW_POSITION_TOP, NULL);
}

void
gsword_reader_page_begin_reference_edit(GswordReaderPage *page)
{
    if (page != NULL && page->toolbar != NULL)
        gsword_reader_toolbar_begin_reference_edit(page->toolbar);
}

void
gsword_reader_page_activate_reference(GswordReaderPage *page)
{
    GswModule *module;
    GswKey *key;
    gboolean same_chapter = FALSE;
    gint book;
    gint chapter;
    gint verse;
    gint verse_end;
    gchar *osis;
    gchar *text;

    if (page == NULL || page->reference_chooser == NULL)
        return;
    if (!gsword_reference_chooser_get_reference(page->reference_chooser,
                                                &book, &chapter, &verse))
        return;
    verse_end = gsword_reference_chooser_get_verse_end(
        page->reference_chooser);
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module != NULL) {
        key = gsw_module_get_key(module);
        if (gsw_key_get_kind(key) == GSW_KEY_KIND_VERSE) {
            GswVerseKey *verse_key = (GswVerseKey *)key;

            same_chapter =
                gsw_verse_key_get_global_book_number(verse_key) == book &&
                gsw_verse_key_get_chapter(verse_key) == chapter;
        }
    }
    if (same_chapter) {
        gboolean visible = verse_is_visible(page, verse);

        if (verse_end > verse)
            select_verse_range(page, verse, verse_end);
        else
            select_verse(page, verse);
        if (!visible)
            schedule_scroll_to_active(page);
        return;
    }
    osis = gsword_reference_chooser_dup_osis(page->reference_chooser);
    if (osis == NULL || *osis == '\0') {
        g_free(osis);
        return;
    }
    text = g_strdup_printf("%s %d:%d", osis, chapter, verse);
    if (!gsword_reader_page_set_key_text(page, text)) {
        gsword_reader_page_sync_reference_chooser(page);
    } else if (verse_end > verse) {
        select_verse_range(page, verse, verse_end);
    }
    g_free(text);
    g_free(osis);
}

gchar *
gsword_reader_page_current_storage_key(GswordReaderPage *page)
{
    GswModule *module;
    GswKey *key;

    if (page == NULL)
        return NULL;
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module == NULL)
        return NULL;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) == GSW_KEY_KIND_VERSE)
        return gsw_verse_key_get_osis_ref((GswVerseKey *)key);
    return g_strdup(gsw_module_get_key_text(module));
}

gchar *
gsword_reader_page_current_osis_range(GswordReaderPage *page)
{
    GswModule *module;
    GswKey *key;
    gchar *osis;
    const gchar *dot;
    gint first;
    gint last;

    if (page == NULL)
        return NULL;
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module == NULL)
        return NULL;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) != GSW_KEY_KIND_VERSE)
        return g_strdup(gsw_module_get_key_text(module));
    osis = gsw_verse_key_get_osis_ref((GswVerseKey *)key);
    if (osis == NULL || !page->range_active ||
        page->range_start < 1 || page->range_end < 1)
        return osis;

    dot = strrchr(osis, '.');
    if (dot == NULL)
        return osis;
    first = MIN(page->range_start, page->range_end);
    last = MAX(page->range_start, page->range_end);
    {
        gchar *prefix = g_strndup(osis, (gsize)(dot - osis + 1));
        gchar *start = g_strdup_printf("%s%d", prefix, first);
        gchar *end = g_strdup_printf("%s%d", prefix, last);
        gchar *result = g_strdup_printf("%s-%s", start, end);

        g_free(end);
        g_free(start);
        g_free(prefix);
        g_free(osis);
        return result;
    }
}

gchar *
gsword_reader_page_current_display_key(GswordReaderPage *page)
{
    GswModule *module;

    if (page == NULL)
        return NULL;
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module == NULL)
        return NULL;
    return g_strdup(gsw_module_get_key_text(module));
}

gchar *
gsword_reader_page_current_reference(GswordReaderPage *page)
{
    GswModule *module;
    GswKey *key;

    if (page == NULL)
        return NULL;
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module == NULL)
        return NULL;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) == GSW_KEY_KIND_VERSE) {
        GswVerseKey *verse_key = (GswVerseKey *)key;
        gint book = gsw_verse_key_get_book(verse_key);
        gint chapter = gsw_verse_key_get_chapter(verse_key);
        gint verse = gsw_verse_key_get_verse(verse_key);

        if (book >= 1 && chapter >= 1) {
            if (page->range_active && page->range_start > 0 &&
                page->range_end > 0) {
                gint first = MIN(page->range_start, page->range_end);
                gint last = MAX(page->range_start, page->range_end);

                return g_strdup_printf("%s %d:%d-%d",
                                       gsw_verse_key_get_book_name(verse_key),
                                       chapter, first, last);
            }
            return g_strdup_printf("%s %d:%d",
                                   gsw_verse_key_get_book_name(verse_key),
                                   chapter, verse > 0 ? verse : 1);
        }
    }
    return g_strdup(gsw_module_get_key_text(module));
}

gchar *
gsword_reader_page_current_start_reference(GswordReaderPage *page)
{
    GswModule *module;
    GswKey *key;

    if (page == NULL)
        return NULL;
    module = gsword_window_get_module(READER_WINDOW(page));
    if (module == NULL)
        return NULL;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) == GSW_KEY_KIND_VERSE && page->range_active &&
        page->range_start > 0 && page->range_end > 0) {
        GswVerseKey *verse_key = (GswVerseKey *)key;
        gint book = gsw_verse_key_get_book(verse_key);
        gint chapter = gsw_verse_key_get_chapter(verse_key);

        if (book >= 1 && chapter >= 1) {
            return g_strdup_printf("%s %d:%d",
                                   gsw_verse_key_get_book_name(verse_key),
                                   chapter,
                                   MIN(page->range_start, page->range_end));
        }
    }
    return gsword_reader_page_current_reference(page);
}

static void
apply_active_verse(GswordReaderPage *page)
{
    GswModule *module = gsword_window_get_module(READER_WINDOW(page));
    gint active;

    if (page == NULL)
        return;

    if (module != NULL &&
        gsw_key_get_kind(gsw_module_get_key(module)) == GSW_KEY_KIND_VERSE) {
        active = gsw_verse_key_get_verse(
            (GswVerseKey *)gsw_module_get_key(module));
        if (active < 1)
            active = 1;
    } else {
        active = 1;
    }
    page->active_verse = active;

    if (page->html_view != NULL) {
        gchar *script = g_strdup_printf(
            "(function(){"
            "document.querySelectorAll('.gsword-verse').forEach("
            "function(e){e.classList.remove('gsword-active');"
            "e.removeAttribute('aria-current');});"
            "var active=document.getElementById('v%d');"
            "if(active){active.classList.add('gsword-active');"
            "active.setAttribute('aria-current','true');}"
            "})()", active);

        gsword_content_view_evaluate_javascript(page->html_view, script);
        g_free(script);
        gsword_reader_page_apply_range(page);
        return;
    }
}

static void
scroll_to_active_verse(GswordReaderPage *page)
{
    gint active;

    if (page == NULL)
        return;
    active = page->active_verse;
    if (active < 1)
        return;
    if (page->html_view != NULL) {
        gchar *script = g_strdup_printf(
            "(function(){var e=document.getElementById('v%d');"
            "if(e)e.scrollIntoView({block:'center'});})()", active);

        gsword_content_view_evaluate_javascript(page->html_view, script);
        g_free(script);
        return;
    }
}

static gboolean
verse_is_visible(GswordReaderPage *page, gint verse)
{
    (void)page;
    (void)verse;
    return FALSE;
}

static gboolean
scroll_to_active_idle(gpointer user_data)
{
    GswordReaderPage *page = user_data;

    page->scroll_idle = 0;
    scroll_to_active_verse(page);
    return G_SOURCE_REMOVE;
}

static void
schedule_scroll_to_active(GswordReaderPage *page)
{
    if (page->scroll_idle != 0)
        g_source_remove(page->scroll_idle);
    page->scroll_idle = g_timeout_add(200, scroll_to_active_idle, page);
}

void
gsword_reader_page_scroll_to_active(GswordReaderPage *page)
{
    schedule_scroll_to_active(page);
}

static void
select_verse_range(GswordReaderPage *page, gint anchor, gint verse)
{
    GswModule *module = gsword_window_get_module(READER_WINDOW(page));
    GswVerseKey *key;
    GError *error = NULL;
    gint maximum;
    gchar *text;

    if (module == NULL ||
        gsw_key_get_kind(gsw_module_get_key(module)) != GSW_KEY_KIND_VERSE)
        return;
    key = (GswVerseKey *)gsw_module_get_key(module);
    maximum = gsw_verse_key_get_verse_max(key);
    if (verse < 1 || verse > maximum)
        return;
    if (anchor < 1 || anchor > maximum)
        anchor = page->active_verse;
    if (anchor < 1 || anchor > maximum)
        anchor = verse;

    gsw_verse_key_set_verse(key, anchor);
    text = g_strdup(gsw_module_get_key_text(module));
    if (!gsw_module_set_key_text(module, text, &error)) {
        gsword_window_show_error(READER_WINDOW(page), _("Cannot set key"), error);
        g_free(text);
        return;
    }
    g_free(text);

    page->range_active = TRUE;
    page->range_start = anchor;
    page->range_end = verse;
    page->active_verse = anchor;
    gsword_reader_page_update_reference_status(page);
    gsword_study_panel_refresh(page->study_panel);
    apply_active_verse(page);
    gsword_window_sync_workspace_from_reader(READER_WINDOW(page));
    save_last_position(page);
    record_current_history(page);
}

void
gsword_reader_page_select_range(GswordReaderPage *page, gint anchor, gint verse)
{
    if (page == NULL)
        return;
    select_verse_range(page, anchor, verse);
}

static void
select_verse(GswordReaderPage *page, gint verse)
{
    GswModule *module = gsword_window_get_module(READER_WINDOW(page));
    GswKey *key;
    GError *error = NULL;
    gchar *text;

    if (module == NULL)
        return;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) != GSW_KEY_KIND_VERSE)
        return;
    if (verse < 1 || verse > gsw_verse_key_get_verse_max((GswVerseKey *)key))
        return;

    gsword_reader_page_clear_range(page);
    gsw_verse_key_set_verse((GswVerseKey *)key, verse);
    text = g_strdup(gsw_module_get_key_text(module));
    if (!gsw_module_set_key_text(module, text, &error)) {
        gsword_window_show_error(READER_WINDOW(page), _("Cannot set key"), error);
        g_free(text);
        return;
    }
    g_free(text);
    page->active_verse = verse;
    gsword_reader_page_update_reference_status(page);
    gsword_study_panel_refresh(page->study_panel);
    apply_active_verse(page);
    gsword_window_sync_workspace_from_reader(READER_WINDOW(page));
    save_last_position(page);
    record_current_history(page);
}

void
gsword_reader_page_toggle_highlight(GswordReaderPage *page)
{
    GswordWindow *self;
    GswordNotesStore *notes;
    GswModule *module;
    gchar *storage_key;
    GError *error = NULL;

    if (page == NULL)
        return;
    self = READER_WINDOW(page);
    notes = gsword_window_get_notes_store(self);
    module = gsword_window_get_module(self);
    if (notes == NULL || module == NULL)
        return;
    storage_key = gsword_reader_page_current_storage_key(page);
    if (storage_key == NULL)
        return;
    if (gsword_notes_store_has_highlight(
            notes, gsw_module_get_name(module), storage_key)) {
        gsword_notes_store_clear_highlight(
            notes, gsw_module_get_name(module), storage_key, &error);
        gsword_window_toast(self, _("Highlight removed"));
    } else {
        gsword_notes_store_set_highlight(
            notes, gsw_module_get_name(module), storage_key,
            "#fff0a8", &error);
        gsword_window_toast(self, _("Verse highlighted"));
    }
    if (error != NULL)
        gsword_window_show_error(self, _("Cannot update highlight"), error);
    g_free(storage_key);
    gsword_reader_page_apply_highlights(page);
}

void
gsword_reader_page_set_focus_mode(GswordReaderPage *page, gboolean focus)
{
    if (page == NULL || page->focus_mode == focus)
        return;
    page->focus_mode = focus;
    if (focus) {
        page->focus_sidebar_visible =
            gsword_window_get_sidebar_visible(READER_WINDOW(page));
        page->focus_study_visible =
            gtk_widget_get_visible(page->study_widget);
        gsword_window_set_sidebar_visible(READER_WINDOW(page), FALSE);
        gtk_widget_set_visible(page->study_widget, FALSE);
        } else {
        gsword_window_set_sidebar_visible(
            READER_WINDOW(page), page->focus_sidebar_visible);
        gtk_widget_set_visible(page->study_widget, page->focus_study_visible);
        }
    gsword_reader_toolbar_set_focus_mode(page->toolbar, focus);
}

GswordStudyPanel *
gsword_reader_page_get_study_panel(GswordReaderPage *page)
{
    return page != NULL ? page->study_panel : NULL;
}

GtkWidget *
gsword_reader_page_widget(GswordReaderPage *page)
{
    g_return_val_if_fail(GSWORD_IS_READER_PAGE(page), NULL);
    return gsword_page_get_widget(GSWORD_PAGE(page));
}

static gboolean
navigate_history_entry(GswordReaderPage *page,
                       const GswordReaderHistoryEntry *entry)
{
    GswordWindow *self;
    GswModule *module;

    if (page == NULL || entry == NULL)
        return FALSE;
    self = READER_WINDOW(page);
    page->history_navigating = TRUE;
    module = gsword_window_get_module(self);
    if (module == NULL ||
        g_strcmp0(gsw_module_get_name(module), entry->module) != 0)
        gsword_window_load_module(self, entry->module);
    module = gsword_window_get_module(self);
    if (module == NULL ||
        g_strcmp0(gsw_module_get_name(module), entry->module) != 0) {
        page->history_navigating = FALSE;
        return FALSE;
    }
    if (!gsword_window_set_key_text(self, entry->reference)) {
        page->history_navigating = FALSE;
        return FALSE;
    }
    page->history_navigating = FALSE;
    return TRUE;
}

gboolean
gsword_reader_page_history_can_back(GswordReaderPage *page)
{
    return page != NULL &&
           gsword_reader_history_can_back(page->history);
}

gboolean
gsword_reader_page_history_can_forward(GswordReaderPage *page)
{
    return page != NULL &&
           gsword_reader_history_can_forward(page->history);
}

gboolean
gsword_reader_page_history_back(GswordReaderPage *page)
{
    const GswordReaderHistoryEntry *entry;
    gint previous;
    gboolean result;

    if (!gsword_reader_page_history_can_back(page))
        return FALSE;
    previous = gsword_reader_page_history_current(page);
    entry = gsword_reader_history_back(page->history);
    result = navigate_history_entry(page, entry);
    if (!result)
        gsword_reader_history_set_current(page->history, (guint)previous);
    gsword_reader_toolbar_update_history(page->toolbar);
    return result;
}

gboolean
gsword_reader_page_history_forward(GswordReaderPage *page)
{
    const GswordReaderHistoryEntry *entry;
    gint previous;
    gboolean result;

    if (!gsword_reader_page_history_can_forward(page))
        return FALSE;
    previous = gsword_reader_page_history_current(page);
    entry = gsword_reader_history_forward(page->history);
    result = navigate_history_entry(page, entry);
    if (!result)
        gsword_reader_history_set_current(page->history, (guint)previous);
    gsword_reader_toolbar_update_history(page->toolbar);
    return result;
}

gboolean
gsword_reader_page_history_jump(GswordReaderPage *page, guint index)
{
    const GswordReaderHistoryEntry *entry;

    if (page == NULL || page->history == NULL)
        return FALSE;
    entry = gsword_reader_history_get_entry(page->history, index);
    if (entry == NULL)
        return FALSE;
    if (!navigate_history_entry(page, entry))
        return FALSE;
    gsword_reader_history_set_current(page->history, index);
    gsword_reader_toolbar_update_history(page->toolbar);
    return TRUE;
}

void
gsword_reader_page_history_clear(GswordReaderPage *page)
{
    if (page == NULL || page->history == NULL)
        return;
    gsword_reader_history_clear(page->history);
    gsword_reader_toolbar_update_history(page->toolbar);
}

guint
gsword_reader_page_history_count(GswordReaderPage *page)
{
    return page != NULL ? gsword_reader_history_get_length(page->history) : 0;
}

gint
gsword_reader_page_history_current(GswordReaderPage *page)
{
    return page != NULL
         ? gsword_reader_history_get_current_index(page->history) : -1;
}

const GswordReaderHistoryEntry *
gsword_reader_page_history_entry(GswordReaderPage *page, guint index)
{
    return page != NULL
         ? gsword_reader_history_get_entry(page->history, index) : NULL;
}

static void
on_study_position_changed(GObject *object, GParamSpec *pspec,
                          gpointer user_data)
{
    GswordReaderPage *page = user_data;
    GSettings *settings = gsword_window_get_settings(READER_WINDOW(page));
    gint width = gtk_widget_get_width(GTK_WIDGET(object));
    gint position = gtk_paned_get_position(GTK_PANED(object));
    gint study_width = width - position;

    (void)pspec;
    if (page->updating_study_width || settings == NULL ||
        !gtk_widget_get_visible(page->study_widget) ||
        study_width < 200 || study_width > width - 160)
        return;
    page->study_width = study_width;
    g_settings_set_int(settings, "study-width", study_width);
}

static void
on_paned_width_changed(GObject *object, GParamSpec *pspec,
                       gpointer user_data)
{
    GswordReaderPage *page = user_data;
    gint width = gtk_widget_get_width(GTK_WIDGET(object));

    (void)pspec;
    if (page->study_width_ready || page->updating_study_width ||
        !gtk_widget_get_visible(page->study_widget) ||
        width <= page->study_width + 160)
        return;
    page->updating_study_width = TRUE;
    gtk_paned_set_position(GTK_PANED(object), width - page->study_width);
    page->updating_study_width = FALSE;
    page->study_width_ready = TRUE;
}

static void
on_study_visible_changed(GObject *object, GParamSpec *pspec,
                         gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)object;
    (void)pspec;
    if (gtk_widget_get_visible(page->study_widget)) {
        gint width = gtk_widget_get_width(GTK_WIDGET(page->paned));

        page->study_width_ready = FALSE;
        if (width > page->study_width + 160) {
            page->updating_study_width = TRUE;
            gtk_paned_set_position(page->paned,
                                   width - page->study_width);
            page->updating_study_width = FALSE;
            page->study_width_ready = TRUE;
        }
    }
}

static void
on_find_changed(GtkSearchEntry *entry, gpointer user_data)
{
    GswordReaderPage *page = user_data;
    const gchar *text = gtk_editable_get_text(GTK_EDITABLE(entry));

    if (text == NULL || *text == '\0') {
        gsword_content_view_find_stop(page->html_view);
        gtk_label_set_text(page->find_status, "");
        return;
    }
    gsword_content_view_find(page->html_view, text, TRUE);
}

static void
on_find_result(GswordContentView *view, gboolean found, guint count,
               gpointer user_data)
{
    GswordReaderPage *page = user_data;
    gchar *text;

    (void)view;
    if (!found) {
        gtk_label_set_text(page->find_status, _("No matches"));
        return;
    }
    text = g_strdup_printf(_("%u matches"), count);
    gtk_label_set_text(page->find_status, text);
    g_free(text);
}

static void
on_find_next_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    gsword_content_view_find_next(user_data);
}

static void
on_find_previous_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    gsword_content_view_find_previous(user_data);
}

static void
on_find_close_clicked(GtkButton *button, gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)button;
    gsword_content_view_find_stop(page->html_view);
    gtk_widget_set_visible(page->find_bar, FALSE);
    gtk_label_set_text(page->find_status, "");
}

static gboolean
on_html_key_pressed(GtkEventControllerKey *controller, guint keyval,
                    guint keycode, GdkModifierType state, gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)controller;
    (void)keycode;
    if (keyval == GDK_KEY_Escape && page->crossref_menu != NULL &&
        gtk_widget_get_visible(GTK_WIDGET(page->crossref_menu))) {
        gtk_popover_popdown(page->crossref_menu);
        return GDK_EVENT_STOP;
    }
    if ((keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK) != 0) ||
        keyval == GDK_KEY_Menu) {
        gsword_content_view_evaluate_javascript(
            page->html_view,
            "window.gswordOpenContextMenu&&window.gswordOpenContextMenu();");
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

static gboolean
on_find_entry_key(GtkEventControllerKey *controller, guint keyval,
                  guint keycode, GdkModifierType state, gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)controller;
    (void)keycode;
    if (keyval == GDK_KEY_Escape) {
        gsword_content_view_find_stop(page->html_view);
        gtk_widget_set_visible(page->find_bar, FALSE);
        gtk_label_set_text(page->find_status, "");
        gtk_widget_grab_focus(gsword_content_view_get_widget(page->html_view));
        return GDK_EVENT_STOP;
    }
    if (keyval == GDK_KEY_Return || keyval == GDK_KEY_KP_Enter) {
        if ((state & GDK_SHIFT_MASK) != 0)
            gsword_content_view_find_previous(page->html_view);
        else
            gsword_content_view_find_next(page->html_view);
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

void
gsword_reader_page_show_find(GswordReaderPage *page)
{
    if (page == NULL || page->find_bar == NULL)
        return;
    gtk_widget_set_visible(page->find_bar, TRUE);
    gtk_widget_grab_focus(GTK_WIDGET(page->find_entry));
    gtk_editable_select_region(GTK_EDITABLE(page->find_entry), 0, -1);
}

static gboolean
on_reader_key_pressed(GtkEventControllerKey *controller, guint keyval,
                      guint keycode, GdkModifierType state, gpointer user_data)
{
    GswordReaderPage *page = user_data;

    (void)controller;
    (void)keycode;
    if (keyval == GDK_KEY_F11) {
        gsword_reader_page_set_focus_mode(page, !page->focus_mode);
        return GDK_EVENT_STOP;
    }
    if (keyval == GDK_KEY_f &&
        (state & (GDK_CONTROL_MASK | GDK_SHIFT_MASK)) == GDK_CONTROL_MASK) {
        gsword_reader_page_show_find(page);
        return GDK_EVENT_STOP;
    }
    if (keyval == GDK_KEY_Escape && page->crossref_menu != NULL &&
        gtk_widget_get_visible(GTK_WIDGET(page->crossref_menu))) {
        gtk_popover_popdown(page->crossref_menu);
        return GDK_EVENT_STOP;
    }
    if ((keyval == GDK_KEY_F10 && (state & GDK_SHIFT_MASK) != 0) ||
        keyval == GDK_KEY_Menu) {
        gsword_content_view_evaluate_javascript(
            page->html_view,
            "window.gswordOpenContextMenu&&window.gswordOpenContextMenu();");
        return GDK_EVENT_STOP;
    }
    if (keyval == GDK_KEY_Escape && page->find_bar != NULL &&
        gtk_widget_get_visible(page->find_bar)) {
        gsword_content_view_find_stop(page->html_view);
        gtk_widget_set_visible(page->find_bar, FALSE);
        gtk_label_set_text(page->find_status, "");
        gtk_widget_grab_focus(gsword_content_view_get_widget(page->html_view));
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

static void
gsword_reader_page_dispose(GObject *object)
{
    GswordReaderPage *page = GSWORD_READER_PAGE(object);

    if (page->scroll_idle != 0) {
        g_source_remove(page->scroll_idle);
        page->scroll_idle = 0;
    }
    if (page->compact_timeout_id != 0) {
        g_source_remove(page->compact_timeout_id);
        page->compact_timeout_id = 0;
    }
    if (page->compact_idle_id != 0) {
        g_source_remove(page->compact_idle_id);
        page->compact_idle_id = 0;
    }
    if (page->crossref_idle != 0) {
        g_source_remove(page->crossref_idle);
        page->crossref_idle = 0;
    }
    gsword_page_dispose_popover(&page->context_menu);
    gsword_page_dispose_popover(&page->crossref_menu);
    g_clear_object(&page->crossref_preview_module);
    g_free(page->crossref_preview_name);
    g_clear_object(&page->html_view);
    gsword_reader_history_free(page->history);
    page->history = NULL;
    gsword_reference_context_clear(&page->reference_context);
    gsword_reference_context_clear(&page->compact_reference_context);

    G_OBJECT_CLASS(gsword_reader_page_parent_class)->dispose(object);
}

static void
gsword_reader_page_class_init(GswordReaderPageClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = gsword_reader_page_dispose;
}

static void
gsword_reader_page_init(GswordReaderPage *page)
{
    (void)page;
}

GswordReaderPage *
gsword_reader_page_new(GswordWindow *window)
{
    GswordReaderPage *page = g_object_new(gsword_reader_page_get_type(), NULL);
    GtkWidget *reader_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    GtkWidget *empty_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    GtkWidget *empty_label = gtk_label_new(
        _("No Bible text module is installed."));
    GtkWidget *empty_manage = gtk_button_new_with_label(_("Manage modules"));
    GtkWidget *find_bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *find_entry = gtk_search_entry_new();
    GtkWidget *find_prev;
    GtkWidget *find_next;
    GtkWidget *find_close;
    GtkWidget *find_status;
    GtkWidget *view_stack;
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_HORIZONTAL);
    GtkWidget *study_widget;
    GSettings *settings;
    gint study_width = 320;

    gsword_page_set_window(GSWORD_PAGE(page), window);
    gsword_page_set_widget(GSWORD_PAGE(page), reader_box);
    g_signal_connect_object(reader_box, "notify::width",
                            G_CALLBACK(on_reader_size_changed), page, 0);
    page->reading_width = 760;
    page->compact_timeout_id = g_timeout_add(
        200, update_reference_compact_timeout, page);
    settings = gsword_window_get_settings(window);
    if (settings != NULL) {
        page->paragraph_spacing = CLAMP(
            g_settings_get_int(settings, "reader-paragraph-spacing"), 0, 24);
        page->reading_width = CLAMP(
            g_settings_get_int(settings, "reader-width"), 480, 1200);
        g_signal_connect_object(settings, "changed::font-scale",
                                G_CALLBACK(on_reader_font_scale_changed),
                                page, 0);
    }
    page->history = gsword_reader_history_new(
        gsword_window_get_settings(window), 50);
    page->toolbar = gsword_reader_toolbar_new(window, page);
    page->reference_chooser = gsword_reader_toolbar_get_reference_chooser(
        page->toolbar);
    page->compact_reference_chooser =
        gsword_reader_toolbar_get_compact_reference_chooser(page->toolbar);
    page->study_panel = gsword_study_panel_new(window);

    gtk_search_entry_set_placeholder_text(
        GTK_SEARCH_ENTRY(find_entry), _("Find in chapter"));
    gtk_widget_set_hexpand(find_entry, TRUE);
    find_prev = gtk_button_new_from_icon_name("go-up-symbolic");
    find_next = gtk_button_new_from_icon_name("go-down-symbolic");
    find_close = gtk_button_new_from_icon_name("window-close-symbolic");
    gtk_widget_add_css_class(find_prev, "flat");
    gtk_widget_add_css_class(find_next, "flat");
    gtk_widget_add_css_class(find_close, "flat");
    gtk_widget_set_tooltip_text(find_prev, _("Previous match"));
    gtk_widget_set_tooltip_text(find_next, _("Next match"));
    gtk_widget_set_tooltip_text(find_close, _("Close find bar"));
    find_status = gtk_label_new("");
    gtk_widget_add_css_class(find_status, "dim-label");
    gtk_box_append(GTK_BOX(find_bar), find_entry);
    gtk_box_append(GTK_BOX(find_bar), find_status);
    gtk_box_append(GTK_BOX(find_bar), find_prev);
    gtk_box_append(GTK_BOX(find_bar), find_next);
    gtk_box_append(GTK_BOX(find_bar), find_close);
    gtk_widget_set_margin_start(find_bar, 8);
    gtk_widget_set_margin_end(find_bar, 8);
    gtk_widget_set_margin_top(find_bar, 4);
    gtk_widget_set_margin_bottom(find_bar, 4);
    gtk_widget_set_visible(find_bar, FALSE);
    page->find_bar = find_bar;
    page->find_entry = GTK_SEARCH_ENTRY(find_entry);
    page->find_status = GTK_LABEL(find_status);
    g_signal_connect(find_entry, "search-changed",
                     G_CALLBACK(on_find_changed), page);
    {
        GtkEventController *key = gtk_event_controller_key_new();

        gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
        g_signal_connect(key, "key-pressed",
                         G_CALLBACK(on_find_entry_key), page);
        gtk_widget_add_controller(find_entry, key);
    }
    g_signal_connect(find_prev, "clicked",
                     G_CALLBACK(on_find_previous_clicked), page);
    g_signal_connect(find_next, "clicked",
                     G_CALLBACK(on_find_next_clicked), page);
    g_signal_connect(find_close, "clicked",
                     G_CALLBACK(on_find_close_clicked), page);

    g_signal_connect_object(window, "notify::width",
                            G_CALLBACK(on_reader_size_changed), page, 0);
    {
        GtkWidget *html_widget;

        page->html_view = gsword_content_view_new();
        gsword_content_view_set_manager(page->html_view,
                                        gsword_window_get_manager(window));
        gsword_content_view_add_document_script(page->html_view,
                                                reader_bridge_script);
        g_signal_connect(page->html_view, "load-changed",
                         G_CALLBACK(on_html_load_changed), page);
        g_signal_connect(page->html_view, "script-message",
                         G_CALLBACK(on_html_script_message), page);
        g_signal_connect(page->html_view, "link-activated",
                         G_CALLBACK(on_html_link_activated), page);
        g_signal_connect(page->html_view, "find-result",
                         G_CALLBACK(on_find_result), page);
        html_widget = gsword_content_view_get_widget(page->html_view);
        gtk_widget_set_hexpand(html_widget, TRUE);
        gtk_widget_set_vexpand(html_widget, TRUE);
        {
            GtkEventController *key = gtk_event_controller_key_new();

            gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
            g_signal_connect(key, "key-pressed",
                             G_CALLBACK(on_html_key_pressed), page);
            gtk_widget_add_controller(html_widget, key);
        }

        gsword_reader_page_build_context_menu(page);
        gtk_widget_set_parent(GTK_WIDGET(page->context_menu), html_widget);
        gsword_reader_page_build_crossref_menu(page);
        gtk_widget_set_parent(GTK_WIDGET(page->crossref_menu), html_widget);
        view_stack = html_widget;
        g_signal_connect_object(view_stack, "map",
                                G_CALLBACK(on_reader_mapped), page, 0);
    }
    page->view_stack = view_stack;
    study_widget = gsword_study_panel_widget(page->study_panel);
    page->study_widget = study_widget;
    page->paned = GTK_PANED(paned);
    gtk_widget_set_vexpand(paned, TRUE);
    gtk_widget_set_hexpand(paned, TRUE);
    gtk_widget_set_hexpand(view_stack, TRUE);
    gtk_widget_set_vexpand(view_stack, TRUE);
    gtk_widget_set_hexpand(study_widget, FALSE);
    gtk_widget_set_size_request(study_widget, 240, -1);
    gtk_paned_set_start_child(GTK_PANED(paned), view_stack);
    gtk_paned_set_end_child(GTK_PANED(paned), study_widget);
    gtk_paned_set_resize_start_child(GTK_PANED(paned), TRUE);
    gtk_paned_set_resize_end_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_shrink_start_child(GTK_PANED(paned), FALSE);
    gtk_paned_set_shrink_end_child(GTK_PANED(paned), FALSE);
    settings = gsword_window_get_settings(window);
    if (settings != NULL) {
        study_width = g_settings_get_int(settings, "study-width");
        if (study_width < 240 || study_width > 800)
            study_width = 320;
    }
    page->study_width = study_width;
    page->study_width_ready = FALSE;
    g_signal_connect_object(paned, "notify::position",
                            G_CALLBACK(on_study_position_changed), page, 0);
    g_signal_connect_object(paned, "notify::width",
                            G_CALLBACK(on_paned_width_changed), page, 0);
    g_signal_connect_object(study_widget, "notify::visible",
                            G_CALLBACK(on_study_visible_changed), page, 0);

    page->empty_bar = empty_bar;
    gsword_ui_set_margins(empty_bar, 8, 8, 12, 12);
    gtk_widget_add_css_class(empty_label, "dim-label");
    gtk_widget_set_hexpand(empty_label, TRUE);
    gtk_label_set_xalign(GTK_LABEL(empty_label), 0.0f);
    gtk_widget_add_css_class(empty_manage, "suggested-action");
    g_signal_connect(empty_manage, "clicked",
                     G_CALLBACK(on_empty_manage_modules), page);
    gtk_box_append(GTK_BOX(empty_bar), empty_label);
    gtk_box_append(GTK_BOX(empty_bar), empty_manage);
    gtk_widget_set_visible(empty_bar, FALSE);

    gtk_box_append(GTK_BOX(reader_box),
                   gsword_reader_toolbar_widget(page->toolbar));
    gtk_box_append(GTK_BOX(reader_box), find_bar);
    gtk_box_append(GTK_BOX(reader_box), empty_bar);
    gtk_box_append(GTK_BOX(reader_box), paned);

    gsword_study_panel_bind_toggle(
        page->study_panel,
        gsword_reader_toolbar_get_study_toggle(page->toolbar));

    {
        GtkEventController *keys = gtk_event_controller_key_new();

        g_signal_connect(keys, "key-pressed",
                         G_CALLBACK(on_reader_key_pressed), page);
        gtk_widget_add_controller(reader_box, keys);
    }
    return page;
}
