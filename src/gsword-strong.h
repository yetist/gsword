/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-strong.h: Strong's tag parsing and lexicon key candidates
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_STRONG_H__
#define __GSWORD_STRONG_H__ 1

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
    GSWORD_STRONG_LANGUAGE_UNKNOWN = 0,
    GSWORD_STRONG_LANGUAGE_GREEK = 1 << 0,
    GSWORD_STRONG_LANGUAGE_HEBREW = 1 << 1
} GswordStrongLanguage;

typedef enum {
    GSWORD_STRONG_KEY_STYLE_UNKNOWN,
    GSWORD_STRONG_KEY_STYLE_NUMERIC,
    GSWORD_STRONG_KEY_STYLE_PREFIXED
} GswordStrongKeyStyle;

typedef struct {
    GswordStrongLanguage language;
    gchar *original;
    gchar *canonical;
    gchar *number;
} GswordStrongTag;

gboolean gsword_strong_tag_parse(const gchar *text, GswordStrongTag *tag);
void gsword_strong_tag_clear(GswordStrongTag *tag);
GPtrArray *gsword_strong_tag_candidates(const GswordStrongTag *tag,
                                        GswordStrongKeyStyle style);
const gchar *gsword_strong_language_name(GswordStrongLanguage language);

G_END_DECLS

#endif /* __GSWORD_STRONG_H__ */
