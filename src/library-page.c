/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * library-page.c: module library and install UI for the gsword window
 */

#include "library-page.h"
#include "gsword-ui.h"
#include "window-private.h"
#include "app-paths.h"
#include "library-module-row.h"
#include "library-module-details.h"
#include "gsword-html-markup.h"
#include "library-page-private.h"

#include <glib/gi18n.h>


typedef struct {
    GswordLibraryPage *page;
    GtkEntry *entry;
    AdwDialog *dialog;
    gchar *module_name;
} CipherDialogData;

typedef struct {
    GswordLibraryPage *page;
    GtkEntry *url_entry;
    GtkEntry *user_entry;
    GtkEntry *password_entry;
} ProxyDialogData;

G_DEFINE_TYPE(GswordLibraryPage, gsword_library_page, GSWORD_TYPE_PAGE)

GswordLibraryPage *
library_page_get(GswordWindow *self)
{
    return g_object_get_data(G_OBJECT(self), "gsword-library-page");
}

GswInstallManager *
gsword_library_page_get_installer(GswordLibraryPage *page)
{
    g_return_val_if_fail(GSWORD_IS_LIBRARY_PAGE(page), NULL);
    return page->installer;
}

static gboolean
on_about_activate_link(GtkLabel *label, const gchar *uri, gpointer user_data)
{
    GswordLibraryPage *page = user_data;

    (void)label;
    if (uri != NULL)
        gsword_window_handle_link(LIBRARY_WINDOW(page), uri,
                                  GSWORD_LINK_SOURCE_LIBRARY);
    return TRUE;
}

static gboolean
scroll_to_widget_idle(gpointer user_data)
{
    GtkWidget **pair = user_data;
    GtkWidget *scroll = pair[0];
    GtkWidget *target = pair[1];

    if (scroll != NULL)
        g_object_remove_weak_pointer(G_OBJECT(scroll), (gpointer *)&pair[0]);
    if (target != NULL)
        g_object_remove_weak_pointer(G_OBJECT(target), (gpointer *)&pair[1]);

    if (scroll != NULL && target != NULL) {
        GtkWidget *child = gtk_scrolled_window_get_child(
            GTK_SCROLLED_WINDOW(scroll));
        GtkAdjustment *vadj = gtk_scrolled_window_get_vadjustment(
            GTK_SCROLLED_WINDOW(scroll));
        graphene_rect_t bounds;

        if (child != NULL && vadj != NULL &&
            gtk_widget_compute_bounds(target, child, &bounds)) {
            gdouble upper = gtk_adjustment_get_upper(vadj);
            gdouble page_size = gtk_adjustment_get_page_size(vadj);
            gdouble max_value = MAX(0.0, upper - page_size);
            gdouble value = CLAMP(bounds.origin.y - 4.0, 0.0, max_value);

            gtk_adjustment_set_value(vadj, value);
        }
    }

    g_free(pair);
    return G_SOURCE_REMOVE;
}

/* Expanding a details section should reveal its content instead of leaving it
 * below the visible portion of the scroll area. */
static void
scroll_to_widget_later(GtkWidget *scroll, GtkWidget *target)
{
    GtkWidget **pair;

    if (scroll == NULL || target == NULL)
        return;
    pair = g_new0(GtkWidget *, 2);
    pair[0] = scroll;
    pair[1] = target;
    g_object_add_weak_pointer(G_OBJECT(scroll), (gpointer *)&pair[0]);
    g_object_add_weak_pointer(G_OBJECT(target), (gpointer *)&pair[1]);
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, scroll_to_widget_idle, pair, NULL);
}

static void
on_detail_expander_expanded(GObject *object, GParamSpec *pspec,
                            gpointer user_data)
{
    GswordLibraryPage *priv = user_data;

    (void)pspec;
    if (!gtk_expander_get_expanded(GTK_EXPANDER(object)))
        return;
    scroll_to_widget_later(priv->details_scroll, GTK_WIDGET(object));
}

static void update_common_module_details(GswordLibraryPage *priv,
                                         GswModuleInfo *info,
                                         const gchar *name,
                                         const gchar *status_text,
                                         const gchar *version_text,
                                         const gchar *source_text,
                                         gboolean include_minimum);
static void on_refresh_sources_finished(GObject *source, GAsyncResult *result,
                                        gpointer user_data);

GswInstallSource *
gsword_library_current_install_source(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);
    guint selected = priv->source_dropdown != NULL
                   ? gtk_drop_down_get_selected(priv->source_dropdown)
                   : GTK_INVALID_LIST_POSITION;

    if (priv->install_sources == NULL ||
        selected == GTK_INVALID_LIST_POSITION ||
        selected >= priv->install_sources->len)
        return NULL;
    return g_ptr_array_index(priv->install_sources, selected);
}

static GswModuleType
filter_type_from_index(guint index)
{
    switch (index) {
    case 1: return GSW_MODULE_TYPE_BIBLES;
    case 2: return GSW_MODULE_TYPE_COMMENTARIES;
    case 3: return GSW_MODULE_TYPE_LEXDICTS;
    case 4: return GSW_MODULE_TYPE_DAILY_DEVOS;
    case 5: return GSW_MODULE_TYPE_GENBOOKS;
    case 6: return GSW_MODULE_TYPE_MAPS;
    case 7: return GSW_MODULE_TYPE_OTHER;
    case 0:
    default: return GSW_MODULE_TYPE_UNKNOWN;
    }
}

static gboolean
status_matches(guint status, guint filter)
{
    switch (filter) {
    case 1: return (status & GSW_MODULE_STATUS_NEW) != 0;
    case 2: return (status & GSW_MODULE_STATUS_UPDATED) != 0;
    case 3: return (status & GSW_MODULE_STATUS_NEW) == 0;
    case 4: return (status & GSW_MODULE_STATUS_OLDER) != 0;
    case 5: return (status & GSW_MODULE_STATUS_SAME_VERSION) != 0;
    case 0:
    default: return TRUE;
    }
}

static const gchar *
selected_language_code(GswordLibraryPage *page)
{
    guint selected;

    if (page->language_filter == NULL ||
        page->language_codes == NULL ||
        page->language_codes->len == 0)
        return NULL;
    selected = gtk_drop_down_get_selected(page->language_filter);
    if (selected == GTK_INVALID_LIST_POSITION ||
        selected >= page->language_codes->len)
        return NULL;
    return g_ptr_array_index(page->language_codes, selected);
}


static void
rebuild_language_filter(GswordWindow *self, GPtrArray *infos)
{
    GswordLibraryPage *priv = library_page_get(self);
    GtkStringList *names;
    GPtrArray *codes;
    const gchar *current;
    gchar *wanted = NULL;
    guint i;
    guint selected = 0;
    gboolean found = FALSE;

    current = selected_language_code(priv);
    if (current != NULL && *current != '\0')
        wanted = g_strdup(current);
    codes = g_ptr_array_new_with_free_func(g_free);
    g_ptr_array_add(codes, g_strdup(""));
    names = gtk_string_list_new(NULL);
    gtk_string_list_append(names, _("All languages"));
    for (i = 0; infos != NULL && i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);
        const gchar *language = gsw_module_info_get_language(info);
        guint j;
        gboolean exists = FALSE;

        if (language == NULL || *language == '\0')
            continue;
        for (j = 0; j < codes->len; j++) {
            if (g_strcmp0(g_ptr_array_index(codes, j), language) == 0) {
                exists = TRUE;
                break;
            }
        }
        if (exists)
            continue;
        g_ptr_array_add(codes, g_strdup(language));
    }
    for (i = 1; i < codes->len; i++) {
        const gchar *code = g_ptr_array_index(codes, i);
        gchar *display = gsword_library_language_display_name(code);

        gtk_string_list_append(names, display);
        g_free(display);
    }
    if (wanted != NULL) {
        for (i = 1; i < codes->len; i++) {
            if (g_strcmp0(g_ptr_array_index(codes, i), wanted) == 0) {
                selected = i;
                found = TRUE;
                break;
            }
        }
    }
    (void)found;
    g_clear_pointer(&priv->language_codes, g_ptr_array_unref);
    g_clear_object(&priv->language_names);
    priv->language_codes = codes;
    priv->language_names = names;
    priv->updating_filters = TRUE;
    gtk_drop_down_set_model(priv->language_filter, G_LIST_MODEL(names));
    gtk_drop_down_set_selected(priv->language_filter, selected);
    priv->updating_filters = FALSE;
    g_free(wanted);
}

static gboolean
remote_module_filter(gpointer item, gpointer user_data)
{
    GswordLibraryPage *priv = user_data;
    GswordModuleRow *row = item;
    const gchar *query;
    gchar *folded_query = NULL;
    GswModuleType type_filter;
    const gchar *language_filter;
    guint status_filter;
    gboolean match = TRUE;

    if (row == NULL || priv->library_view == 0)
        return FALSE;
    query = gtk_editable_get_text(GTK_EDITABLE(priv->install_search));
    if (query != NULL && *query != '\0')
        folded_query = g_utf8_casefold(query, -1);
    type_filter = filter_type_from_index(
        gtk_drop_down_get_selected(priv->type_filter));
    language_filter = selected_language_code(priv);
    status_filter = gtk_drop_down_get_selected(priv->status_filter);

    if (type_filter != GSW_MODULE_TYPE_UNKNOWN && row->type != type_filter)
        match = FALSE;
    if (language_filter != NULL && *language_filter != '\0' &&
        g_strcmp0(row->language, language_filter) != 0)
        match = FALSE;
    if (priv->library_view == 2 &&
        (row->status & GSW_MODULE_STATUS_UPDATED) == 0)
        match = FALSE;
    if (priv->library_view == 1 && !status_matches(row->status, status_filter))
        match = FALSE;
    if (match && !gsword_module_row_matches_query(row, folded_query))
        match = FALSE;
    g_free(folded_query);
    return match;
}

