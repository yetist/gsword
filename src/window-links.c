/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * window-links.c: route application and external links for the main window
 */

#include "window-private.h"

#include "gsword-link.h"

#include <glib/gi18n.h>
#include <string.h>

static gboolean
launch_external(GswordWindow *self, const gchar *uri)
{
    GError *error = NULL;

    if (uri == NULL || !g_app_info_launch_default_for_uri(uri, NULL, &error)) {
        gsword_window_toast(self, _("Cannot open external link"));
        g_clear_error(&error);
        return FALSE;
    }
    return TRUE;
}

static gboolean
open_verse_payload(GswordWindow *self, const gchar *payload)
{
    const gchar *dash;

    if (payload == NULL || *payload == '\0')
        return FALSE;
    dash = strchr(payload, '-');
    if (dash != NULL) {
        gchar *start = g_strndup(payload, (gsize)(dash - payload));
        gchar *end = g_strdup(dash + 1);
        const gchar *start_dot = strrchr(start, '.');
        const gchar *end_dot = strrchr(end, '.');
        gboolean opened = FALSE;

        if (start_dot != NULL && end_dot != NULL) {
            gchar *prefix = g_strndup(start,
                                      (gsize)(start_dot - start + 1));

            if (g_str_has_prefix(end, prefix)) {
                gint first = (gint)g_ascii_strtoll(start_dot + 1, NULL, 10);
                gint last = (gint)g_ascii_strtoll(end_dot + 1, NULL, 10);
                GswordReaderPage *page;

                if (first > 0 && last > 0 &&
                    gsword_window_open_reference(self, start)) {
                    page = gsword_window_get_reader_page(self);
                    if (page != NULL)
                        gsword_reader_page_select_range(page, first, last);
                    opened = TRUE;
                }
            }
            g_free(prefix);
        }
        g_free(end);
        g_free(start);
        if (opened)
            return TRUE;
    }
    return gsword_window_open_reference(self, payload);
}

gboolean
gsword_window_handle_link(GswordWindow *self, const gchar *uri,
                          GswordLinkSource source)
{
    GswordLink link;
    gboolean handled = FALSE;

    (void)source;
    g_return_val_if_fail(GSWORD_IS_WINDOW(self), FALSE);
    if (!gsword_link_parse(uri, &link))
        return FALSE;

    switch (link.type) {
    case GSWORD_LINK_TYPE_VERSE:
        handled = open_verse_payload(self, link.payload);
        break;
    case GSWORD_LINK_TYPE_STRONG: {
        GswordStudyPanel *panel = gsword_window_get_study_panel(self);

        if (panel != NULL) {
            gsword_study_panel_show_strong(panel, link.payload);
            gsword_study_panel_set_visible(panel, TRUE);
            gsword_window_show_page(self, "reader");
            handled = TRUE;
        }
        break;
    }
    case GSWORD_LINK_TYPE_LEXICON: {
        GswordStudyPanel *panel = gsword_window_get_study_panel(self);

        if (panel != NULL) {
            gsword_study_panel_lookup_lexicon(panel, link.module, link.key);
            gsword_study_panel_set_visible(panel, TRUE);
            gsword_window_show_page(self, "reader");
            handled = TRUE;
        }
        break;
    }
    case GSWORD_LINK_TYPE_COMMENTARY: {
        GswordStudyPanel *panel = gsword_window_get_study_panel(self);

        if (panel != NULL) {
            gsword_study_panel_show_commentary_for(panel, link.module,
                                                   link.key);
            gsword_study_panel_set_visible(panel, TRUE);
            gsword_window_show_page(self, "reader");
            handled = TRUE;
        }
        break;
    }
    case GSWORD_LINK_TYPE_CROSSREF: {
        GswordStudyPanel *panel = gsword_window_get_study_panel(self);

        if (panel != NULL) {
            gsword_study_panel_show_crossrefs_for(panel, link.payload);
            gsword_study_panel_set_visible(panel, TRUE);
            gsword_window_show_page(self, "reader");
            handled = TRUE;
        }
        break;
    }
    case GSWORD_LINK_TYPE_NOTE:
        gsword_window_show_page(self, "notes");
        handled = TRUE;
        break;
    case GSWORD_LINK_TYPE_MODULE:
        gsword_window_show_page(self, "library");
        handled = TRUE;
        break;
    case GSWORD_LINK_TYPE_EXTERNAL:
        handled = launch_external(self, link.payload);
        break;
    case GSWORD_LINK_TYPE_UNKNOWN:
    default:
        break;
    }

    gsword_link_clear(&link);
    return handled;
}
