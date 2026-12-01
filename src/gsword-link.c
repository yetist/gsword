/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-link.c: parse gsword:// links and external URLs
 *
 * This file is part of gsword.
 */

#include "gsword-link.h"

#include <string.h>

typedef struct {
    const gchar *prefix;
    GswordLinkType type;
    gboolean two_part;
    gboolean allow_slash;
} LinkKind;

static const LinkKind link_kinds[] = {
    { "verse/", GSWORD_LINK_TYPE_VERSE, FALSE, FALSE },
    { "strong/", GSWORD_LINK_TYPE_STRONG, FALSE, FALSE },
    { "lexicon/", GSWORD_LINK_TYPE_LEXICON, TRUE, FALSE },
    { "commentary/", GSWORD_LINK_TYPE_COMMENTARY, TRUE, FALSE },
    { "crossref/", GSWORD_LINK_TYPE_CROSSREF, FALSE, FALSE },
    { "note/", GSWORD_LINK_TYPE_NOTE, FALSE, FALSE },
    { "module/", GSWORD_LINK_TYPE_MODULE, FALSE, FALSE },
    { "external/", GSWORD_LINK_TYPE_EXTERNAL, FALSE, TRUE },
};

static gboolean
text_is_safe(const gchar *text)
{
    if (text == NULL || *text == '\0')
        return FALSE;
    if (strlen(text) > 4096)
        return FALSE;
    for (const gchar *p = text; *p != '\0'; p++) {
        if (g_ascii_iscntrl(*p) || *p == '\\')
            return FALSE;
    }
    return TRUE;
}

static gchar *
decode_segment(const gchar *segment)
{
    gchar *decoded = g_uri_unescape_string(segment, NULL);

    if (!text_is_safe(decoded)) {
        g_free(decoded);
        return NULL;
    }
    return decoded;
}

static gboolean
raw_url_is_allowed(const gchar *uri)
{
    gchar *lower;
    gboolean allowed;

    if (uri == NULL || *uri == '\0')
        return FALSE;
    lower = g_ascii_strdown(uri, -1);
    for (const gchar *p = lower; *p != '\0'; p++) {
        if (g_ascii_iscntrl(*p) || *p == '\\') {
            g_free(lower);
            return FALSE;
        }
    }
    allowed = g_str_has_prefix(lower, "http://") ||
              g_str_has_prefix(lower, "https://") ||
              g_str_has_prefix(lower, "mailto:");
    g_free(lower);
    return allowed;
}

gboolean
gsword_link_parse(const gchar *uri, GswordLink *link)
{
    const gchar *rest;

    g_return_val_if_fail(link != NULL, FALSE);
    memset(link, 0, sizeof(*link));
    if (uri == NULL || *uri == '\0')
        return FALSE;

    if (raw_url_is_allowed(uri)) {
        link->type = GSWORD_LINK_TYPE_EXTERNAL;
        link->payload = g_strdup(uri);
        return TRUE;
    }

    if (!g_str_has_prefix(uri, "gsword://"))
        return FALSE;
    rest = uri + strlen("gsword://");

    for (guint i = 0; i < G_N_ELEMENTS(link_kinds); i++) {
        const LinkKind *kind = &link_kinds[i];
        const gchar *payload;

        if (!g_str_has_prefix(rest, kind->prefix))
            continue;
        payload = rest + strlen(kind->prefix);
        if (*payload == '\0')
            return FALSE;

        link->type = kind->type;
        if (kind->two_part) {
            const gchar *slash = strchr(payload, '/');
            gchar *module_part;

            if (slash == NULL || slash == payload || slash[1] == '\0') {
                gsword_link_clear(link);
                return FALSE;
            }
            module_part = g_strndup(payload, (gsize)(slash - payload));
            link->module = decode_segment(module_part);
            g_free(module_part);
            link->key = decode_segment(slash + 1);
            if (link->module == NULL || link->key == NULL) {
                gsword_link_clear(link);
                return FALSE;
            }
        } else {
            if (!kind->allow_slash && strchr(payload, '/') != NULL)
                return FALSE;
            link->payload = decode_segment(payload);
            if (link->payload == NULL) {
                gsword_link_clear(link);
                return FALSE;
            }
            if (kind->type == GSWORD_LINK_TYPE_EXTERNAL &&
                !raw_url_is_allowed(link->payload)) {
                gsword_link_clear(link);
                return FALSE;
            }
        }
        return TRUE;
    }

    return FALSE;
}

void
gsword_link_clear(GswordLink *link)
{
    if (link == NULL)
        return;
    g_clear_pointer(&link->payload, g_free);
    g_clear_pointer(&link->module, g_free);
    g_clear_pointer(&link->key, g_free);
    link->type = GSWORD_LINK_TYPE_UNKNOWN;
}

const gchar *
gsword_link_type_name(GswordLinkType type)
{
    switch (type) {
    case GSWORD_LINK_TYPE_VERSE:
        return "verse";
    case GSWORD_LINK_TYPE_STRONG:
        return "strong";
    case GSWORD_LINK_TYPE_LEXICON:
        return "lexicon";
    case GSWORD_LINK_TYPE_COMMENTARY:
        return "commentary";
    case GSWORD_LINK_TYPE_CROSSREF:
        return "crossref";
    case GSWORD_LINK_TYPE_NOTE:
        return "note";
    case GSWORD_LINK_TYPE_MODULE:
        return "module";
    case GSWORD_LINK_TYPE_EXTERNAL:
        return "external";
    case GSWORD_LINK_TYPE_UNKNOWN:
    default:
        return "unknown";
    }
}