static gboolean
installed_module_filter(gpointer item, gpointer user_data)
{
    GswordLibraryPage *priv = user_data;
    GswordModuleRow *row = item;
    const gchar *query;
    gchar *folded_query = NULL;
    GswModuleType type_filter;
    const gchar *language_filter;
    gboolean match = TRUE;

    if (row == NULL)
        return FALSE;
    query = gtk_editable_get_text(GTK_EDITABLE(priv->install_search));
    if (query != NULL && *query != '\0')
        folded_query = g_utf8_casefold(query, -1);
    type_filter = filter_type_from_index(
        gtk_drop_down_get_selected(priv->type_filter));
    language_filter = selected_language_code(priv);
    if (type_filter != GSW_MODULE_TYPE_UNKNOWN && row->type != type_filter)
        match = FALSE;
    if (language_filter != NULL && *language_filter != '\0' &&
        g_strcmp0(row->language, language_filter) != 0)
        match = FALSE;
    if (match && !gsword_module_row_matches_query(row, folded_query))
        match = FALSE;
    g_free(folded_query);
    return match;
}

static gint
module_row_sort(gconstpointer a, gconstpointer b, gpointer user_data)
{
    GswordLibraryPage *priv = user_data;
    GswordModuleRow *row_a = (GswordModuleRow *)a;
    GswordModuleRow *row_b = (GswordModuleRow *)b;
    gint result = 0;

    if (priv->sort_mode == 1)
        result = (gint)row_a->type - (gint)row_b->type;
    else if (priv->sort_mode == 2)
        result = g_strcmp0(row_a->language, row_b->language);
    else if (priv->sort_mode == 3)
        result = (gint)row_a->status - (gint)row_b->status;
    if (result == 0)
        result = g_utf8_collate(row_a->name, row_b->name);
    return result;
}

static void
update_filter_count(GswordLibraryPage *priv)
{
    guint count = 0;
    gchar *text;

    if (priv->library_view == 0 && priv->installed_filter_model != NULL)
        count = g_list_model_get_n_items(
            G_LIST_MODEL(priv->installed_filter_model));
    else if (priv->remote_filter_model != NULL)
        count = g_list_model_get_n_items(
            G_LIST_MODEL(priv->remote_filter_model));
    text = g_strdup_printf(_("%u module(s)"), count);
    gtk_label_set_text(priv->filter_count, text);
    g_free(text);
    if (priv->installed_empty != NULL)
        gtk_widget_set_visible(priv->installed_empty,
                               priv->library_view == 0 && count == 0);
    if (priv->remote_empty != NULL)
        gtk_widget_set_visible(priv->remote_empty,
                               priv->library_view != 0 && count == 0);
}

void
gsword_library_apply_filters(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);

    if (priv == NULL)
        return;
    if (priv->library_view == 0) {
        if (priv->installed_filter != NULL)
            gtk_filter_changed(GTK_FILTER(priv->installed_filter),
                               GTK_FILTER_CHANGE_DIFFERENT);
    } else if (priv->remote_filter != NULL) {
        gtk_filter_changed(GTK_FILTER(priv->remote_filter),
                           GTK_FILTER_CHANGE_DIFFERENT);
    }
    update_filter_count(priv);
}

static void
refresh_remote_store(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);
    guint i;

    if (priv->remote_store == NULL)
        return;
    g_list_store_remove_all(priv->remote_store);
    for (i = 0; priv->remote_infos != NULL && i < priv->remote_infos->len;
         i++) {
        GswModuleInfo *info = g_ptr_array_index(priv->remote_infos, i);
        guint status = gsw_install_manager_get_module_status(priv->manager,
                                                             info);
        GswordModuleRow *row = gsword_module_row_new(info, status, TRUE);

        g_list_store_append(priv->remote_store, row);
        g_object_unref(row);
    }
    g_free(priv->selected_remote_name);
    priv->selected_remote_name = NULL;
    gsword_library_apply_filters(self);
}

void
gsword_library_refresh_installed_list(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);
    GPtrArray *infos;
    guint i;

    if (priv->installed_store == NULL)
        return;
    g_list_store_remove_all(priv->installed_store);
    infos = gsw_manager_get_module_infos(priv->manager);
    for (i = 0; i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);
        guint status = gsw_install_manager_get_module_status(priv->manager,
                                                             info);
        GswordModuleRow *row = gsword_module_row_new(info, status, FALSE);

        g_list_store_append(priv->installed_store, row);
        g_object_unref(row);
    }
    g_ptr_array_unref(infos);
    gsword_library_apply_filters(self);
}

void
gsword_window_refresh_install_sources(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);
    GPtrArray *sources;
    GtkStringList *names;
    guint i;

    if (priv->installer == NULL) {
        gsword_window_set_status(self, _("Install manager is not available"));
        return;
    }
    sources = gsw_install_manager_get_sources(priv->installer);
    if (priv->install_sources != NULL)
        g_ptr_array_unref(priv->install_sources);
    priv->install_sources = g_ptr_array_new_with_free_func(g_object_unref);
    names = gtk_string_list_new(NULL);
    for (i = 0; i < sources->len; i++) {
        GswInstallSource *source = g_ptr_array_index(sources, i);

        g_ptr_array_add(priv->install_sources, g_object_ref(source));
        gtk_string_list_append(names,
            gsw_install_source_get_caption(source) != NULL
            ? gsw_install_source_get_caption(source) : _("Source"));
    }
    g_ptr_array_unref(sources);
    g_clear_object(&priv->source_names);
    priv->source_names = names;
    gtk_drop_down_set_model(priv->source_dropdown, G_LIST_MODEL(names));
    if (priv->install_sources->len > 0)
        gtk_drop_down_set_selected(priv->source_dropdown, 0);
    gsword_library_refresh_remote_modules(self);
}

void
gsword_library_clear_remote_details(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);

    gtk_label_set_text(priv->remote_title, _("Select a module"));
    gtk_label_set_text(priv->remote_description, "");
    gtk_label_set_text(priv->remote_status, "");
    gtk_label_set_text(priv->remote_meta, "");
    gtk_label_set_text(priv->remote_warning, "");
    gtk_widget_set_visible(GTK_WIDGET(priv->remote_warning), FALSE);
    gtk_label_set_text(priv->technical_label, "");
    gtk_label_set_text(priv->license_label, "");
    gtk_label_set_text(priv->about_label, "");
    gtk_widget_set_visible(GTK_WIDGET(priv->technical_expander), FALSE);
    gtk_widget_set_visible(GTK_WIDGET(priv->license_expander), FALSE);
    gtk_widget_set_visible(GTK_WIDGET(priv->about_expander), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->install_button), FALSE);
    if (priv->remove_button != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(priv->remove_button), FALSE);
    if (priv->unlock_button != NULL)
        gtk_widget_set_visible(GTK_WIDGET(priv->unlock_button), FALSE);
}

static void
gsword_window_update_remote_details(GswordWindow *self, const gchar *name)
{
    GswordLibraryPage *priv = library_page_get(self);
    GswInstallSource *source = gsword_library_current_install_source(self);
    GswModuleInfo *info = NULL;
    GswModuleInfo *local = NULL;
    const gchar *remote_version;
    const gchar *local_version = NULL;
    const gchar *source_caption;
    gchar *version_text;
    guint status;

    if (source == NULL || name == NULL)
        return;
    info = gsw_install_manager_lookup_remote_module_info(
        priv->installer, source, name, NULL);
    if (info == NULL)
        return;
    status = gsw_install_manager_get_module_status(priv->manager, info);
    local = gsw_manager_lookup_module_info(priv->manager, name);
    remote_version = gsw_module_info_get_version(info);
    if (local != NULL)
        local_version = gsw_module_info_get_version(local);
    source_caption = gsw_install_source_get_caption(source);

    if (local_version != NULL && remote_version != NULL &&
        g_strcmp0(local_version, remote_version) != 0)
        version_text = g_strdup_printf(_("Local %s / Remote %s"),
                                       local_version, remote_version);
    else
        version_text = g_strdup(remote_version != NULL ? remote_version : "?");

    update_common_module_details(
        priv, info, name, gsword_library_module_status_text(status), version_text,
        source_caption != NULL ? source_caption : _("Unknown"), TRUE);

    gtk_widget_set_sensitive(GTK_WIDGET(priv->install_button),
                             (status & GSW_MODULE_STATUS_NEW) ||
                             (status & GSW_MODULE_STATUS_UPDATED));
    if (priv->remove_button != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(priv->remove_button), FALSE);

    g_free(version_text);
}

