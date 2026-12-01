/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-link.h: parse gsword:// links and external URLs
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_LINK_H__
#define __GSWORD_LINK_H__ 1

#include <glib.h>

G_BEGIN_DECLS

typedef enum {
    GSWORD_LINK_TYPE_UNKNOWN,
    GSWORD_LINK_TYPE_VERSE,
    GSWORD_LINK_TYPE_STRONG,
    GSWORD_LINK_TYPE_LEXICON,
    GSWORD_LINK_TYPE_COMMENTARY,
    GSWORD_LINK_TYPE_CROSSREF,
    GSWORD_LINK_TYPE_NOTE,
    GSWORD_LINK_TYPE_MODULE,
    GSWORD_LINK_TYPE_EXTERNAL
} GswordLinkType;

/**
 * GswordLink:
 * @type: parsed link type
 * @payload: decoded single-part payload, or %NULL
 * @module: decoded module name for two-part links, or %NULL
 * @key: decoded key/reference for two-part links, or %NULL
 *
 * A parsed application link. Use gsword_link_clear() to release it.
 */
typedef struct {
    GswordLinkType type;
    gchar *payload;
    gchar *module;
    gchar *key;
} GswordLink;

gboolean gsword_link_parse(const gchar *uri, GswordLink *link);
void gsword_link_clear(GswordLink *link);
const gchar *gsword_link_type_name(GswordLinkType type);

G_END_DECLS

#endif /* __GSWORD_LINK_H__ */
