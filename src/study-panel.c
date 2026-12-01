/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * study-panel.c: commentary, Strong's, cross-reference and lexicon panel
 */

#include "study-panel-private.h"
#include "gsword-commentary.h"
#include "gsword-content-view.h"
#include "gsword-html-sanitizer.h"
#include "gsword-reference-parser.h"
#include "gsword-strong.h"
#include "window-private.h"

#include <glib/gi18n.h>
#include <string.h>

static void update_study(GswordStudyPanel *panel);
static void on_original_interlinear_toggled(GtkToggleButton *button,
                                             gpointer user_data);
static void on_original_copy(GtkButton *button, gpointer user_data);
static void on_study_page_changed(GtkNotebook *notebook, GtkWidget *page,
                                  guint page_num, gpointer user_data);
static void on_content_link_activated(GswordContentView *view,
                                      const gchar *uri,
                                      gpointer user_data);

static gchar *
find_module_by_type(GswordWindow *self, GswModuleType type)
{
    GswManager *manager = gsword_window_get_manager(self);
    GPtrArray *infos;
    gchar *result = NULL;
    guint i;

    if (manager == NULL)
        return NULL;
    infos = gsw_manager_get_module_infos(manager);
    for (i = 0; i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);

        if (gsw_module_info_get_module_type(info) == type) {
            result = g_strdup(gsw_module_info_get_name(info));
            break;
        }
    }
    g_ptr_array_unref(infos);
    return result;
}

GswordStrongLanguage
gsword_study_panel_module_info_strong_language(GswModuleInfo *info)
{
    GswordStrongLanguage language = GSWORD_STRONG_LANGUAGE_UNKNOWN;
    gchar **features;
    const gchar *description;
    const gchar *name;
    gchar *lower;

    if (info == NULL)
        return language;
    features = gsw_module_info_get_values(info, "Feature");
    if (features != NULL) {
        for (guint i = 0; features[i] != NULL; i++) {
            lower = g_ascii_strdown(features[i], -1);
            if (strstr(lower, "greek") != NULL)
                language |= GSWORD_STRONG_LANGUAGE_GREEK;
            if (strstr(lower, "hebrew") != NULL)
                language |= GSWORD_STRONG_LANGUAGE_HEBREW;
            g_free(lower);
        }
        g_strfreev(features);
    }
    if (language != GSWORD_STRONG_LANGUAGE_UNKNOWN)
        return language;

    description = gsw_module_info_get_description(info);
    name = gsw_module_info_get_name(info);
    lower = g_ascii_strdown(description != NULL ? description : "", -1);
    if (strstr(lower, "greek") != NULL || strstr(lower, "希腊") != NULL)
        language |= GSWORD_STRONG_LANGUAGE_GREEK;
    if (strstr(lower, "hebrew") != NULL || strstr(lower, "希伯来") != NULL)
        language |= GSWORD_STRONG_LANGUAGE_HEBREW;
    g_free(lower);
    if (language != GSWORD_STRONG_LANGUAGE_UNKNOWN)
        return language;

    lower = g_ascii_strdown(name != NULL ? name : "", -1);
    if (strstr(lower, "greek") != NULL)
        language |= GSWORD_STRONG_LANGUAGE_GREEK;
    if (strstr(lower, "hebrew") != NULL)
        language |= GSWORD_STRONG_LANGUAGE_HEBREW;
    g_free(lower);
    return language;
}

static gboolean
module_exact_language(GswModuleInfo *info, GswordStrongLanguage language)
{
    GswordStrongLanguage module_language;

    if (language == GSWORD_STRONG_LANGUAGE_UNKNOWN)
        return FALSE;
    module_language = gsword_study_panel_module_info_strong_language(info);
    return module_language != GSWORD_STRONG_LANGUAGE_UNKNOWN &&
           (module_language & language) != 0;
}

static gboolean
module_supports_strong_language(GswModuleInfo *info,
                                GswordStrongLanguage language)
{
    GswordStrongLanguage module_language;

    if (language == GSWORD_STRONG_LANGUAGE_UNKNOWN)
        return TRUE;
    module_language = gsword_study_panel_module_info_strong_language(info);
    if (module_language == GSWORD_STRONG_LANGUAGE_UNKNOWN)
        return TRUE;
    return (module_language & language) != 0;
}

gboolean
gsword_study_panel_module_matches_language(GswModule *module,
                                           GswordStrongLanguage language)
{
    if (module == NULL)
        return FALSE;
    return module_exact_language(gsw_module_get_info(module), language);
}

gchar *
gsword_study_panel_find_lexicon_for_language(GswordStudyPanel *panel,
                          GswordStrongLanguage language)
{
    GswManager *manager = gsword_window_get_manager(panel->window);
    GSettings *settings = gsword_window_get_settings(panel->window);
    GPtrArray *infos;
    gchar *preferred = NULL;
    gchar *result = NULL;
    gchar *fallback = NULL;

    if (manager == NULL)
        return NULL;

    infos = gsw_manager_get_module_infos(manager);
    if (language == GSWORD_STRONG_LANGUAGE_GREEK && settings != NULL)
        preferred = g_settings_get_string(settings, "study-lexicon-greek");
    else if (language == GSWORD_STRONG_LANGUAGE_HEBREW && settings != NULL)
        preferred = g_settings_get_string(settings, "study-lexicon-hebrew");

    for (guint i = 0; i < infos->len && result == NULL; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);
        const gchar *name = gsw_module_info_get_name(info);

        if (gsw_module_info_get_module_type(info) != GSW_MODULE_TYPE_LEXDICTS)
            continue;
        if (g_strcmp0(name, panel->lexicon_name) == 0 &&
            module_exact_language(info, language)) {
            result = g_strdup(name);
            break;
        }
    }
    for (guint i = 0; i < infos->len && result == NULL; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);
        const gchar *name = gsw_module_info_get_name(info);

        if (gsw_module_info_get_module_type(info) != GSW_MODULE_TYPE_LEXDICTS)
            continue;
        if (preferred != NULL && *preferred != '\0' &&
            g_strcmp0(name, preferred) == 0 &&
            module_exact_language(info, language)) {
            result = g_strdup(name);
            break;
        }
    }
    for (guint i = 0; i < infos->len && result == NULL; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);
        const gchar *name = gsw_module_info_get_name(info);

        if (gsw_module_info_get_module_type(info) != GSW_MODULE_TYPE_LEXDICTS)
            continue;
        if (module_exact_language(info, language)) {
            result = g_strdup(name);
            break;
        }
    }
    if (result == NULL && language == GSWORD_STRONG_LANGUAGE_UNKNOWN &&
        panel->lexicon_name != NULL) {
        result = g_strdup(panel->lexicon_name);
    }
    if (result == NULL) {
        for (guint i = 0; i < infos->len; i++) {
            GswModuleInfo *info = g_ptr_array_index(infos, i);
            const gchar *name = gsw_module_info_get_name(info);

            if (gsw_module_info_get_module_type(info) !=
                    GSW_MODULE_TYPE_LEXDICTS)
                continue;
            if (module_supports_strong_language(info, language)) {
                if (fallback == NULL)
                    fallback = g_strdup(name);
            }
        }
        result = fallback;
        fallback = NULL;
    }
    if (result == NULL)
        result = g_strdup(panel->lexicon_name);

    g_free(fallback);
    g_free(preferred);
    g_ptr_array_unref(infos);
    return result;
}