static void
update_common_module_details(GswordLibraryPage *priv, GswModuleInfo *info,
                             const gchar *name, const gchar *status_text,
                             const gchar *version_text,
                             const gchar *source_text,
                             gboolean include_minimum)
{
    gchar *meta = gsword_library_format_module_meta(info, version_text, source_text);
    gchar *warning = gsword_library_format_module_warning(info);
    gchar *technical = gsword_library_format_module_technical(info, name, include_minimum);
    gchar *license_text = gsword_library_format_module_license(info);
    const gchar *description = gsw_module_info_get_description(info);
    const gchar *about = gsw_module_info_get_about(info);

    gtk_label_set_text(priv->remote_title, name);
    gtk_label_set_text(priv->remote_status,
                       status_text != NULL ? status_text : "");
    gtk_label_set_text(priv->remote_description,
                       description != NULL ? description : "");
    gtk_label_set_text(priv->remote_meta, meta);
    gtk_label_set_text(priv->remote_warning,
                       warning != NULL ? warning : "");
    gtk_widget_set_visible(GTK_WIDGET(priv->remote_warning),
                           warning != NULL);
    gtk_label_set_text(priv->technical_label, technical);
    gtk_widget_set_visible(GTK_WIDGET(priv->technical_expander), TRUE);
    gtk_label_set_text(priv->license_label, license_text);
    gtk_widget_set_visible(GTK_WIDGET(priv->license_expander), TRUE);
    if (about != NULL && *about != '\0') {
        gboolean needs_web_fallback = FALSE;
        gchar *markup = gsword_html_to_pango_markup(about,
                                                    &needs_web_fallback);

        gtk_label_set_markup(priv->about_label, markup);
        g_free(markup);
    } else {
        gtk_label_set_text(priv->about_label,
                           _("No additional information is available."));
    }
    gtk_widget_set_visible(GTK_WIDGET(priv->about_expander), TRUE);

    g_free(meta);
    g_free(warning);
    g_free(technical);
    g_free(license_text);
}

static void
gsword_window_update_installed_details(GswordWindow *self, const gchar *name)
{
    GswordLibraryPage *priv = library_page_get(self);
    GswModuleInfo *info;
    const gchar *version;
    gchar *version_text;
    gboolean writable;

    if (name == NULL)
        return;
    info = gsw_manager_lookup_module_info(priv->manager, name);
    if (info == NULL)
        return;
    writable = gsword_window_module_is_writable(LIBRARY_WINDOW(priv), info);
    version = gsw_module_info_get_version(info);
    version_text = g_strdup(version != NULL ? version : "?");
    update_common_module_details(
        priv, info, name, _("Installed"), version_text,
        writable ? _("User library") : _("System library"), FALSE);
    g_free(version_text);

    gtk_widget_set_sensitive(GTK_WIDGET(priv->install_button), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->remove_button), writable);
    if (priv->unlock_button != NULL) {
        guint status = gsw_install_manager_get_module_status(priv->manager,
                                                             info);
        gboolean locked = gsw_module_info_is_ciphered(info) &&
                          (status & GSW_MODULE_STATUS_KEY_PRESENT) == 0;

        gtk_widget_set_visible(GTK_WIDGET(priv->unlock_button), locked);
    }
}

void
gsword_library_refresh_remote_modules(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);
    GswInstallSource *source = gsword_library_current_install_source(self);
    GPtrArray *infos;
    GError *error = NULL;

    g_clear_pointer(&priv->remote_infos, g_ptr_array_unref);
    if (source == NULL) {
        rebuild_language_filter(self, NULL);
        refresh_remote_store(self);
        if (priv->library_view != 0)
            gtk_label_set_text(priv->remote_status,
                _("No source selected. Refresh the source list first."));
        return;
    }
    infos = gsw_install_manager_get_remote_module_infos(
        priv->installer, source, &error);
    if (infos == NULL) {
        gsword_window_show_error(self, _("Cannot read remote modules"), error);
        rebuild_language_filter(self, NULL);
        refresh_remote_store(self);
        return;
    }
    priv->remote_infos = infos;
    rebuild_language_filter(self, infos);
    refresh_remote_store(self);
}

static void
module_row_setup(GtkSignalListItemFactory *factory, GtkListItem *item,
                 gpointer user_data)
{
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
    GtkWidget *title = gtk_label_new("");
    GtkWidget *detail = gtk_label_new("");

    (void)factory;
    (void)user_data;
    gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(title), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(title, "heading");
    gtk_label_set_xalign(GTK_LABEL(detail), 0.0f);
    gtk_label_set_ellipsize(GTK_LABEL(detail), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(detail, "caption");
    gtk_widget_add_css_class(detail, "dim-label");
    gtk_widget_set_margin_top(box, 4);
    gtk_widget_set_margin_bottom(box, 4);
    gtk_box_append(GTK_BOX(box), title);
    gtk_box_append(GTK_BOX(box), detail);
    gtk_list_item_set_child(item, box);
    g_object_set_data(G_OBJECT(item), "title-label", title);
    g_object_set_data(G_OBJECT(item), "detail-label", detail);
}

static void
module_row_bind(GtkSignalListItemFactory *factory, GtkListItem *item,
                gpointer user_data)
{
    GswordModuleRow *row = gtk_list_item_get_item(item);
    GtkWidget *title = g_object_get_data(G_OBJECT(item), "title-label");
    GtkWidget *detail = g_object_get_data(G_OBJECT(item), "detail-label");

    (void)factory;
    (void)user_data;
    if (row == NULL)
        return;
    gtk_label_set_text(GTK_LABEL(title), row->name);
    gtk_label_set_text(GTK_LABEL(detail), row->detail);
}

static void
on_remote_selection_changed(GtkSingleSelection *selection, GParamSpec *pspec,
                            gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GswordModuleRow *row = gtk_single_selection_get_selected_item(selection);

    (void)pspec;
    if (row == NULL) {
        g_clear_pointer(&priv->selected_remote_name, g_free);
        if (priv->library_view != 0)
            gsword_library_clear_remote_details(self);
        return;
    }
    g_free(priv->selected_remote_name);
    priv->selected_remote_name = g_strdup(row->name);
    g_clear_pointer(&priv->selected_installed_name, g_free);
    gsword_window_update_remote_details(self, row->name);
    gsword_library_show_module_details(self);
}

static void
on_installed_selection_changed(GtkSingleSelection *selection,
                               GParamSpec *pspec, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GswordModuleRow *row = gtk_single_selection_get_selected_item(selection);

    (void)pspec;
    if (row == NULL) {
        g_clear_pointer(&priv->selected_installed_name, g_free);
        if (priv->library_view == 0)
            gsword_library_clear_remote_details(self);
        return;
    }
    g_free(priv->selected_installed_name);
    priv->selected_installed_name = g_strdup(row->name);
    g_clear_pointer(&priv->selected_remote_name, g_free);
    gsword_window_update_installed_details(self, row->name);
    gsword_library_show_module_details(self);
}

static void
on_refresh_sources_clicked(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    (void)button;

    if (priv->installer == NULL)
        return;
    gtk_widget_set_sensitive(GTK_WIDGET(priv->refresh_sources_button), FALSE);
    gsword_window_set_status(self, _("Refreshing install sources..."));
    gsw_install_manager_refresh_remote_source_configuration_async(
        priv->installer, NULL, on_refresh_sources_finished, self);
}

static void
on_refresh_sources_finished(GObject *source, GAsyncResult *result,
                            gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GError *error = NULL;

    if (!gsw_install_manager_refresh_remote_source_configuration_finish(
            GSW_INSTALL_MANAGER(source), result, &error)) {
        gsword_window_show_error(self, _("Cannot refresh install sources"), error);
    } else {
        gsword_window_set_status(self, _("Install sources refreshed"));
    }
    if (priv == NULL)
        return;
    gtk_widget_set_sensitive(GTK_WIDGET(priv->refresh_sources_button), TRUE);
    gsword_window_refresh_install_sources(self);
}

static void
on_test_source_finished(GObject *source, GAsyncResult *result,
                        gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GError *error = NULL;
    gboolean ok;

    ok = gsw_install_manager_refresh_remote_source_finish(
        GSW_INSTALL_MANAGER(source), result, &error);
    if (!ok)
        gsword_window_show_error(self, _("Cannot connect to source"), error);
    else
        gsword_window_set_status(self, _("Source connection OK"));
    if (priv == NULL)
        return;
    if (priv->test_source_button != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(priv->test_source_button), TRUE);
    if (priv->refresh_source_button != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(priv->refresh_source_button), TRUE);
    g_clear_object(&priv->install_cancellable);
    if (ok)
        gsword_library_refresh_remote_modules(self);
}

static void
on_test_source_clicked(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GswInstallSource *source = gsword_library_current_install_source(self);

    (void)button;
    if (source == NULL) {
        gsword_window_set_status(self, _("No source selected"));
        return;
    }
    if (priv->install_cancellable != NULL) {
        gsword_window_set_status(self, _("An operation is already running"));
        return;
    }
    priv->install_cancellable = g_cancellable_new();
    gsw_install_manager_set_cancellable(priv->installer,
                                        priv->install_cancellable);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->test_source_button), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->refresh_source_button), FALSE);
    gsword_window_set_status(self, _("Testing source connection..."));
    gsw_install_manager_refresh_remote_source_async(
        priv->installer, source, priv->install_cancellable,
        on_test_source_finished, self);
}

