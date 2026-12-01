/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-crossref.c: in-reader cross-reference popover
 *
 * This file is part of gsword.
 */

#include "reader-page-private.h"
#include "gsword-crossref.h"
#include "gsword-reference-parser.h"
#include "gsword-ui.h"
#include "window-private.h"

#include <glib/gi18n.h>

static void
open_crossref_target(GswordReaderPage *page, const gchar *reference)
{
    GswordReference parsed;
    GswordReaderPage *reader;
    GswModule *module;
    GswModuleInfo *info;
    const gchar *locale;
    const gchar *versification;
    gboolean parsed_ok;

    if (page == NULL || reference == NULL || *reference == '\0')
        return;
    module = gsword_window_get_module(READER_WINDOW(page));
    info = module != NULL ? gsw_module_get_info(module) : NULL;
    locale = info != NULL ? gsw_module_info_get_language(info) : NULL;
    versification = info != NULL
                  ? gsw_module_info_get_versification(info) : NULL;
    if (locale == NULL || *locale == '\0')
        locale = "en";
    memset(&parsed, 0, sizeof(parsed));
    parsed_ok = gsword_reference_parse(reference, locale, versification,
                                       &parsed, NULL);
    if (!gsword_window_open_reference(READER_WINDOW(page), reference)) {
        if (parsed_ok)
            gsword_reference_clear(&parsed);
        return;
    }
    if (parsed_ok && parsed.verse_end > parsed.verse) {
        reader = gsword_window_get_reader_page(READER_WINDOW(page));
        if (reader != NULL)
            gsword_reader_page_select_range(reader, parsed.verse,
                                            parsed.verse_end);
    }
    if (parsed_ok)
        gsword_reference_clear(&parsed);
}

static void
ensure_preview_module(GswordReaderPage *page, GswModule *module)
{
    GswManager *manager;
    const gchar *name;

    if (module == NULL)
        return;
    name = gsw_module_get_name(module);
    if (g_strcmp0(page->crossref_preview_name, name) == 0 &&
        page->crossref_preview_module != NULL)
        return;
    g_clear_object(&page->crossref_preview_module);
    g_free(page->crossref_preview_name);
    page->crossref_preview_name = g_strdup(name);
    manager = gsword_window_get_manager(READER_WINDOW(page));
    if (manager != NULL && name != NULL)
        page->crossref_preview_module = gsw_manager_create_module(manager,
                                                                  name);
}

static void
on_crossref_selected(GtkListBox *list, GtkListBoxRow *row,
                     gpointer user_data)
{
    GswordReaderPage *page = user_data;
    const gchar *reference;

    (void)list;
    if (page->crossref_open_button != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(page->crossref_open_button),
                                 row != NULL);
    if (row == NULL || page->crossref_preview == NULL) {
        if (page->crossref_preview != NULL)
            gtk_label_set_text(page->crossref_preview, "");
        return;
    }
    reference = g_object_get_data(G_OBJECT(row), "crossref-display");
    if (reference == NULL) {
        gtk_label_set_text(page->crossref_preview, "");
        return;
    }
    {
        gchar *text = gsword_crossref_preview_text(
            page->crossref_preview_module, reference);
        gchar *display;

        if (text == NULL || *text == '\0')
            display = g_strdup_printf("%s\n%s", reference,
                                      _("No verse text for this reference."));
        else
            display = g_strdup_printf("%s\n%s", reference, text);
        gtk_label_set_text(page->crossref_preview, display);
        g_free(display);
        g_free(text);
    }
}

static void
on_crossref_activated(GtkListBox *list, GtkListBoxRow *row,
                      gpointer user_data)
{
    GswordReaderPage *page = user_data;
    const gchar *reference;

    (void)list;
    if (row == NULL)
        return;
    reference = g_object_get_data(G_OBJECT(row), "crossref-display");
    if (reference == NULL)
        return;
    gtk_popover_popdown(page->crossref_menu);
    open_crossref_target(page, reference);
}

static void
on_crossref_open_clicked(GtkButton *button, gpointer user_data)
{
    GswordReaderPage *page = user_data;
    GtkListBoxRow *row;
    const gchar *reference;

    (void)button;
    row = gtk_list_box_get_selected_row(page->crossref_list);
    if (row == NULL)
        return;
    reference = g_object_get_data(G_OBJECT(row), "crossref-display");
    if (reference == NULL)
        return;
    gtk_popover_popdown(page->crossref_menu);
    open_crossref_target(page, reference);
}

static gboolean
popup_crossref_idle(gpointer data)
{
    GswordReaderPage *page = data;
    GdkRectangle rect;

    page->crossref_idle = 0;
    rect.x = page->crossref_x;
    rect.y = page->crossref_y;
    rect.width = 1;
    rect.height = 1;
    gtk_popover_set_pointing_to(page->crossref_menu, &rect);
    gtk_popover_popup(page->crossref_menu);
    return G_SOURCE_REMOVE;
}