static void
on_original_copy(GtkButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    gchar *text = gsword_content_view_dup_text(panel->original_view);

    (void)button;
    if (text == NULL || *text == '\0') {
        g_free(text);
        return;
    }
    gdk_clipboard_set_text(gdk_display_get_clipboard(gdk_display_get_default()),
                           text);
    g_free(text);
    gsword_window_toast(panel->window, _("Original text copied"));
}

static void
on_original_interlinear_toggled(GtkToggleButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    GSettings *settings = gsword_window_get_settings(panel->window);

    panel->original_interlinear_active =
        gtk_toggle_button_get_active(button);
    if (settings != NULL)
        g_settings_set_boolean(settings, "study-original-interlinear",
                               panel->original_interlinear_active);
    gsword_study_panel_update_original(panel);
}

static void
on_original_selected(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    guint selected = gtk_drop_down_get_selected(panel->original_selector);
    const gchar *name;

    (void)object;
    (void)pspec;
    if (panel->original_names == NULL ||
        selected == GTK_INVALID_LIST_POSITION)
        return;
    name = gtk_string_list_get_string(panel->original_names, selected);
    if (name == NULL || g_strcmp0(name, panel->original_name) == 0)
        return;
    gsword_study_panel_apply_original_module(panel, name, TRUE);
    gsword_study_panel_update_original(panel);
}


GswordStrongKeyStyle
gsword_study_panel_detect_module_key_style(GswModule *module)
{
    GError *error = NULL;
    gchar *saved;
    const gchar *first;
    GswordStrongKeyStyle style = GSWORD_STRONG_KEY_STYLE_UNKNOWN;

    if (module == NULL)
        return style;
    saved = g_strdup(gsw_module_get_key_text(module));
    if (gsw_module_set_position(module, GSW_POSITION_TOP, &error)) {
        first = gsw_module_get_key_text(module);
        if (first == NULL || *first == '\0') {
            if (gsw_module_next(module, 1, &error))
                first = gsw_module_get_key_text(module);
        }
        if (first != NULL && g_ascii_isdigit(first[0])) {
            gboolean digits = TRUE;

            for (const gchar *p = first; *p != '\0'; p++) {
                if (!g_ascii_isdigit(*p)) {
                    digits = FALSE;
                    break;
                }
            }
            if (digits)
                style = GSWORD_STRONG_KEY_STYLE_NUMERIC;
        } else if (first != NULL &&
                   (first[0] == 'G' || first[0] == 'g' ||
                    first[0] == 'H' || first[0] == 'h')) {
            style = GSWORD_STRONG_KEY_STYLE_PREFIXED;
        }
    }
    g_clear_error(&error);
    if (saved != NULL && *saved != '\0')
        gsw_module_set_key_text(module, saved, NULL);
    g_free(saved);
    return style;
}


static void
lexicon_history_entry_free(gpointer data)
{
    LexiconHistoryEntry *entry = data;

    if (entry == NULL)
        return;
    g_free(entry->module);
    g_free(entry->key);
    g_free(entry);
}


void
gsword_study_panel_ensure_modules(GswordStudyPanel *panel)
{
    GswManager *manager = gsword_window_get_manager(panel->window);

    if (panel->commentary_name == NULL)
        panel->commentary_name = find_module_by_type(
            panel->window, GSW_MODULE_TYPE_COMMENTARIES);
    if (panel->lexicon_name == NULL)
        panel->lexicon_name = find_module_by_type(
            panel->window, GSW_MODULE_TYPE_LEXDICTS);
    if (panel->commentary_module == NULL && panel->commentary_name != NULL) {
        panel->commentary_module = gsw_manager_create_module(
            manager, panel->commentary_name);
        gsword_study_panel_configure_module(panel->commentary_module);
    }
    if (panel->lexicon_module == NULL && panel->lexicon_name != NULL) {
        panel->lexicon_module = gsw_manager_create_module(
            manager, panel->lexicon_name);
        gsword_study_panel_configure_module(panel->lexicon_module);
    }
}

void
gsword_study_panel_configure_module(GswModule *module)
{
    static const gchar *const names[] = {
        "Cross-references",
        "Footnotes",
        "Headings",
        "Images",
        "Morphological Tags",
        "Red Letter Words",
        "Strong's Numbers",
        "Words of Christ in Red",
        NULL
    };

    if (module == NULL)
        return;

    for (guint i = 0; names[i] != NULL; i++) {
        if (gsw_module_get_option(module, names[i]) != NULL)
            gsw_module_set_option(module, names[i], "On");
    }
}

void
gsword_study_panel_register_resources(GswordStudyPanel *panel)
{
    GswManager *manager;

    if (panel == NULL)
        return;
    manager = gsword_window_get_manager(panel->window);
    if (manager == NULL)
        return;

    if (panel->commentary_view != NULL)
        gsword_content_view_set_manager(panel->commentary_view, manager);
    if (panel->lexicon_view != NULL)
        gsword_content_view_set_manager(panel->lexicon_view, manager);
    if (panel->original_view != NULL)
        gsword_content_view_set_manager(panel->original_view, manager);
}