static void
on_refresh_remote_clicked(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GswInstallSource *install_source = gsword_library_current_install_source(self);

    (void)button;
    if (install_source == NULL)
        return;
    g_clear_object(&priv->install_cancellable);
    priv->install_cancellable = g_cancellable_new();
    gsw_install_manager_set_cancellable(priv->installer,
                                        priv->install_cancellable);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->refresh_source_button), FALSE);
    gtk_widget_set_visible(GTK_WIDGET(priv->cancel_button), TRUE);
    gtk_progress_bar_pulse(priv->install_progress);
    gsword_window_set_status(self, _("Refreshing remote module list..."));
    gsw_install_manager_refresh_remote_source_async(
        priv->installer, install_source, priv->install_cancellable,
        gsword_library_on_refresh_remote_finished, self);
}

static void
cipher_dialog_free(gpointer data)
{
    CipherDialogData *cipher = data;

    g_free(cipher->module_name);
    g_free(cipher);
}

static void
on_unlock_response(AdwAlertDialog *dialog, const gchar *response,
                   gpointer user_data)
{
    CipherDialogData *cipher = user_data;
    GswordLibraryPage *priv = cipher->page;
    GswordWindow *self = LIBRARY_WINDOW(priv);
    const gchar *key;
    GError *error = NULL;

    (void)dialog;
    if (g_strcmp0(response, "unlock") != 0 || cipher->entry == NULL)
        return;
    key = gtk_editable_get_text(GTK_EDITABLE(cipher->entry));
    if (key == NULL || *key == '\0')
        return;
    if (!gsw_manager_set_module_cipher_key(priv->manager, cipher->module_name,
                                           key, &error)) {
        gsword_window_show_error(self, _("Cannot unlock module"), error);
        return;
    }
    gsword_window_populate_modules(self);
    gsword_library_refresh_installed_list(self);
    gsword_window_update_installed_details(self, cipher->module_name);
    gsword_window_set_status(self, _("Module unlocked"));
}

static void
on_unlock_clicked(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    CipherDialogData *cipher;
    GtkWidget *entry;
    AdwDialog *dialog;

    (void)button;
    if (priv->selected_installed_name == NULL)
        return;
    dialog = ADW_DIALOG(adw_alert_dialog_new(_("Unlock module"), NULL));
    adw_alert_dialog_format_body(ADW_ALERT_DIALOG(dialog),
                                 _("Enter the encryption key for %s."),
                                 priv->selected_installed_name);
    entry = gtk_entry_new();
    gtk_entry_set_visibility(GTK_ENTRY(entry), FALSE);
    gtk_entry_set_input_purpose(GTK_ENTRY(entry), GTK_INPUT_PURPOSE_PASSWORD);
    gtk_widget_set_hexpand(entry, TRUE);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dialog), entry);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(dialog),
                                   "cancel", _("Cancel"),
                                   "unlock", _("Unlock"), NULL);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dialog), "unlock");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dialog), "cancel");
    cipher = g_new0(CipherDialogData, 1);
    cipher->page = priv;
    cipher->entry = GTK_ENTRY(entry);
    cipher->dialog = dialog;
    cipher->module_name = g_strdup(priv->selected_installed_name);
    g_object_set_data_full(G_OBJECT(dialog), "cipher-dialog-data", cipher,
                           cipher_dialog_free);
    g_signal_connect(dialog, "response",
                     G_CALLBACK(on_unlock_response), cipher);
    adw_dialog_present(dialog, GTK_WIDGET(self));
}

static void
on_browse_local_finished(GObject *source, GAsyncResult *result,
                         gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GError *error = NULL;
    GFile *folder = gtk_file_dialog_select_folder_finish(
        GTK_FILE_DIALOG(source), result, &error);

    if (folder == NULL) {
        g_clear_error(&error);
        return;
    }
    if (priv == NULL) {
        g_object_unref(folder);
        g_clear_error(&error);
        return;
    }
    {
        gchar *path = g_file_get_path(folder);

        gtk_editable_set_text(GTK_EDITABLE(priv->local_dir_entry),
                              path != NULL ? path : "");
        g_free(path);
    }
    g_object_unref(folder);
}

static void
on_browse_local_dir(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GtkFileDialog *dialog = gtk_file_dialog_new();

    (void)button;
    gtk_file_dialog_set_title(dialog, _("Select local module directory"));
    gtk_file_dialog_select_folder(dialog, GTK_WINDOW(self), NULL,
                                  on_browse_local_finished, self);
    g_object_unref(dialog);
}

static void
on_local_install_clicked(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    const gchar *directory;
    const gchar *name;
    GError *error = NULL;

    (void)button;
    if (priv->installer == NULL || priv->manager == NULL)
        return;
    directory = gtk_editable_get_text(GTK_EDITABLE(priv->local_dir_entry));
    name = gtk_editable_get_text(GTK_EDITABLE(priv->local_name_entry));
    if (directory == NULL || *directory == '\0' ||
        name == NULL || *name == '\0') {
        gsword_window_set_status(self,
            _("Enter a local SWORD directory and module name"));
        return;
    }
    if (!gsw_install_manager_install_module_from_directory(
            priv->installer, priv->manager, directory, name, &error)) {
        gsword_window_show_error(self, _("Local install failed"), error);
        return;
    }
    gsw_manager_reload(priv->manager, NULL);
    if (priv->settings != NULL) {
        g_settings_set_string(priv->settings, "last-module", name);
        g_settings_set_string(priv->settings, "last-key", "");
    }
    gsword_window_populate_modules(self);
    gsword_library_refresh_installed_list(self);
    gsword_library_refresh_remote_modules(self);
    gsword_window_show_page(self, "library");
    gsword_window_set_status(self, _("Module installed from local directory"));
}

static void
on_filter_changed(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);

    (void)object;
    (void)pspec;
    if (!priv->updating_filters) {
        if (priv->library_view == 0)
            gsword_library_refresh_installed_list(self);
        else
            gsword_library_apply_filters(self);
    }
}

static void
on_remote_search_changed(GtkEditable *editable, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);

    (void)editable;
    if (!priv->updating_filters) {
        if (priv->library_view == 0)
            gsword_library_refresh_installed_list(self);
        else
            gsword_library_apply_filters(self);
    }
}

static void
on_sort_changed(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    GtkCustomSorter *sorter;

    (void)pspec;
    priv->sort_mode = (gint)gtk_drop_down_get_selected(
        GTK_DROP_DOWN(object));
    sorter = gtk_custom_sorter_new(module_row_sort, priv, NULL);
    if (priv->installed_sort_model != NULL)
        gtk_sort_list_model_set_sorter(priv->installed_sort_model,
                                       GTK_SORTER(sorter));
    if (priv->remote_sort_model != NULL)
        gtk_sort_list_model_set_sorter(priv->remote_sort_model,
                                       GTK_SORTER(sorter));
    g_set_object(&priv->module_sorter, sorter);
    g_object_unref(sorter);
}

static void
on_clear_filters(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);

    (void)button;
    priv->updating_filters = TRUE;
    gtk_drop_down_set_selected(priv->type_filter, 0);
    gtk_drop_down_set_selected(priv->language_filter, 0);
    gtk_drop_down_set_selected(priv->status_filter, 0);
    gtk_editable_set_text(GTK_EDITABLE(priv->install_search), "");
    priv->updating_filters = FALSE;
    if (priv->library_view == 0)
        gsword_library_refresh_installed_list(self);
    else
        gsword_library_apply_filters(self);
}

static void
on_source_changed(GObject *object, GParamSpec *pspec, gpointer user_data)
{
    (void)object;
    (void)pspec;
    if (library_page_get(GSWORD_WINDOW(user_data))->library_view != 0)
        gsword_library_refresh_remote_modules(GSWORD_WINDOW(user_data));
}

void
gsword_library_show_module_details(GswordWindow *self)
{
    GswordLibraryPage *priv = library_page_get(self);

    if (priv->split_view != NULL)
        adw_navigation_split_view_set_show_content(priv->split_view, TRUE);
}

static void
on_detail_back(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);

    (void)button;
    if (priv->split_view != NULL)
        adw_navigation_split_view_set_show_content(priv->split_view, FALSE);
}

static void
on_split_collapsed_changed(GObject *object, GParamSpec *pspec,
                           gpointer user_data)
{
    GswordLibraryPage *priv = library_page_get(GSWORD_WINDOW(user_data));

    (void)pspec;
    if (priv->detail_back != NULL)
        gtk_widget_set_visible(priv->detail_back,
            adw_navigation_split_view_get_collapsed(
                ADW_NAVIGATION_SPLIT_VIEW(object)));
}

void
gsword_library_update_library_view(GswordWindow *self, gint view)
{
    GswordLibraryPage *priv = library_page_get(self);

    priv->library_view = view;
    if (priv->source_row != NULL)
        gtk_widget_set_visible(priv->source_row, view != 0);
    if (priv->status_filter != NULL)
        gtk_widget_set_visible(GTK_WIDGET(priv->status_filter), view == 1);
    if (priv->local_box != NULL)
        gtk_widget_set_visible(priv->local_box, view == 0);
    if (priv->update_all_button != NULL)
        gtk_widget_set_visible(GTK_WIDGET(priv->update_all_button), view == 2);
    if (priv->list_stack != NULL)
        gtk_stack_set_visible_child_name(priv->list_stack,
            view == 0 ? "installed" : "remote");
    gtk_widget_set_sensitive(GTK_WIDGET(priv->install_button), FALSE);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->remove_button), FALSE);
    if (view == 0) {
        g_clear_pointer(&priv->selected_remote_name, g_free);
        gsword_library_clear_remote_details(self);
        gsword_library_refresh_installed_list(self);
    } else {
        g_clear_pointer(&priv->selected_installed_name, g_free);
        gsword_library_refresh_remote_modules(self);
    }
}

