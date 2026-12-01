/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-ui.c: small shared GTK widget helpers
 *
 * This file is part of gsword.
 */

#include "gsword-ui.h"

GtkWidget *
gsword_ui_flat_icon_button(const gchar *icon, const gchar *tooltip)
{
    GtkWidget *button = gtk_button_new_from_icon_name(icon);

    gtk_widget_add_css_class(button, "flat");
    if (tooltip != NULL)
        gtk_widget_set_tooltip_text(button, tooltip);
    return button;
}

GtkWidget *
gsword_ui_dim_label(const gchar *text)
{
    GtkWidget *label = gtk_label_new(text);

    gtk_widget_add_css_class(label, "dim-label");
    return label;
}

GtkWidget *
gsword_ui_heading_label(const gchar *text)
{
    GtkWidget *label = gtk_label_new(text);

    gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
    gtk_widget_add_css_class(label, "heading");
    return label;
}

void
gsword_ui_set_margins(GtkWidget *widget, gint top, gint bottom, gint start,
                      gint end)
{
    gtk_widget_set_margin_top(widget, top);
    gtk_widget_set_margin_bottom(widget, bottom);
    gtk_widget_set_margin_start(widget, start);
    gtk_widget_set_margin_end(widget, end);
}