static void
on_content_link_activated(GswordContentView *view, const gchar *uri,
                          gpointer user_data)
{
    GswordStudyPanel *panel = user_data;

    (void)view;
    gsword_window_handle_link(panel->window, uri, GSWORD_LINK_SOURCE_STUDY);
}

GswordContentView *
gsword_study_panel_ensure_view(GswordStudyPanel *panel, StudyViewKind kind)
{
    GswordContentView **slot;
    GtkWidget **host;
    GswordContentView *view;
    GtkWidget *widget;
    GswManager *manager;

    switch (kind) {
    case STUDY_VIEW_COMMENTARY:
        slot = &panel->commentary_view;
        host = &panel->commentary_host;
        break;
    case STUDY_VIEW_LEXICON:
        slot = &panel->lexicon_view;
        host = &panel->lexicon_host;
        break;
    case STUDY_VIEW_ORIGINAL:
        slot = &panel->original_view;
        host = &panel->original_host;
        break;
    default:
        return NULL;
    }
    if (*slot != NULL)
        return *slot;
    if (*host == NULL)
        return NULL;

    view = gsword_content_view_new();
    *slot = view;
    g_signal_connect(view, "link-activated",
                     G_CALLBACK(on_content_link_activated), panel);
    if (kind == STUDY_VIEW_COMMENTARY)
        g_signal_connect(view, "load-changed",
                         G_CALLBACK(on_commentary_load_changed), panel);
    manager = gsword_window_get_manager(panel->window);
    if (manager != NULL)
        gsword_content_view_set_manager(view, manager);
    widget = gsword_content_view_get_widget(view);
    gtk_widget_set_vexpand(widget, TRUE);
    gtk_widget_set_hexpand(widget, TRUE);
    gtk_box_append(GTK_BOX(*host), widget);
    return view;
}


static void
update_study(GswordStudyPanel *panel)
{
    GswordWindow *self = panel->window;
    GswModule *module = gsword_window_get_module(self);
    const gchar *key_text;
    const gchar *commentary_key;

    gsword_study_panel_ensure_modules(panel);
    if (!gtk_widget_get_visible(panel->root)) {
        panel->study_dirty = TRUE;
        return;
    }
    if (module == NULL) {
        panel->study_dirty = FALSE;
        return;
    }
    key_text = gsw_module_get_key_text(module);
    commentary_key = key_text;
    if (!panel->commentary_follow && panel->pinned_commentary_key != NULL &&
        *panel->pinned_commentary_key != '\0')
        commentary_key = panel->pinned_commentary_key;

    gsword_study_panel_update_commentary(panel, commentary_key);

    gsword_study_panel_update_strongs(panel, module);
    gsword_study_panel_update_original(panel);
    panel->study_dirty = FALSE;
}

void
gsword_study_panel_refresh(GswordStudyPanel *panel)
{
    if (panel != NULL)
        update_study(panel);
}

GswModule *
gsword_study_panel_get_commentary_module(GswordStudyPanel *panel)
{
    if (panel == NULL)
        return NULL;
    gsword_study_panel_ensure_modules(panel);
    return panel->commentary_module;
}

void
gsword_study_panel_show_commentary(GswordStudyPanel *panel)
{
    if (panel == NULL || panel->notebook == NULL)
        return;
    gsword_study_panel_ensure_view(panel, STUDY_VIEW_COMMENTARY);
    if (panel->study_dirty || panel->commentary_dirty)
        update_study(panel);
    gtk_notebook_set_current_page(panel->notebook, 0);
}

void
gsword_study_panel_show_lexicon(GswordStudyPanel *panel)
{
    if (panel == NULL || panel->notebook == NULL)
        return;
    if (panel->study_dirty)
        update_study(panel);
    gsword_study_panel_ensure_view(panel, STUDY_VIEW_LEXICON);
    gtk_notebook_set_current_page(panel->notebook, 2);
}

void
gsword_study_panel_show_original(GswordStudyPanel *panel)
{
    if (panel == NULL || panel->notebook == NULL)
        return;
    if (panel->study_dirty)
        update_study(panel);
    gsword_study_panel_ensure_view(panel, STUDY_VIEW_ORIGINAL);
    gsword_study_panel_update_original(panel);
    gtk_notebook_set_current_page(panel->notebook, 3);
}

void
gsword_study_panel_set_commentary_module(GswordStudyPanel *panel,
                                         const gchar *name)
{
    GswManager *manager;

    if (panel == NULL)
        return;
    manager = gsword_window_get_manager(panel->window);
    g_free(panel->commentary_name);
    panel->commentary_name = g_strdup(name);
    g_clear_object(&panel->commentary_module);
    if (manager != NULL) {
        panel->commentary_module = gsw_manager_create_module(manager, name);
        gsword_study_panel_configure_module(panel->commentary_module);
        gsword_study_panel_register_resources(panel);
    }
}

void
gsword_study_panel_set_lexicon_module(GswordStudyPanel *panel,
                                      const gchar *name)
{
    apply_lexicon_module(panel, name, TRUE, TRUE);
}

void
gsword_study_panel_show_strong(GswordStudyPanel *panel, const gchar *tag)
{
    GswordStrongTag parsed;
    gchar *module_name = NULL;

    if (panel == NULL || tag == NULL)
        return;
    gsword_study_panel_ensure_modules(panel);
    if (gsword_strong_tag_parse(tag, &parsed)) {
        module_name = gsword_study_panel_find_lexicon_for_language(panel, parsed.language);
        if (module_name != NULL)
            apply_lexicon_module(panel, module_name, TRUE, TRUE);
        gtk_editable_set_text(GTK_EDITABLE(panel->lexicon_entry),
                              parsed.canonical);
        gsword_strong_tag_clear(&parsed);
    } else {
        gtk_editable_set_text(GTK_EDITABLE(panel->lexicon_entry), tag);
    }
    lexicon_lookup(panel);
    gsword_study_panel_show_lexicon(panel);
    g_free(module_name);
}