static void
on_view_toggled(GtkToggleButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    gint view;

    if (!gtk_toggle_button_get_active(button))
        return;
    view = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button), "library-view"));
    gsword_library_update_library_view(self, view);
}

static void
proxy_dialog_free(gpointer data)
{
    g_free(data);
}

static void
on_proxy_response(AdwAlertDialog *dialog, const gchar *response,
                  gpointer user_data)
{
    ProxyDialogData *data = user_data;
    GswordLibraryPage *priv = data->page;
    const gchar *url;
    const gchar *user;
    const gchar *password;

    (void)dialog;
    if (g_strcmp0(response, "save") != 0)
        return;
    url = gtk_editable_get_text(GTK_EDITABLE(data->url_entry));
    user = gtk_editable_get_text(GTK_EDITABLE(data->user_entry));
    password = gtk_editable_get_text(GTK_EDITABLE(data->password_entry));
    if (priv->settings != NULL) {
        g_settings_set_string(priv->settings, "proxy-url", url);
        g_settings_set_string(priv->settings, "proxy-user", user);
        g_settings_set_string(priv->settings, "proxy-password", password);
    }
    if (priv->installer != NULL)
        gsw_install_manager_set_proxy(priv->installer, url, user, password);
    gsword_window_set_status(LIBRARY_WINDOW(priv), _("Proxy settings saved"));
}

static void
on_proxy_clicked(GtkButton *button, gpointer user_data)
{
    GswordWindow *self = GSWORD_WINDOW(user_data);
    GswordLibraryPage *priv = library_page_get(self);
    ProxyDialogData *data;
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *url_entry = gtk_entry_new();
    GtkWidget *user_entry = gtk_entry_new();
    GtkWidget *password_entry = gtk_entry_new();
    AdwDialog *dialog;
    gchar *url = NULL;
    gchar *user = NULL;
    gchar *password = NULL;

    (void)button;
    dialog = ADW_DIALOG(adw_alert_dialog_new(_("Proxy settings"), NULL));
    adw_alert_dialog_format_body(ADW_ALERT_DIALOG(dialog),
        _("Leave the proxy URL empty to use the environment proxy."));
    if (priv->settings != NULL) {
        url = g_settings_get_string(priv->settings, "proxy-url");
        user = g_settings_get_string(priv->settings, "proxy-user");
        password = g_settings_get_string(priv->settings, "proxy-password");
    }
    gtk_entry_set_placeholder_text(GTK_ENTRY(url_entry),
                                   _("Proxy URL, e.g. http://127.0.0.1:8080"));
    gtk_entry_set_placeholder_text(GTK_ENTRY(user_entry),
                                   _("Proxy user name"));
    gtk_entry_set_placeholder_text(GTK_ENTRY(password_entry),
                                   _("Proxy password"));
    gtk_entry_set_visibility(GTK_ENTRY(password_entry), FALSE);
    gtk_entry_set_input_purpose(GTK_ENTRY(password_entry),
                                GTK_INPUT_PURPOSE_PASSWORD);
    gtk_editable_set_text(GTK_EDITABLE(url_entry), url != NULL ? url : "");
    gtk_editable_set_text(GTK_EDITABLE(user_entry), user != NULL ? user : "");
    gtk_editable_set_text(GTK_EDITABLE(password_entry),
                          password != NULL ? password : "");
    g_free(url);
    g_free(user);
    g_free(password);
    gtk_box_append(GTK_BOX(box), url_entry);
    gtk_box_append(GTK_BOX(box), user_entry);
    gtk_box_append(GTK_BOX(box), password_entry);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(dialog), box);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(dialog),
                                   "cancel", _("Cancel"),
                                   "save", _("Save"), NULL);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(dialog), "save");
    adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(dialog), "cancel");
    data = g_new0(ProxyDialogData, 1);
    data->page = priv;
    data->url_entry = GTK_ENTRY(url_entry);
    data->user_entry = GTK_ENTRY(user_entry);
    data->password_entry = GTK_ENTRY(password_entry);
    g_object_set_data_full(G_OBJECT(dialog), "proxy-dialog-data", data,
                           proxy_dialog_free);
    g_signal_connect(dialog, "response",
                     G_CALLBACK(on_proxy_response), data);
    adw_dialog_present(dialog, GTK_WIDGET(self));
}

static void
on_library_back_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    gsword_window_close_library(GSWORD_WINDOW(user_data));
}

static void
gsword_library_page_dispose(GObject *object)
{
    GswordLibraryPage *page = GSWORD_LIBRARY_PAGE(object);
    GswordWindow *window = LIBRARY_WINDOW(page);

    if (window != NULL)
        g_object_set_data(G_OBJECT(window), "gsword-library-page", NULL);
    if (page->install_cancellable != NULL)
        g_cancellable_cancel(page->install_cancellable);
    g_clear_object(&page->installer);
    g_clear_object(&page->install_reporter);
    g_clear_pointer(&page->install_sources, g_ptr_array_unref);
    g_clear_object(&page->install_cancellable);
    g_clear_pointer(&page->update_queue, g_ptr_array_unref);
    g_clear_pointer(&page->failed_updates, g_ptr_array_unref);
    g_clear_object(&page->update_source);
    g_clear_pointer(&page->language_codes, g_ptr_array_unref);
    g_clear_object(&page->language_names);
    g_clear_pointer(&page->remote_infos, g_ptr_array_unref);
    g_clear_object(&page->source_names);
    g_clear_object(&page->module_sorter);
    /*
     * The installed/remote store -> filter -> sort -> selection -> list-view
     * chain transfers ownership forward through the GTK constructors.  Those
     * fields are borrowed references and must not be unref'd here.
     */
    G_OBJECT_CLASS(gsword_library_page_parent_class)->dispose(object);
}

static void
gsword_library_page_finalize(GObject *object)
{
    GswordLibraryPage *page = GSWORD_LIBRARY_PAGE(object);

    g_clear_pointer(&page->selected_remote_name, g_free);
    g_clear_pointer(&page->selected_installed_name, g_free);

    G_OBJECT_CLASS(gsword_library_page_parent_class)->finalize(object);
}

static void
gsword_library_page_class_init(GswordLibraryPageClass *klass)
{
    G_OBJECT_CLASS(klass)->dispose = gsword_library_page_dispose;
    G_OBJECT_CLASS(klass)->finalize = gsword_library_page_finalize;
}

static void
gsword_library_page_init(GswordLibraryPage *page)
{
    (void)page;
}

static void
setup_library_installer(GswordLibraryPage *priv, GswordWindow *self)
{
    gsword_page_set_window(GSWORD_PAGE(priv), self);
    priv->manager = gsword_window_get_manager(self);
    priv->settings = gsword_window_get_settings(self);
    g_object_set_data(G_OBJECT(self), "gsword-library-page", priv);
    {
        GError *error = NULL;
        gchar *config_dir = gsword_app_config_dir();
        gchar *cache_dir = gsword_app_cache_dir();
        gchar *installmgr_config = g_build_filename(config_dir, "installmgr",
                                                    NULL);
        gchar *installmgr_cache = g_build_filename(cache_dir, "installmgr",
                                                   NULL);

        priv->installer = gsw_install_manager_new(installmgr_config,
                                                  installmgr_cache, &error);
        if (priv->installer == NULL) {
            g_printerr("gsword: cannot open install manager: %s\n",
                       error != NULL ? error->message : "unknown error");
            g_clear_error(&error);
        } else {
            priv->install_reporter = gsw_status_reporter_new();
            gsw_status_reporter_set_main_context(priv->install_reporter,
                                                 g_main_context_default());
            g_signal_connect(priv->install_reporter, "pre-status",
                             G_CALLBACK(gsword_library_on_install_pre_status), self);
            g_signal_connect(priv->install_reporter, "progress",
                             G_CALLBACK(gsword_library_on_install_progress), self);
            gsw_install_manager_set_status_reporter(priv->installer,
                                                    priv->install_reporter);
            gsw_install_manager_set_user_disclaimer_confirmed(
                priv->installer, TRUE);
        }
        g_free(installmgr_cache);
        g_free(installmgr_config);
        g_free(cache_dir);
        g_free(config_dir);
    }
    if (priv->installer != NULL && priv->settings != NULL) {
        gchar *proxy_url = g_settings_get_string(priv->settings, "proxy-url");
        gchar *proxy_user = g_settings_get_string(priv->settings, "proxy-user");
        gchar *proxy_password = g_settings_get_string(priv->settings,
                                                      "proxy-password");

        gsw_install_manager_set_proxy(priv->installer, proxy_url, proxy_user,
                                      proxy_password);
        g_free(proxy_url);
        g_free(proxy_user);
        g_free(proxy_password);
    }
}

