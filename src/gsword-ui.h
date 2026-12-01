/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-ui.h: small shared GTK widget helpers
 *
 * This file is part of gsword.
 */

#ifndef GSWORD_UI_H
#define GSWORD_UI_H 1

#include <gtk/gtk.h>

G_BEGIN_DECLS

GtkWidget *gsword_ui_flat_icon_button(const gchar *icon,
                                      const gchar *tooltip);
GtkWidget *gsword_ui_dim_label(const gchar *text);
GtkWidget *gsword_ui_heading_label(const gchar *text);
void gsword_ui_set_margins(GtkWidget *widget, gint top, gint bottom,
                           gint start, gint end);

G_END_DECLS

#endif /* GSWORD_UI_H */