void
gsword_study_panel_lookup_lexicon(GswordStudyPanel *panel,
                                  const gchar *module,
                                  const gchar *key)
{
    if (panel == NULL || key == NULL)
        return;
    gsword_study_panel_ensure_modules(panel);
    if (module != NULL && *module != '\0')
        apply_lexicon_module(panel, module, TRUE, TRUE);
    gtk_editable_set_text(GTK_EDITABLE(panel->lexicon_entry), key);
    lexicon_lookup(panel);
    gsword_study_panel_show_lexicon(panel);
}

static void
on_study_toggled(GtkToggleButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    GSettings *settings = gsword_window_get_settings(panel->window);
    gboolean active = gtk_toggle_button_get_active(button);

    gtk_widget_set_visible(panel->root, active);
    if (active && panel->notebook != NULL)
        on_study_page_changed(panel->notebook, NULL,
                              (guint)gtk_notebook_get_current_page(
                                  panel->notebook), panel);
    if (settings != NULL)
        g_settings_set_boolean(settings, "study-visible", active);
}

static void
on_study_follow_toggled(GtkCheckButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    GSettings *settings = gsword_window_get_settings(panel->window);
    GswModule *module = gsword_window_get_module(panel->window);
    gboolean follow = gtk_check_button_get_active(button);

    panel->commentary_follow = follow;
    g_clear_pointer(&panel->pinned_commentary_key, g_free);
    if (!follow) {
        if (panel->commentary_module != NULL)
            panel->pinned_commentary_key = g_strdup(
                gsw_module_get_key_text(panel->commentary_module));
        else if (module != NULL)
            panel->pinned_commentary_key = g_strdup(
                gsw_module_get_key_text(module));
    }
    if (settings != NULL) {
        g_settings_set_boolean(settings, "study-follow", follow);
        g_settings_set_string(settings, "study-pinned-key",
                              panel->pinned_commentary_key != NULL
                              ? panel->pinned_commentary_key : "");
    }
    update_study(panel);
}

void
gsword_study_panel_bind_toggle(GswordStudyPanel *panel, GtkToggleButton *toggle)
{
    if (panel == NULL || toggle == NULL)
        return;
    panel->toggle = toggle;
    g_signal_connect(toggle, "toggled", G_CALLBACK(on_study_toggled), panel);
}

void
gsword_study_panel_set_visible(GswordStudyPanel *panel, gboolean visible)
{
    if (panel == NULL)
        return;
    if (panel->toggle != NULL)
        gtk_toggle_button_set_active(panel->toggle, visible);
    gtk_widget_set_visible(panel->root, visible);
    if (visible && panel->notebook != NULL)
        on_study_page_changed(panel->notebook, NULL,
                              (guint)gtk_notebook_get_current_page(
                                  panel->notebook), panel);
}

void
gsword_study_panel_set_follow(GswordStudyPanel *panel, gboolean follow)
{
    if (panel != NULL && panel->follow_toggle != NULL)
        gtk_check_button_set_active(panel->follow_toggle, follow);
}

void
gsword_study_panel_show_commentary_for(GswordStudyPanel *panel,
                                       const gchar *module,
                                       const gchar *reference)
{
    GSettings *settings;

    if (panel == NULL || reference == NULL || *reference == '\0')
        return;
    gsword_study_panel_ensure_modules(panel);
    if (module != NULL && *module != '\0' &&
        g_strcmp0(module, panel->commentary_name) != 0) {
        gsword_study_panel_set_commentary_module(panel, module);
    }
    panel->commentary_follow = FALSE;
    g_free(panel->pinned_commentary_key);
    panel->pinned_commentary_key = g_strdup(reference);
    if (panel->follow_toggle != NULL) {
        g_signal_handlers_block_by_func(panel->follow_toggle,
                                        on_study_follow_toggled, panel);
        gtk_check_button_set_active(panel->follow_toggle, FALSE);
        g_signal_handlers_unblock_by_func(panel->follow_toggle,
                                          on_study_follow_toggled, panel);
    }
    settings = gsword_window_get_settings(panel->window);
    if (settings != NULL) {
        g_settings_set_boolean(settings, "study-follow", FALSE);
        g_settings_set_string(settings, "study-pinned-key", reference);
        if (module != NULL && *module != '\0')
            g_settings_set_string(settings, "study-module", module);
    }
    update_study(panel);
    gsword_study_panel_show_commentary(panel);
}

void
gsword_study_panel_show_crossrefs_for(GswordStudyPanel *panel,
                                      const gchar *reference)
{
    if (panel == NULL || reference == NULL || *reference == '\0')
        return;
    gsword_window_open_reference(panel->window, reference);
}

static void
on_lexicon_lookup(GtkButton *button, gpointer user_data)
{
    (void)button;
    lexicon_lookup(user_data);
}

static void
on_lexicon_selected(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    guint selected = gtk_drop_down_get_selected(panel->lexicon_selector);
    const gchar *name;

    (void)object;
    (void)pspec;
    if (panel->lexicon_names == NULL ||
        selected == GTK_INVALID_LIST_POSITION)
        return;
    name = gtk_string_list_get_string(panel->lexicon_names, selected);
    if (name == NULL || g_strcmp0(name, panel->lexicon_name) == 0)
        return;
    apply_lexicon_module(panel, name, TRUE, FALSE);
    update_lexicon_context(panel, NULL);
    if (panel->lexicon_view != NULL)
        gsword_content_view_set_text(panel->lexicon_view, "");
}

void
gsword_study_panel_refresh_lexicons(GswordStudyPanel *panel)
{
    GswManager *manager;
    GPtrArray *infos;
    GtkStringList *names;
    guint selected = 0;
    gboolean found = FALSE;
    guint count = 0;
    guint i;

    if (panel == NULL || panel->lexicon_selector == NULL)
        return;
    manager = gsword_window_get_manager(panel->window);
    if (manager == NULL)
        return;
    gsword_study_panel_register_resources(panel);
    infos = gsw_manager_get_module_infos(manager);
    names = gtk_string_list_new(NULL);
    for (i = 0; i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);

        if (gsw_module_info_get_module_type(info) !=
                GSW_MODULE_TYPE_LEXDICTS ||
            gsword_window_module_info_is_devotional(info) ||
            gsword_window_module_info_is_map(info))
            continue;
        gtk_string_list_append(names, gsw_module_info_get_name(info));
        if (panel->lexicon_name != NULL &&
            g_strcmp0(panel->lexicon_name,
                      gsw_module_info_get_name(info)) == 0) {
            selected = count;
            found = TRUE;
        }
        count++;
    }
    g_ptr_array_unref(infos);
    g_clear_object(&panel->lexicon_names);
    panel->lexicon_names = names;
    gtk_drop_down_set_model(panel->lexicon_selector, G_LIST_MODEL(names));
    if (count > 0) {
        if (!found)
            selected = 0;
        gtk_drop_down_set_selected(panel->lexicon_selector, selected);
    }
}