static GtkWidget *
build_library_controls(GswordLibraryPage *priv, GswordWindow *self)
{
    GtkWidget *controls = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *header_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *back = gtk_button_new_from_icon_name("go-previous-symbolic");
    GtkWidget *page_title = gtk_label_new(_("Module library"));
    GtkWidget *view_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    GtkWidget *installed_view;
    GtkWidget *available_view;
    GtkWidget *updates_view;
    GtkWidget *update_all = gtk_button_new_with_label(_("Update all"));
    GtkWidget *retry_failed = gtk_button_new_with_label(_("Retry failed"));
    GtkWidget *pause_queue = gtk_button_new_with_label(_("Pause"));
    GtkWidget *proxy = gtk_button_new_with_label(_("Proxy"));
    GtkWidget *manage_sources = gtk_button_new_with_label(
        _("Manage sources"));
    GtkWidget *source_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *filter_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *filter_row2 = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *progress_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *refresh_sources = gtk_button_new_from_icon_name(
        "view-refresh-symbolic");
    GtkWidget *refresh_remote = gtk_button_new_from_icon_name(
        "network-transmit-receive-symbolic");
    GtkWidget *test_source = gtk_button_new_with_label(_("Test"));
    GtkWidget *cancel = gtk_button_new_with_label(_("Cancel"));
    GtkStringList *type_names = gtk_string_list_new(
        (const gchar * const[]) { _("All types"), _("Bibles"),
                                  _("Commentaries"), _("Lexicons / Dictionaries"),
                                  _("Daily Devotions"), _("General Books"),
                                  _("Maps"), _("Other Modules"), NULL });
    GtkStringList *status_names = gtk_string_list_new(
        (const gchar * const[]) { _("All statuses"), _("Not installed"),
                                  _("Update available"), _("Installed"),
                                  _("Installed - local version is newer"),
                                  _("Installed - up to date"), NULL });

    installed_view = gtk_toggle_button_new_with_label(_("Installed"));
    available_view = gtk_toggle_button_new_with_label(_("Available"));
    updates_view = gtk_toggle_button_new_with_label(_("Updates"));

    gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(available_view),
                                GTK_TOGGLE_BUTTON(installed_view));
    gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(updates_view),
                                GTK_TOGGLE_BUTTON(installed_view));
    g_object_set_data(G_OBJECT(installed_view), "library-view",
                      GINT_TO_POINTER(0));
    g_object_set_data(G_OBJECT(available_view), "library-view",
                      GINT_TO_POINTER(1));
    g_object_set_data(G_OBJECT(updates_view), "library-view",
                      GINT_TO_POINTER(2));
    gtk_widget_add_css_class(manage_sources, "flat");
    gtk_widget_add_css_class(proxy, "flat");
    g_signal_connect(manage_sources, "clicked",
                     G_CALLBACK(gsword_library_page_show_sources_dialog), self);
    g_signal_connect(proxy, "clicked", G_CALLBACK(on_proxy_clicked), self);
    g_signal_connect(installed_view, "toggled",
                     G_CALLBACK(on_view_toggled), self);
    g_signal_connect(available_view, "toggled",
                     G_CALLBACK(on_view_toggled), self);
    g_signal_connect(updates_view, "toggled",
                     G_CALLBACK(on_view_toggled), self);
    gtk_widget_add_css_class(update_all, "flat");
    gtk_widget_set_tooltip_text(update_all, _("Install all available updates"));
    gtk_widget_set_visible(update_all, FALSE);
    gtk_widget_set_visible(retry_failed, FALSE);
    gtk_widget_set_visible(pause_queue, FALSE);
    g_signal_connect(update_all, "clicked",
                     G_CALLBACK(gsword_library_on_update_all_clicked), self);
    g_signal_connect(pause_queue, "clicked",
                     G_CALLBACK(gsword_library_on_pause_queue_clicked), self);
    g_signal_connect(retry_failed, "clicked",
                     G_CALLBACK(gsword_library_on_retry_failed_clicked), self);
    gtk_widget_add_css_class(view_row, "linked");
    gtk_box_append(GTK_BOX(view_row), installed_view);
    gtk_box_append(GTK_BOX(view_row), available_view);
    gtk_box_append(GTK_BOX(view_row), updates_view);
    gtk_box_append(GTK_BOX(view_row), update_all);
    gtk_box_append(GTK_BOX(view_row), retry_failed);
    gtk_box_append(GTK_BOX(view_row), pause_queue);
    gtk_box_append(GTK_BOX(view_row), proxy);
    gtk_box_append(GTK_BOX(view_row), manage_sources);


    gsword_ui_set_margins(controls, 8, 8, 12, 12);

    priv->source_dropdown = GTK_DROP_DOWN(gtk_drop_down_new(NULL, NULL));
    priv->install_search = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(priv->install_search, _("Filter modules"));
    gtk_widget_set_hexpand(GTK_WIDGET(priv->install_search), TRUE);
    gtk_editable_set_width_chars(GTK_EDITABLE(priv->install_search), 16);
    priv->type_filter = GTK_DROP_DOWN(gtk_drop_down_new(
        G_LIST_MODEL(type_names), NULL));
    priv->language_filter = GTK_DROP_DOWN(gtk_drop_down_new(NULL, NULL));
    priv->status_filter = GTK_DROP_DOWN(gtk_drop_down_new(
        G_LIST_MODEL(status_names), NULL));
    priv->clear_filters_button = GTK_BUTTON(
        gtk_button_new_with_label(_("Clear filters")));
    {
        GtkStringList *sort_names = gtk_string_list_new(
            (const gchar * const[]) { _("Name"), _("Type"), _("Language"),
                                      _("Status"), NULL });

        priv->sort_dropdown = GTK_DROP_DOWN(gtk_drop_down_new(
            G_LIST_MODEL(sort_names), NULL));
        g_signal_connect(priv->sort_dropdown, "notify::selected",
                         G_CALLBACK(on_sort_changed), self);
    }
    priv->filter_count = GTK_LABEL(gtk_label_new(_("0 module(s)")));
    gtk_label_set_xalign(priv->filter_count, 1.0f);
    gtk_label_set_ellipsize(priv->filter_count, PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(priv->filter_count, 12);
    gtk_widget_add_css_class(GTK_WIDGET(priv->filter_count), "dim-label");
    gtk_widget_set_hexpand(GTK_WIDGET(priv->filter_count), TRUE);
    gtk_widget_set_tooltip_text(refresh_sources,
                                _("Refresh the install source list"));
    gtk_widget_set_tooltip_text(refresh_remote,
                                _("Refresh modules from the selected source"));
    gtk_widget_add_css_class(test_source, "flat");
    gtk_widget_set_tooltip_text(test_source, _("Test source connection"));
    g_signal_connect(test_source, "clicked",
                     G_CALLBACK(on_test_source_clicked), self);
    g_signal_connect(refresh_sources, "clicked",
                     G_CALLBACK(on_refresh_sources_clicked), self);
    g_signal_connect(refresh_remote, "clicked",
                     G_CALLBACK(on_refresh_remote_clicked), self);
    g_signal_connect(priv->source_dropdown, "notify::selected",
                     G_CALLBACK(on_source_changed), self);
    g_signal_connect(priv->install_search, "changed",
                     G_CALLBACK(on_remote_search_changed), self);
    g_signal_connect(priv->type_filter, "notify::selected",
                     G_CALLBACK(on_filter_changed), self);
    g_signal_connect(priv->language_filter, "notify::selected",
                     G_CALLBACK(on_filter_changed), self);
    g_signal_connect(priv->status_filter, "notify::selected",
                     G_CALLBACK(on_filter_changed), self);
    g_signal_connect(priv->clear_filters_button, "clicked",
                     G_CALLBACK(on_clear_filters), self);

    gtk_box_append(GTK_BOX(source_row), GTK_WIDGET(priv->source_dropdown));
    gtk_box_append(GTK_BOX(source_row), refresh_sources);
    gtk_box_append(GTK_BOX(source_row), refresh_remote);
    gtk_box_append(GTK_BOX(source_row), test_source);
    priv->test_source_button = GTK_BUTTON(test_source);

    gtk_box_append(GTK_BOX(filter_row), GTK_WIDGET(priv->install_search));
    gtk_box_append(GTK_BOX(filter_row), GTK_WIDGET(priv->type_filter));
    gtk_box_append(GTK_BOX(filter_row), GTK_WIDGET(priv->language_filter));
    gtk_box_append(GTK_BOX(filter_row2), GTK_WIDGET(priv->status_filter));
    gtk_box_append(GTK_BOX(filter_row2), GTK_WIDGET(priv->sort_dropdown));
    gtk_box_append(GTK_BOX(filter_row2),
                   GTK_WIDGET(priv->clear_filters_button));
    gtk_box_append(GTK_BOX(filter_row2), GTK_WIDGET(priv->filter_count));

    priv->install_progress = GTK_PROGRESS_BAR(gtk_progress_bar_new());
    gtk_progress_bar_set_show_text(priv->install_progress, FALSE);
    gtk_widget_set_hexpand(GTK_WIDGET(priv->install_progress), TRUE);
    priv->install_status = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(priv->install_status, 0.0f);
    gtk_widget_add_css_class(GTK_WIDGET(priv->install_status), "dim-label");
    gtk_widget_set_visible(cancel, FALSE);
    g_signal_connect(cancel, "clicked", G_CALLBACK(gsword_library_on_cancel_install_clicked),
                     self);
    gtk_box_append(GTK_BOX(progress_row), GTK_WIDGET(priv->install_progress));
    gtk_box_append(GTK_BOX(progress_row), GTK_WIDGET(priv->install_status));
    gtk_box_append(GTK_BOX(progress_row), cancel);
    priv->cancel_button = GTK_BUTTON(cancel);
    priv->refresh_sources_button = GTK_BUTTON(refresh_sources);
    priv->refresh_source_button = GTK_BUTTON(refresh_remote);
    priv->source_row = source_row;
    priv->filter_row = filter_row;
    gtk_widget_add_css_class(back, "flat");
    gtk_widget_set_tooltip_text(back, _("Back"));
    g_signal_connect(back, "clicked",
                     G_CALLBACK(on_library_back_clicked), self);
    gtk_label_set_xalign(GTK_LABEL(page_title), 0.0f);
    gtk_widget_add_css_class(page_title, "heading");
    gtk_widget_set_hexpand(page_title, TRUE);
    gtk_box_append(GTK_BOX(header_row), back);
    gtk_box_append(GTK_BOX(header_row), page_title);
    gtk_box_append(GTK_BOX(controls), header_row);
    gtk_box_append(GTK_BOX(controls), view_row);
    gtk_box_append(GTK_BOX(controls), source_row);
    gtk_box_append(GTK_BOX(controls), filter_row);
    gtk_box_append(GTK_BOX(controls), filter_row2);
    gtk_box_append(GTK_BOX(controls), progress_row);
    {
        GtkWidget *queue_title = gtk_label_new(_("Update queue"));
        GtkWidget *queue_scroll = gtk_scrolled_window_new();

        gtk_label_set_xalign(GTK_LABEL(queue_title), 0.0f);
        gtk_widget_add_css_class(queue_title, "heading");
        priv->install_queue_list = GTK_LIST_BOX(gtk_list_box_new());
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(queue_scroll),
                                       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
        gtk_widget_set_size_request(queue_scroll, -1, 90);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(queue_scroll),
                                      GTK_WIDGET(priv->install_queue_list));
        priv->install_queue_scroll = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
        gtk_box_append(GTK_BOX(priv->install_queue_scroll), queue_title);
        gtk_box_append(GTK_BOX(priv->install_queue_scroll), queue_scroll);
        gtk_widget_set_visible(priv->install_queue_scroll, FALSE);
        gtk_box_append(GTK_BOX(controls), priv->install_queue_scroll);
    }

    priv->installed_view_button = GTK_TOGGLE_BUTTON(installed_view);
    priv->available_view_button = GTK_TOGGLE_BUTTON(available_view);
    priv->updates_view_button = GTK_TOGGLE_BUTTON(updates_view);
    priv->update_all_button = GTK_BUTTON(update_all);
    priv->retry_failed_button = GTK_BUTTON(retry_failed);
    priv->pause_queue_button = GTK_BUTTON(pause_queue);
    return controls;
}

