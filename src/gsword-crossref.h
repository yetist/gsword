/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-crossref.h: scripture cross-reference parsing
 *
 * This file is part of gsword.
 */

#ifndef GSWORD_CROSSREF_H
#define GSWORD_CROSSREF_H 1

#include <gsword/gsword.h>
#include <glib.h>

G_BEGIN_DECLS

typedef struct {
    gchar *display;
    gchar *osis;
} GswordCrossref;

GPtrArray *gsword_crossref_collect(GswModule *module, GError **error);
gchar *gsword_crossref_preview_text(GswModule *module,
                                    const gchar *reference);
void gsword_crossref_free(gpointer data);

G_END_DECLS

#endif /* GSWORD_CROSSREF_H */