void
gsword_reader_page_show_crossref_menu(GswordReaderPage *page, gdouble x,
                                      gdouble y)
{
    GswModule *module;
    GPtrArray *items;
    GtkWidget *child;
    GtkWidget *widget;
    gint width;
    gint height;

    if (page == NULL || page->crossref_menu == NULL ||
        page->crossref_list == NULL)
        return;
    module = gsword_window_get_module(READER_WINDOW(page));
    items = gsword_crossref_collect(module, NULL);
    while ((child = gtk_widget_get_first_child(
                GTK_WIDGET(page->crossref_list))) != NULL)
        gtk_list_box_remove(page->crossref_list, child);
    if (items == NULL || items->len == 0) {
        g_clear_pointer(&items, g_ptr_array_unref);
        return;
    }
    ensure_preview_module(page, module);
    for (guint i = 0; i < items->len; i++) {
        GswordCrossref *item = g_ptr_array_index(items, i);
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label = gsword_ui_dim_label(item->display);

        gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        g_object_set_data_full(G_OBJECT(row), "crossref-display",
                               g_strdup(item->display), g_free);
        gtk_list_box_append(page->crossref_list, row);
    }
    if (page->crossref_preview != NULL)
        gtk_label_set_text(page->crossref_preview, "");
    if (page->crossref_open_button != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(page->crossref_open_button),
                                 FALSE);
    {
        GtkListBoxRow *first = gtk_list_box_get_row_at_index(
            page->crossref_list, 0);

        if (first != NULL)
            gtk_list_box_select_row(page->crossref_list, first);
    }
    if (page->crossref_title != NULL) {
        gchar *title = g_strdup_printf(_("Cross-references (%u)"),
                                       items->len);

        gtk_label_set_text(page->crossref_title, title);
        g_free(title);
    }
    g_ptr_array_unref(items);

    widget = gsword_content_view_get_widget(page->html_view);
    width = widget != NULL ? gtk_widget_get_width(widget) : 0;
    height = widget != NULL ? gtk_widget_get_height(widget) : 0;
    if (width <= 0 || height <= 0) {
        x = 0;
        y = 0;
    } else {
        x = CLAMP(x, 0, width - 1);
        y = CLAMP(y, 0, height - 1);
    }
    page->crossref_x = (gint)x;
    page->crossref_y = (gint)y;
    if (page->crossref_idle != 0)
        g_source_remove(page->crossref_idle);
    page->crossref_idle = g_timeout_add(150, popup_crossref_idle, page);
}

void
gsword_reader_page_build_crossref_menu(GswordReaderPage *page)
{
    GtkWidget *popover = gtk_popover_new();
    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    GtkWidget *scroll = gtk_scrolled_window_new();
    GtkWidget *title = gtk_label_new(_("Cross-references"));
    GtkWidget *preview = gtk_label_new("");
    GtkWidget *open_button = gtk_button_new_with_label(_("Open reference"));

    gtk_widget_add_css_class(title, "heading");
    gtk_label_set_xalign(GTK_LABEL(title), 0.0f);
    gtk_label_set_xalign(GTK_LABEL(preview), 0.0f);
    gtk_label_set_wrap(GTK_LABEL(preview), TRUE);
    gtk_label_set_lines(GTK_LABEL(preview), 6);
    gtk_label_set_max_width_chars(GTK_LABEL(preview), 34);
    gtk_label_set_ellipsize(GTK_LABEL(preview), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(preview, "dim-label");
    gtk_widget_add_css_class(open_button, "suggested-action");
    gtk_widget_set_halign(open_button, GTK_ALIGN_END);
    gtk_widget_set_sensitive(open_button, FALSE);
    g_signal_connect(open_button, "clicked",
                     G_CALLBACK(on_crossref_open_clicked), page);
    gsword_ui_set_margins(box, 8, 8, 8, 8);
    gtk_widget_set_size_request(GTK_WIDGET(popover), 360, -1);

    page->crossref_list = GTK_LIST_BOX(gtk_list_box_new());
    gtk_list_box_set_activate_on_single_click(page->crossref_list, FALSE);
    g_signal_connect(page->crossref_list, "row-selected",
                     G_CALLBACK(on_crossref_selected), page);
    g_signal_connect(page->crossref_list, "row-activated",
                     G_CALLBACK(on_crossref_activated), page);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),
                                  GTK_WIDGET(page->crossref_list));
    gtk_widget_set_size_request(scroll, 280, 120);
    gtk_widget_set_size_request(preview, 280, -1);
    gtk_box_append(GTK_BOX(box), title);
    gtk_box_append(GTK_BOX(box), preview);
    gtk_box_append(GTK_BOX(box), scroll);
    gtk_box_append(GTK_BOX(box), open_button);
    gtk_popover_set_child(GTK_POPOVER(popover), box);
    gtk_popover_set_autohide(GTK_POPOVER(popover), FALSE);
    gtk_popover_set_has_arrow(GTK_POPOVER(popover), TRUE);
    page->crossref_title = GTK_LABEL(title);
    page->crossref_preview = GTK_LABEL(preview);
    page->crossref_open_button = GTK_BUTTON(open_button);
    page->crossref_menu = GTK_POPOVER(popover);
}