static GtkWidget *
build_library_models(GswordLibraryPage *priv, GswordWindow *self)
{
    GtkWidget *left_scroll = gtk_scrolled_window_new();
    GtkWidget *installed_scroll = gtk_scrolled_window_new();

    priv->installed_store = g_list_store_new(gsword_module_row_get_type());
    priv->installed_filter = GTK_CUSTOM_FILTER(gtk_custom_filter_new(
        installed_module_filter, priv, NULL));
    priv->installed_filter_model = gtk_filter_list_model_new(
        G_LIST_MODEL(priv->installed_store),
        GTK_FILTER(priv->installed_filter));
    priv->module_sorter = GTK_CUSTOM_SORTER(gtk_custom_sorter_new(
        module_row_sort, priv, NULL));
    priv->installed_sort_model = gtk_sort_list_model_new(
        G_LIST_MODEL(priv->installed_filter_model),
        GTK_SORTER(g_object_ref(priv->module_sorter)));
    priv->installed_selection = gtk_single_selection_new(
        G_LIST_MODEL(priv->installed_sort_model));
    gtk_single_selection_set_autoselect(priv->installed_selection, FALSE);
    gtk_single_selection_set_can_unselect(priv->installed_selection, TRUE);
    g_signal_connect(priv->installed_selection, "notify::selected",
                     G_CALLBACK(on_installed_selection_changed), self);

    priv->remote_store = g_list_store_new(gsword_module_row_get_type());
    priv->remote_filter = GTK_CUSTOM_FILTER(gtk_custom_filter_new(
        remote_module_filter, priv, NULL));
    priv->remote_filter_model = gtk_filter_list_model_new(
        G_LIST_MODEL(priv->remote_store), GTK_FILTER(priv->remote_filter));
    priv->remote_sort_model = gtk_sort_list_model_new(
        G_LIST_MODEL(priv->remote_filter_model),
        GTK_SORTER(g_object_ref(priv->module_sorter)));
    priv->remote_selection = gtk_single_selection_new(
        G_LIST_MODEL(priv->remote_sort_model));
    gtk_single_selection_set_autoselect(priv->remote_selection, FALSE);
    gtk_single_selection_set_can_unselect(priv->remote_selection, TRUE);
    g_signal_connect(priv->remote_selection, "notify::selected",
                     G_CALLBACK(on_remote_selection_changed), self);

    {
        GtkListItemFactory *installed_factory = gtk_signal_list_item_factory_new();
        GtkListItemFactory *remote_factory = gtk_signal_list_item_factory_new();

        g_signal_connect(installed_factory, "setup",
                         G_CALLBACK(module_row_setup), self);
        g_signal_connect(installed_factory, "bind",
                         G_CALLBACK(module_row_bind), self);
        g_signal_connect(remote_factory, "setup",
                         G_CALLBACK(module_row_setup), self);
        g_signal_connect(remote_factory, "bind",
                         G_CALLBACK(module_row_bind), self);

        priv->installed_view = GTK_LIST_VIEW(gtk_list_view_new(
            GTK_SELECTION_MODEL(priv->installed_selection), installed_factory));
        priv->remote_view = GTK_LIST_VIEW(gtk_list_view_new(
            GTK_SELECTION_MODEL(priv->remote_selection), remote_factory));
        gtk_list_view_set_show_separators(priv->installed_view, TRUE);
        gtk_list_view_set_show_separators(priv->remote_view, TRUE);
    }
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(left_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    {
        GtkWidget *overlay = gtk_overlay_new();
        GtkWidget *empty = gsword_ui_dim_label(
            _("No modules match the current filters."));
        gtk_widget_set_halign(empty, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_start(empty, 12);
        gtk_widget_set_margin_end(empty, 12);
        gtk_overlay_set_child(GTK_OVERLAY(overlay),
                              GTK_WIDGET(priv->remote_view));
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), empty);
        priv->remote_empty = empty;
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(left_scroll), overlay);
    }
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(installed_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    {
        GtkWidget *overlay = gtk_overlay_new();
        GtkWidget *empty = gsword_ui_dim_label(_("No installed modules."));
        gtk_widget_set_halign(empty, GTK_ALIGN_CENTER);
        gtk_widget_set_valign(empty, GTK_ALIGN_CENTER);
        gtk_widget_set_margin_start(empty, 12);
        gtk_widget_set_margin_end(empty, 12);
        gtk_overlay_set_child(GTK_OVERLAY(overlay),
                              GTK_WIDGET(priv->installed_view));
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), empty);
        priv->installed_empty = empty;
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(installed_scroll),
                                      overlay);
    }

    priv->list_stack = GTK_STACK(gtk_stack_new());
    gtk_stack_add_named(priv->list_stack, installed_scroll, "installed");
    gtk_stack_add_named(priv->list_stack, left_scroll, "remote");
    gtk_widget_set_vexpand(GTK_WIDGET(priv->list_stack), TRUE);
    gtk_widget_set_size_request(GTK_WIDGET(priv->list_stack), 220, -1);

    priv->remote_title = GTK_LABEL(gtk_label_new(_("Select a module")));    return GTK_WIDGET(priv->list_stack);
}

