/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-range.c: reader range, active verse, and highlight rendering
 */

#include "reader-page-private.h"
#include "window-private.h"

#include <glib/gi18n.h>

#include <string.h>

void
gsword_reader_page_apply_highlights(GswordReaderPage *page)
{
    GswordNotesStore *notes = gsword_window_get_notes_store(READER_WINDOW(page));
    GswModule *module = gsword_window_get_module(READER_WINDOW(page));
    GswKey *key;
    gchar *reference;
    gchar *dot;
    GString *script;

    if (page == NULL || page->html_view == NULL || notes == NULL ||
        module == NULL)
        return;
    key = gsw_module_get_key(module);
    if (gsw_key_get_kind(key) != GSW_KEY_KIND_VERSE)
        return;
    reference = gsw_verse_key_get_osis_ref((GswVerseKey *)key);
    if (reference == NULL)
        return;
    dot = strrchr(reference, '.');
    if (dot != NULL)
        *dot = '\0';

    script = g_string_new(
        "document.querySelectorAll('.gsword-verse').forEach("
        "function(e){e.classList.remove('gsword-highlight');});");
    {
        gint maximum = gsw_verse_key_get_verse_max(
            (GswVerseKey *)gsw_module_get_key(module));

        for (gint verse = 1; verse <= maximum; verse++) {
            gchar *verse_key = g_strdup_printf("%s.%d", reference, verse);

            if (gsword_notes_store_has_highlight(
                    notes, gsw_module_get_name(module), verse_key))
                g_string_append_printf(
                    script,
                    "var h%d=document.getElementById('v%d');"
                    "if(h%d)h%d.classList.add('gsword-highlight');",
                    verse, verse, verse, verse);
            g_free(verse_key);
        }
    }
    gsword_content_view_evaluate_javascript(page->html_view, script->str);
    g_string_free(script, TRUE);
    g_free(reference);
}

void
gsword_reader_page_clear_range(GswordReaderPage *page)
{
    page->range_active = FALSE;
    page->range_start = 0;
    page->range_end = 0;
    if (page->html_view != NULL)
        gsword_content_view_evaluate_javascript(
            page->html_view,
            "document.querySelectorAll('.gsword-verse').forEach("
            "function(e){e.classList.remove('gsword-range');})");
}

void
gsword_reader_page_apply_range(GswordReaderPage *page)
{
    GString *script;

    if (page == NULL || page->html_view == NULL)
        return;
    script = g_string_new(
        "document.querySelectorAll('.gsword-verse').forEach("
        "function(e){e.classList.remove('gsword-range');});");
    if (page->range_active && page->range_start > 0 &&
        page->range_end > 0) {
        gint first = MIN(page->range_start, page->range_end);
        gint last = MAX(page->range_start, page->range_end);

        for (gint verse = first; verse <= last; verse++)
            g_string_append_printf(
                script,
                "var e%d=document.getElementById('v%d');"
                "if(e%d)e%d.classList.add('gsword-range');",
                verse, verse, verse, verse);
    }
    gsword_content_view_evaluate_javascript(page->html_view, script->str);
    g_string_free(script, TRUE);
}