static void
study_panel_free(gpointer data)
{
    GswordStudyPanel *panel = data;

    g_clear_object(&panel->commentary_module);
    g_clear_object(&panel->lexicon_module);
    g_clear_object(&panel->original_module);
    g_clear_object(&panel->lexicon_names);
    g_clear_object(&panel->original_names);
    g_clear_object(&panel->commentary_view);
    g_clear_object(&panel->lexicon_view);
    g_clear_object(&panel->original_view);
    g_free(panel->commentary_name);
    g_free(panel->lexicon_name);
    g_free(panel->original_name);
    g_free(panel->original_language);
    g_free(panel->pinned_commentary_key);
    g_free(panel->pending_commentary_target);
    g_clear_pointer(&panel->lexicon_history, g_ptr_array_unref);
    g_free(panel);
}

GtkWidget *
gsword_study_panel_widget(GswordStudyPanel *panel)
{
    g_return_val_if_fail(panel != NULL, NULL);
    return panel->root;
}

void
gsword_study_panel_load_settings(GswordStudyPanel *panel)
{
    GSettings *settings;
    gchar *study_module;
    gchar *study_lexicon;
    gchar *study_original;
    gchar *pinned_key;
    gboolean follow;
    gboolean visible;
    gboolean commentary_changed = FALSE;

    if (panel == NULL)
        return;
    settings = gsword_window_get_settings(panel->window);
    if (settings == NULL)
        return;
    study_module = g_settings_get_string(settings, "study-module");
    if (study_module != NULL && *study_module != '\0' &&
        g_strcmp0(study_module, panel->commentary_name) != 0) {
        g_free(panel->commentary_name);
        panel->commentary_name = g_strdup(study_module);
        g_clear_object(&panel->commentary_module);
        commentary_changed = TRUE;
    }
    study_lexicon = g_settings_get_string(settings, "study-lexicon");
    if (study_lexicon != NULL && *study_lexicon != '\0' &&
        g_strcmp0(study_lexicon, panel->lexicon_name) != 0) {
        g_free(panel->lexicon_name);
        panel->lexicon_name = g_strdup(study_lexicon);
        g_clear_object(&panel->lexicon_module);
        panel->lexicon_key_style = GSWORD_STRONG_KEY_STYLE_UNKNOWN;
    }
    panel->original_interlinear_active = g_settings_get_boolean(
        settings, "study-original-interlinear");
    if (panel->original_interlinear != NULL)
        gtk_toggle_button_set_active(panel->original_interlinear,
                                     panel->original_interlinear_active);
    study_original = g_settings_get_string(settings, "study-original-module");
    if (study_original != NULL && *study_original != '\0' &&
        g_strcmp0(study_original, panel->original_name) != 0) {
        g_free(panel->original_name);
        panel->original_name = g_strdup(study_original);
        g_clear_object(&panel->original_module);
        g_clear_pointer(&panel->original_language, g_free);
    }
    load_lexicon_history(panel, settings);
    if (panel->notebook != NULL) {
        gint tab = g_settings_get_int(settings, "study-active-tab");

        if (!g_settings_get_boolean(settings, "study-tabs-merged")) {
            /* Five tabs -> three tabs. */
            switch (tab) {
            case 1:
            case 3:
                tab = 1;
                break;
            case 2:
                tab = 0;
                break;
            case 4:
                tab = 2;
                break;
            default:
                tab = 0;
                break;
            }
            g_settings_set_int(settings, "study-active-tab", tab);
            g_settings_set_boolean(settings, "study-tabs-merged", TRUE);
            g_settings_set_boolean(settings, "study-tabs-three", TRUE);
        } else if (!g_settings_get_boolean(settings, "study-tabs-three")) {
            /* Four tabs without the removed cross-reference tab. */
            switch (tab) {
            case 1:
                tab = 0;
                break;
            case 2:
                tab = 1;
                break;
            case 3:
                tab = 2;
                break;
            default:
                tab = 0;
                break;
            }
            g_settings_set_int(settings, "study-active-tab", tab);
            g_settings_set_boolean(settings, "study-tabs-three", TRUE);
        }
        if (tab > 2)
            tab = 2;
        if (tab >= 0)
            gtk_notebook_set_current_page(panel->notebook, tab);
    }
    follow = g_settings_get_boolean(settings, "study-follow");
    visible = g_settings_get_boolean(settings, "study-visible");
    pinned_key = g_settings_get_string(settings, "study-pinned-key");
    panel->commentary_follow = follow;
    if (panel->follow_toggle != NULL)
        gtk_check_button_set_active(panel->follow_toggle, follow);
    if (panel->toggle != NULL)
        gtk_toggle_button_set_active(panel->toggle, visible);
    if (!follow && pinned_key != NULL && *pinned_key != '\0') {
        g_free(panel->pinned_commentary_key);
        panel->pinned_commentary_key = g_strdup(pinned_key);
        g_settings_set_string(settings, "study-pinned-key", pinned_key);
    }
    g_free(study_module);
    g_free(study_lexicon);
    g_free(study_original);
    g_free(pinned_key);
    if (commentary_changed)
        gsword_window_refresh_reader(panel->window);
}

static void
on_manage_modules_clicked(GtkButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;

    (void)button;
    gsword_window_show_page(panel->window, "library");
}