static GtkWidget *
build_library_details(GswordLibraryPage *priv, GswordWindow *self)
{
    GtkWidget *right = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    GtkWidget *detail_header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *detail_back = gtk_button_new_from_icon_name(
        "go-previous-symbolic");
    GtkWidget *action_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    GtkWidget *details_scroll = gtk_scrolled_window_new();
    GtkWidget *details_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *technical_expander;
    GtkWidget *technical_label;
    GtkWidget *license_expander;
    GtkWidget *license_label;
    GtkWidget *about_expander;
    GtkWidget *about_label;
    GtkWidget *install = gtk_button_new_with_label(_("Install / Update"));
    GtkWidget *remove = gtk_button_new_with_label(_("Remove"));
    GtkWidget *unlock = gtk_button_new_with_label(_("Unlock"));
    GtkWidget *local_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *local_label = gtk_label_new(_("Install from local directory"));

    priv->remote_title = GTK_LABEL(gtk_label_new(_("Select a module")));
    gtk_label_set_xalign(priv->remote_title, 0.0f);
    gtk_widget_add_css_class(GTK_WIDGET(priv->remote_title), "title-2");
    priv->remote_description = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(priv->remote_description, 0.0f);
    gtk_label_set_wrap(priv->remote_description, TRUE);
    priv->remote_status = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(priv->remote_status, 0.0f);
    gtk_widget_add_css_class(GTK_WIDGET(priv->remote_status), "dim-label");
    priv->remote_meta = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(priv->remote_meta, 0.0f);
    gtk_label_set_wrap(priv->remote_meta, TRUE);
    priv->remote_warning = GTK_LABEL(gtk_label_new(""));
    gtk_label_set_xalign(priv->remote_warning, 0.0f);
    gtk_label_set_wrap(priv->remote_warning, TRUE);
    gtk_widget_add_css_class(GTK_WIDGET(priv->remote_warning), "warning");
    gtk_widget_set_visible(GTK_WIDGET(priv->remote_warning), FALSE);

    technical_expander = gtk_expander_new(_("Technical details"));
    technical_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(technical_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(technical_label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(technical_label), TRUE);
    gtk_widget_set_margin_start(technical_label, 12);
    gtk_expander_set_child(GTK_EXPANDER(technical_expander), technical_label);
    priv->technical_expander = GTK_EXPANDER(technical_expander);
    priv->technical_label = GTK_LABEL(technical_label);

    license_expander = gtk_expander_new(_("Copyright & license"));
    license_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(license_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(license_label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(license_label), TRUE);
    gtk_widget_set_margin_start(license_label, 12);
    gtk_expander_set_child(GTK_EXPANDER(license_expander), license_label);
    priv->license_expander = GTK_EXPANDER(license_expander);
    priv->license_label = GTK_LABEL(license_label);

    about_expander = gtk_expander_new(_("About this module"));
    about_label = gtk_label_new("");
    gtk_label_set_xalign(GTK_LABEL(about_label), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(about_label), TRUE);
    gtk_label_set_selectable(GTK_LABEL(about_label), TRUE);
    g_signal_connect(about_label, "activate-link",
                     G_CALLBACK(on_about_activate_link), priv);
    gtk_widget_set_margin_start(about_label, 12);
    gtk_expander_set_child(GTK_EXPANDER(about_expander), about_label);
    priv->about_expander = GTK_EXPANDER(about_expander);
    priv->about_label = GTK_LABEL(about_label);

    gtk_widget_set_visible(technical_expander, FALSE);
    gtk_widget_set_visible(license_expander, FALSE);
    gtk_widget_set_visible(about_expander, FALSE);
    g_signal_connect(technical_expander, "notify::expanded",
                     G_CALLBACK(on_detail_expander_expanded), priv);
    g_signal_connect(license_expander, "notify::expanded",
                     G_CALLBACK(on_detail_expander_expanded), priv);
    g_signal_connect(about_expander, "notify::expanded",
                     G_CALLBACK(on_detail_expander_expanded), priv);
    priv->details_scroll = details_scroll;
    gtk_box_append(GTK_BOX(details_box), GTK_WIDGET(priv->remote_meta));
    gtk_box_append(GTK_BOX(details_box), GTK_WIDGET(priv->remote_warning));
    gtk_box_append(GTK_BOX(details_box), technical_expander);
    gtk_box_append(GTK_BOX(details_box), license_expander);
    gtk_box_append(GTK_BOX(details_box), about_expander);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(details_scroll),
                                  details_box);

    gtk_widget_add_css_class(detail_back, "flat");
    gtk_widget_set_tooltip_text(detail_back, _("Back to modules"));
    gtk_widget_set_visible(detail_back, FALSE);
    g_signal_connect(detail_back, "clicked",
                     G_CALLBACK(on_detail_back), self);
    gtk_box_append(GTK_BOX(detail_header), detail_back);
    gtk_box_append(GTK_BOX(detail_header), GTK_WIDGET(priv->remote_title));
    gtk_widget_set_hexpand(GTK_WIDGET(priv->remote_title), TRUE);
    gtk_box_append(GTK_BOX(right), detail_header);
    gtk_box_append(GTK_BOX(right), GTK_WIDGET(priv->remote_status));
    gtk_box_append(GTK_BOX(right), GTK_WIDGET(priv->remote_description));
    gtk_widget_set_vexpand(details_scroll, TRUE);
    gtk_box_append(GTK_BOX(right), details_scroll);
    priv->install_button = GTK_BUTTON(install);
    priv->remove_button = GTK_BUTTON(remove);
    priv->unlock_button = GTK_BUTTON(unlock);
    gtk_widget_set_sensitive(install, FALSE);
    gtk_widget_set_sensitive(remove, FALSE);
    gtk_widget_set_visible(unlock, FALSE);
    g_signal_connect(install, "clicked", G_CALLBACK(gsword_library_on_install_clicked), self);
    g_signal_connect(remove, "clicked", G_CALLBACK(gsword_library_on_remove_clicked), self);
    g_signal_connect(unlock, "clicked", G_CALLBACK(on_unlock_clicked), self);
    gtk_box_append(GTK_BOX(action_row), install);
    gtk_box_append(GTK_BOX(action_row), remove);
    gtk_box_append(GTK_BOX(action_row), unlock);
    gtk_box_append(GTK_BOX(right), action_row);

    gtk_label_set_xalign(GTK_LABEL(local_label), 0.0f);
    gtk_widget_add_css_class(local_label, "heading");
    priv->local_dir_entry = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(priv->local_dir_entry,
                                   _("Local SWORD library directory"));
    priv->local_name_entry = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(priv->local_name_entry, _("Module name"));
    priv->local_install_button = GTK_BUTTON(
        gtk_button_new_with_label(_("Install local module")));
    g_signal_connect(priv->local_install_button, "clicked",
                     G_CALLBACK(on_local_install_clicked), self);
    gtk_box_append(GTK_BOX(local_box), local_label);
    {
        GtkWidget *dir_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        GtkWidget *browse = gtk_button_new_with_label(_("Browse…"));

        gtk_widget_set_hexpand(GTK_WIDGET(priv->local_dir_entry), TRUE);
        g_signal_connect(browse, "clicked",
                         G_CALLBACK(on_browse_local_dir), self);
        gtk_box_append(GTK_BOX(dir_row), GTK_WIDGET(priv->local_dir_entry));
        gtk_box_append(GTK_BOX(dir_row), browse);
        gtk_box_append(GTK_BOX(local_box), dir_row);
    }
    gtk_box_append(GTK_BOX(local_box), GTK_WIDGET(priv->local_name_entry));
    gtk_box_append(GTK_BOX(local_box),
                   GTK_WIDGET(priv->local_install_button));
    gtk_box_append(GTK_BOX(right), local_box);
    priv->local_box = local_box;

    priv->detail_back = detail_back;
    return right;
}

static GtkWidget *
build_library_split(GswordLibraryPage *priv, GswordWindow *self,
                    GtkWidget *controls, GtkWidget *right)
{
    AdwNavigationSplitView *split_view = ADW_NAVIGATION_SPLIT_VIEW(
        adw_navigation_split_view_new());
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);

    gtk_widget_set_vexpand(GTK_WIDGET(split_view), TRUE);
    adw_navigation_split_view_set_sidebar(split_view,
        adw_navigation_page_new(GTK_WIDGET(priv->list_stack), _("Modules")));
    adw_navigation_split_view_set_content(split_view,
        adw_navigation_page_new(right, _("Module details")));
    adw_navigation_split_view_set_min_sidebar_width(split_view, 200);
    adw_navigation_split_view_set_max_sidebar_width(split_view, 300);
    adw_navigation_split_view_set_sidebar_width_fraction(split_view, 0.24);
    priv->split_view = split_view;
    g_signal_connect(split_view, "notify::collapsed",
                     G_CALLBACK(on_split_collapsed_changed), self);
    gtk_widget_set_visible(GTK_WIDGET(priv->detail_back),
        adw_navigation_split_view_get_collapsed(split_view));
    gtk_box_append(GTK_BOX(box), controls);
    gtk_box_append(GTK_BOX(box), GTK_WIDGET(split_view));
    gsword_page_set_widget(GSWORD_PAGE(priv), box);
    gtk_toggle_button_set_active(priv->installed_view_button, TRUE);
    gsword_library_update_library_view(self, 0);
    return box;
}

GswordLibraryPage *
gsword_library_page_new(GswordWindow *self)
{
    GswordLibraryPage *priv = g_object_new(gsword_library_page_get_type(), NULL);
    GtkWidget *controls;
    GtkWidget *right;

    gsword_page_set_window(GSWORD_PAGE(priv), self);
    priv->manager = gsword_window_get_manager(self);
    priv->settings = gsword_window_get_settings(self);
    g_object_set_data(G_OBJECT(self), "gsword-library-page", priv);

    setup_library_installer(priv, self);
    controls = build_library_controls(priv, self);
    build_library_models(priv, self);
    right = build_library_details(priv, self);
    build_library_split(priv, self, controls, right);
    return priv;
}

GtkWidget *
gsword_library_page_widget(GswordLibraryPage *page)
{
    g_return_val_if_fail(GSWORD_IS_LIBRARY_PAGE(page), NULL);
    return gsword_page_get_widget(GSWORD_PAGE(page));
}

void
gsword_library_page_refresh_sources(GswordLibraryPage *page)
{
    if (GSWORD_IS_LIBRARY_PAGE(page))
        gsword_window_refresh_install_sources(LIBRARY_WINDOW(page));
}

void
gsword_library_page_refresh_installed(GswordLibraryPage *page)
{
    if (GSWORD_IS_LIBRARY_PAGE(page))
        gsword_library_refresh_installed_list(LIBRARY_WINDOW(page));
}

void
gsword_library_page_refresh_remote(GswordLibraryPage *page)
{
    if (GSWORD_IS_LIBRARY_PAGE(page))
        gsword_library_refresh_remote_modules(LIBRARY_WINDOW(page));
}