static void
on_study_page_changed(GtkNotebook *notebook, GtkWidget *page,
                      guint page_num, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    GSettings *settings = gsword_window_get_settings(panel->window);

    (void)notebook;
    (void)page;
    if (settings != NULL)
        g_settings_set_int(settings, "study-active-tab", (gint)page_num);
    if (!gtk_widget_get_visible(panel->root))
        return;
    if (panel->study_dirty)
        update_study(panel);
    switch (page_num) {
    case 0:
        gsword_study_panel_ensure_view(panel, STUDY_VIEW_COMMENTARY);
        if (panel->commentary_dirty)
            update_study(panel);
        break;
    case 1:
        gsword_study_panel_ensure_view(panel, STUDY_VIEW_LEXICON);
        break;
    case 2:
        gsword_study_panel_ensure_view(panel, STUDY_VIEW_ORIGINAL);
        gsword_study_panel_update_original(panel);
        break;
    default:
        break;
    }
}

static GtkWidget *
create_study_tab(GswordStudyPanel *panel, const gchar *icon,
                 const gchar *label, guint index)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    GtkWidget *image = gtk_image_new_from_icon_name(icon);
    GtkWidget *text = gtk_label_new(label);

    gtk_image_set_pixel_size(GTK_IMAGE(image), 16);
    gtk_box_append(GTK_BOX(box), image);
    gtk_box_append(GTK_BOX(box), text);
    gtk_widget_set_tooltip_text(box, label);
    gtk_accessible_update_property(GTK_ACCESSIBLE(box),
                                   GTK_ACCESSIBLE_PROPERTY_LABEL, label, -1);
    if (index < G_N_ELEMENTS(panel->tab_labels))
        panel->tab_labels[index] = text;
    return box;
}

static void
apply_compact_tabs(GswordStudyPanel *panel, gint width)
{
    gboolean compact = width > 0 && width < 420;

    if (compact == panel->compact_tabs)
        return;
    panel->compact_tabs = compact;
    for (guint i = 0; i < G_N_ELEMENTS(panel->tab_labels); i++) {
        if (panel->tab_labels[i] != NULL)
            gtk_widget_set_visible(panel->tab_labels[i], !compact);
    }
}

static void
on_notebook_width_changed(GObject *object, GParamSpec *pspec,
                          gpointer user_data)
{
    GswordStudyPanel *panel = user_data;

    (void)pspec;
    apply_compact_tabs(panel, gtk_widget_get_width(GTK_WIDGET(object)));
}

static gboolean
compact_tabs_tick(GtkWidget *widget, GdkFrameClock *clock, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;

    (void)clock;
    if (gtk_widget_get_width(widget) <= 0)
        return G_SOURCE_CONTINUE;
    apply_compact_tabs(panel, gtk_widget_get_width(widget));
    return G_SOURCE_REMOVE;
}

static GtkWidget *
build_commentary_page(GswordStudyPanel *panel)
{
    GtkWidget *commentary = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    GtkWidget *commentary_header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *study_follow = gtk_check_button_new_with_label(_("Follow"));
    GtkWidget *commentary_action = gtk_button_new_with_label(
        _("Manage modules"));
    GtkWidget *commentary_host = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    gtk_widget_set_vexpand(commentary_host, TRUE);
    panel->commentary_host = commentary_host;
    panel->commentary_context = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(panel->commentary_context, 0.0f);
    gtk_label_set_ellipsize(panel->commentary_context, PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(GTK_WIDGET(panel->commentary_context),
                             "dim-label");
    gtk_widget_set_margin_start(GTK_WIDGET(panel->commentary_context), 6);
    gtk_widget_set_margin_end(GTK_WIDGET(panel->commentary_context), 6);
    gtk_widget_set_hexpand(GTK_WIDGET(panel->commentary_context), TRUE);
    panel->follow_toggle = GTK_CHECK_BUTTON(study_follow);
    gtk_check_button_set_active(panel->follow_toggle, TRUE);
    g_signal_connect(study_follow, "toggled",
                     G_CALLBACK(on_study_follow_toggled), panel);
    gtk_box_append(GTK_BOX(commentary_header),
                   GTK_WIDGET(panel->commentary_context));
    gtk_box_append(GTK_BOX(commentary_header), study_follow);
    panel->commentary_action = commentary_action;
    gtk_widget_add_css_class(commentary_action, "suggested-action");
    gtk_widget_set_halign(commentary_action, GTK_ALIGN_START);
    gtk_widget_set_margin_start(commentary_action, 6);
    gtk_widget_set_margin_end(commentary_action, 6);
    gtk_widget_set_visible(commentary_action, FALSE);
    g_signal_connect(commentary_action, "clicked",
                     G_CALLBACK(on_manage_modules_clicked), panel);
    gtk_box_append(GTK_BOX(commentary), commentary_header);
    gtk_box_append(GTK_BOX(commentary), commentary_action);
    gtk_box_append(GTK_BOX(commentary), commentary_host);
    return commentary;
}

static GtkWidget *
build_lexicon_page(GswordStudyPanel *panel)
{
    GtkWidget *lexicon_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *lexicon_controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *lexicon_actions = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *lexicon_history_button;
    GtkWidget *lexicon_history_list;
    GtkWidget *lexicon_history_scroll;
    GtkWidget *lexicon_history_popover;
    GtkWidget *lexicon_module_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *lexicon_button = gtk_button_new_with_label(_("Lookup"));
    GtkWidget *lexicon_back;
    GtkWidget *lexicon_forward;
    GtkWidget *lexicon_find;
    GtkWidget *lexicon_copy;
    GtkWidget *lexicon_original;
    GtkWidget *lexicon;
    GtkWidget *strongs_list_scroll = gtk_scrolled_window_new();
    GtkWidget *strongs_expander = gtk_expander_new(
        _("Strong's numbers in this verse"));

    panel->strongs_list = GTK_LIST_BOX(gtk_list_box_new());
    g_signal_connect(panel->strongs_list, "row-selected",
                     G_CALLBACK(on_strongs_selected), panel);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(strongs_list_scroll),
                                  GTK_WIDGET(panel->strongs_list));
    gtk_widget_set_size_request(strongs_list_scroll, -1, 110);
    gtk_expander_set_expanded(GTK_EXPANDER(strongs_expander), FALSE);
    gtk_expander_set_child(GTK_EXPANDER(strongs_expander),
                           strongs_list_scroll);

    lexicon = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(lexicon, TRUE);
    panel->lexicon_host = lexicon;
    panel->lexicon_selector = GTK_DROP_DOWN(gtk_drop_down_new(NULL, NULL));
    gtk_widget_set_hexpand(GTK_WIDGET(panel->lexicon_selector), TRUE);
    g_signal_connect(panel->lexicon_selector, "notify::selected",
                     G_CALLBACK(on_lexicon_selected), panel);
    gtk_box_append(GTK_BOX(lexicon_module_row), gtk_label_new(_("Lexicon")));
    gtk_box_append(GTK_BOX(lexicon_module_row),
                   GTK_WIDGET(panel->lexicon_selector));
    gtk_box_append(GTK_BOX(lexicon_box), lexicon_module_row);
    panel->lexicon_context = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(panel->lexicon_context, 0.0f);
    gtk_label_set_ellipsize(panel->lexicon_context, PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(GTK_WIDGET(panel->lexicon_context),
                             "dim-label");
    gtk_widget_set_margin_start(GTK_WIDGET(panel->lexicon_context), 6);
    gtk_widget_set_margin_end(GTK_WIDGET(panel->lexicon_context), 6);
    gtk_box_append(GTK_BOX(lexicon_box), GTK_WIDGET(panel->lexicon_context));
    panel->lexicon_word = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(panel->lexicon_word, 0.0f);
    gtk_label_set_wrap(panel->lexicon_word, TRUE);
    gtk_widget_set_margin_start(GTK_WIDGET(panel->lexicon_word), 6);
    gtk_widget_set_margin_end(GTK_WIDGET(panel->lexicon_word), 6);
    gtk_box_append(GTK_BOX(lexicon_box), GTK_WIDGET(panel->lexicon_word));
    panel->lexicon_definition = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(panel->lexicon_definition, 0.0f);
    gtk_label_set_wrap(panel->lexicon_definition, TRUE);
    gtk_label_set_ellipsize(panel->lexicon_definition, PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(GTK_WIDGET(panel->lexicon_definition),
                             "dim-label");
    gtk_widget_set_margin_start(GTK_WIDGET(panel->lexicon_definition), 6);
    gtk_widget_set_margin_end(GTK_WIDGET(panel->lexicon_definition), 6);
    gtk_box_append(GTK_BOX(lexicon_box),
                   GTK_WIDGET(panel->lexicon_definition));
    lexicon_back = gtk_button_new_from_icon_name("go-previous-symbolic");
    lexicon_forward = gtk_button_new_from_icon_name("go-next-symbolic");
    lexicon_find = gtk_button_new_from_icon_name("edit-find-symbolic");
    lexicon_copy = gtk_button_new_from_icon_name("edit-copy-symbolic");
    lexicon_original = gtk_button_new_from_icon_name("accessories-dictionary-symbolic");
    gtk_widget_add_css_class(lexicon_back, "flat");
    gtk_widget_add_css_class(lexicon_forward, "flat");
    gtk_widget_add_css_class(lexicon_find, "flat");
    gtk_widget_add_css_class(lexicon_copy, "flat");
    gtk_widget_add_css_class(lexicon_original, "flat");
    gtk_widget_set_tooltip_text(lexicon_back, _("Previous lexicon entry"));
    gtk_widget_set_tooltip_text(lexicon_forward, _("Next lexicon entry"));
    gtk_widget_set_tooltip_text(lexicon_find, _("Find occurrences"));
    gtk_widget_set_tooltip_text(lexicon_copy, _("Copy lexicon entry"));
    gtk_widget_set_tooltip_text(lexicon_original,
                                _("Open original-language text"));
    gtk_widget_set_sensitive(lexicon_back, FALSE);
    gtk_widget_set_sensitive(lexicon_forward, FALSE);
    gtk_widget_set_sensitive(lexicon_find, FALSE);
    gtk_widget_set_sensitive(lexicon_copy, FALSE);
    gtk_widget_set_sensitive(lexicon_original, FALSE);
    g_signal_connect(lexicon_back, "clicked",
                     G_CALLBACK(on_lexicon_back), panel);
    g_signal_connect(lexicon_forward, "clicked",
                     G_CALLBACK(on_lexicon_forward), panel);
    g_signal_connect(lexicon_find, "clicked",
                     G_CALLBACK(on_lexicon_find), panel);
    g_signal_connect(lexicon_copy, "clicked",
                     G_CALLBACK(on_lexicon_copy), panel);
    g_signal_connect(lexicon_original, "clicked",
                     G_CALLBACK(on_lexicon_original), panel);
    panel->lexicon_back = GTK_BUTTON(lexicon_back);
    panel->lexicon_forward = GTK_BUTTON(lexicon_forward);
    panel->lexicon_find = GTK_BUTTON(lexicon_find);
    panel->lexicon_copy = GTK_BUTTON(lexicon_copy);
    panel->lexicon_original = GTK_BUTTON(lexicon_original);
    panel->lexicon_entry = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(panel->lexicon_entry,
                                   _("Strong's / dictionary key"));
    gtk_widget_set_hexpand(GTK_WIDGET(panel->lexicon_entry), TRUE);
    g_signal_connect(panel->lexicon_entry, "activate",
                     G_CALLBACK(on_lexicon_lookup), panel);
    g_signal_connect(lexicon_button, "clicked",
                     G_CALLBACK(on_lexicon_lookup), panel);
    lexicon_history_button = gtk_menu_button_new();
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(lexicon_history_button),
                                  "document-open-recent-symbolic");
    gtk_widget_add_css_class(lexicon_history_button, "flat");
    gtk_widget_set_tooltip_text(lexicon_history_button, _("Lexicon history"));
    lexicon_history_list = gtk_list_box_new();
    g_signal_connect(lexicon_history_list, "row-activated",
                     G_CALLBACK(on_lexicon_history_activated), panel);
    lexicon_history_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(lexicon_history_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(
        GTK_SCROLLED_WINDOW(lexicon_history_scroll), lexicon_history_list);
    gtk_widget_set_size_request(lexicon_history_scroll, 260, 280);
    lexicon_history_popover = gtk_popover_new();
    gtk_popover_set_child(GTK_POPOVER(lexicon_history_popover),
                          lexicon_history_scroll);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(lexicon_history_button),
                                lexicon_history_popover);
    panel->lexicon_history_button = GTK_MENU_BUTTON(lexicon_history_button);
    panel->lexicon_history_list = GTK_LIST_BOX(lexicon_history_list);
    gtk_box_append(GTK_BOX(lexicon_controls),
                   GTK_WIDGET(panel->lexicon_entry));
    gtk_box_append(GTK_BOX(lexicon_controls), lexicon_button);
    gtk_box_append(GTK_BOX(lexicon_actions), lexicon_back);
    gtk_box_append(GTK_BOX(lexicon_actions), lexicon_forward);
    gtk_box_append(GTK_BOX(lexicon_actions), lexicon_history_button);
    gtk_box_append(GTK_BOX(lexicon_actions), lexicon_find);
    gtk_box_append(GTK_BOX(lexicon_actions), lexicon_copy);
    gtk_box_append(GTK_BOX(lexicon_actions), lexicon_original);
    gtk_box_append(GTK_BOX(lexicon_box), lexicon_controls);
    gtk_box_append(GTK_BOX(lexicon_box), lexicon_actions);
    gtk_box_append(GTK_BOX(lexicon_box), strongs_expander);
    gtk_box_append(GTK_BOX(lexicon_box), lexicon);
    return lexicon_box;
}

static GtkWidget *
build_original_page(GswordStudyPanel *panel)
{
    GtkWidget *original_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *original_module_row = gtk_box_new(
        GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *original_interlinear;
    GtkWidget *original_copy;
    GtkWidget *original_controls = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *original_action;
    GtkWidget *original;

    original = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_vexpand(original, TRUE);
    panel->original_host = original;
    panel->original_selector = GTK_DROP_DOWN(gtk_drop_down_new(NULL, NULL));
    gtk_widget_set_hexpand(GTK_WIDGET(panel->original_selector), TRUE);
    g_signal_connect(panel->original_selector, "notify::selected",
                     G_CALLBACK(on_original_selected), panel);
    gtk_box_append(GTK_BOX(original_module_row),
                   gtk_label_new(_("Original text")));
    gtk_box_append(GTK_BOX(original_module_row),
                   GTK_WIDGET(panel->original_selector));
    original_interlinear = gtk_toggle_button_new_with_label(
        _("Interlinear"));
    gtk_widget_add_css_class(original_interlinear, "flat");
    g_signal_connect(original_interlinear, "toggled",
                     G_CALLBACK(on_original_interlinear_toggled), panel);
    panel->original_interlinear = GTK_TOGGLE_BUTTON(original_interlinear);
    gtk_box_append(GTK_BOX(original_controls), original_interlinear);
    original_copy = gtk_button_new_from_icon_name("edit-copy-symbolic");
    gtk_widget_add_css_class(original_copy, "flat");
    gtk_widget_set_tooltip_text(original_copy, _("Copy original text"));
    gtk_widget_set_sensitive(original_copy, FALSE);
    g_signal_connect(original_copy, "clicked",
                     G_CALLBACK(on_original_copy), panel);
    panel->original_copy = GTK_BUTTON(original_copy);
    gtk_box_append(GTK_BOX(original_controls), original_copy);
    panel->original_context = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(panel->original_context, 0.0f);
    gtk_label_set_ellipsize(panel->original_context, PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(GTK_WIDGET(panel->original_context),
                             "dim-label");
    gtk_widget_set_margin_start(GTK_WIDGET(panel->original_context), 6);
    gtk_widget_set_margin_end(GTK_WIDGET(panel->original_context), 6);
    gtk_box_append(GTK_BOX(original_box), original_module_row);
    gtk_box_append(GTK_BOX(original_box), GTK_WIDGET(panel->original_context));
    gtk_box_append(GTK_BOX(original_box), original_controls);
    original_action = gtk_button_new_with_label(_("Manage modules"));
    gtk_widget_add_css_class(original_action, "suggested-action");
    gtk_widget_set_halign(original_action, GTK_ALIGN_START);
    gtk_widget_set_margin_start(original_action, 6);
    gtk_widget_set_margin_end(original_action, 6);
    gtk_widget_set_visible(original_action, FALSE);
    g_signal_connect(original_action, "clicked",
                     G_CALLBACK(on_manage_modules_clicked), panel);
    panel->original_action = GTK_BUTTON(original_action);
    gtk_box_append(GTK_BOX(original_box), original_action);
    gtk_box_append(GTK_BOX(original_box), original);
    return original_box;
}

GswordStudyPanel *
gsword_study_panel_new(GswordWindow *window)
{
    GswordStudyPanel *panel = g_new0(GswordStudyPanel, 1);
    GtkWidget *notebook = gtk_notebook_new();
    GtkWidget *commentary;
    GtkWidget *lexicon_box;
    GtkWidget *original_box;

    panel->window = window;
    panel->root = notebook;
    panel->lexicon_history = g_ptr_array_new_with_free_func(
        lexicon_history_entry_free);
    panel->lexicon_history_index = -1;
    gtk_widget_set_visible(notebook, FALSE);

    commentary = build_commentary_page(panel);
    lexicon_box = build_lexicon_page(panel);
    original_box = build_original_page(panel);

    gtk_notebook_append_page(
        GTK_NOTEBOOK(notebook), commentary,
        create_study_tab(panel, "dialog-information-symbolic", _("Commentary"), 0));
    gtk_notebook_append_page(
        GTK_NOTEBOOK(notebook), lexicon_box,
        create_study_tab(panel, "accessories-dictionary-symbolic",
                         _("Lexicon"), 1));
    gtk_notebook_append_page(
        GTK_NOTEBOOK(notebook), original_box,
        create_study_tab(panel, "text-x-generic-symbolic", _("Original"), 2));
    gtk_notebook_set_scrollable(GTK_NOTEBOOK(notebook), TRUE);
    g_signal_connect(notebook, "switch-page",
                     G_CALLBACK(on_study_page_changed), panel);
    gtk_widget_set_size_request(notebook, 300, -1);
    panel->notebook = GTK_NOTEBOOK(notebook);
    g_signal_connect(panel->notebook, "notify::width",
                     G_CALLBACK(on_notebook_width_changed), panel);
    gtk_widget_add_tick_callback(notebook, compact_tabs_tick, panel, NULL);
    gsword_study_panel_register_resources(panel);
    rebuild_lexicon_history_list(panel);

    g_object_set_data_full(G_OBJECT(notebook), "gsword-study-panel", panel,
                           study_panel_free);
    return panel;
}
