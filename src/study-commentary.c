/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * study-commentary.c: commentary rendering for the study panel
 *
 * This file is part of gsword.
 */

#include "study-panel-private.h"
#include "gsword-commentary.h"
#include "window-private.h"

#include <glib/gi18n.h>
#include <string.h>

void
gsword_study_panel_update_commentary(GswordStudyPanel *panel,
                                     const gchar *commentary_key)
{
    GError *error = NULL;
    gchar *commentary_title;
    gchar *reference;

    if (panel == NULL || commentary_key == NULL)
        return;
    reference = panel->commentary_follow
              ? gsword_window_current_reference(panel->window)
              : g_strdup(commentary_key);
    commentary_title = panel->commentary_name != NULL
                     ? g_strdup_printf("%s — %s", panel->commentary_name,
                                       reference != NULL ? reference : "")
                     : g_strdup(_("Commentary"));
    if (panel->commentary_context != NULL)
        gtk_label_set_text(panel->commentary_context, commentary_title);
    g_free(reference);

    if (panel->commentary_view == NULL) {
        panel->commentary_dirty = TRUE;
    } else if (panel->commentary_module != NULL) {
        gchar *commentary = NULL;

        if (gsw_module_set_key_text(panel->commentary_module, commentary_key,
                                    &error)) {
            commentary = gsw_module_get_render_html(panel->commentary_module,
                                                    &error);
        }
        if (commentary != NULL && *commentary != '\0') {
            gchar *formatted = gsword_commentary_format_html(commentary);
            GswordReaderPage *reader = gsword_window_get_reader_page(
                panel->window);

            g_clear_pointer(&panel->pending_commentary_target, g_free);
            if (reader != NULL)
                panel->pending_commentary_target =
                    gsword_reader_page_current_osis_range(reader);
            gsword_content_view_set_module_html(panel->commentary_view,
                                                panel->commentary_name,
                                                commentary_title,
                                                formatted);
            g_free(formatted);
        } else {
            g_clear_pointer(&panel->pending_commentary_target, g_free);
            gsword_content_view_set_text(
                panel->commentary_view,
                _("No commentary for this verse."));
        }
        g_free(commentary);
        g_clear_error(&error);
    } else {
        gsword_content_view_set_text(
            panel->commentary_view,
            _("No commentary module is installed."));
    }
    g_free(commentary_title);
    if (panel->commentary_action != NULL)
        gtk_widget_set_visible(panel->commentary_action,
                               panel->commentary_module == NULL);
}

static void
apply_commentary_target(GswordStudyPanel *panel)
{
    const gchar *target = panel->pending_commentary_target;
    gchar *script;

    if (panel->commentary_view == NULL || target == NULL)
        return;
    for (const gchar *p = target; *p != '\0'; p++) {
        if (!g_ascii_isalnum(*p) && *p != '.' && *p != '-') {
            g_clear_pointer(&panel->pending_commentary_target, g_free);
            return;
        }
    }
    script = g_strdup_printf(
        "(function(){"
        "var target='%s';"
        "function parseRef(s){"
        "var parts=s.split('-');"
        "function one(x){var p=x.split('.');"
        "if(p.length<3)return null;"
        "return {book:p.slice(0,p.length-2).join('.'),"
        "chapter:parseInt(p[p.length-2],10),"
        "start:parseInt(p[p.length-1],10)};}"
        "var a=one(parts[0]);if(!a)return null;"
        "var b=one(parts[parts.length-1]);if(!b)b=a;"
        "a.end=(b===a)?a.start:b.start;return a;}"
        "var t=parseRef(target);if(!t)return;"
        "document.querySelectorAll('.commentary-section').forEach("
        "function(e){e.classList.remove('commentary-active');});"
        "var found=null;"
        "document.querySelectorAll('.commentary-ref').forEach(function(a){"
        "var h=a.getAttribute('href')||'';"
        "var i=h.indexOf('gsword://verse/');if(i<0)return;"
        "var r=parseRef(decodeURIComponent(h.substring(i+15)));"
        "if(!r)return;"
        "if(r.book!==t.book||r.chapter!==t.chapter)return;"
        "var rEnd=(r.end||r.start);"
        "if(t.start<=rEnd&&(t.end||t.start)>=r.start){"
        "var s=a.closest('.commentary-section');"
        "if(s){s.classList.add('commentary-active');"
        "if(s.tagName==='DETAILS')s.open=true;if(!found)found=s;}"
        "}});"
        "if(found)found.scrollIntoView({block:'nearest'});"
        "})()", target);
    gsword_content_view_evaluate_javascript(panel->commentary_view, script);
    g_free(script);
    g_clear_pointer(&panel->pending_commentary_target, g_free);
}

void
on_commentary_load_changed(GswordContentView *view, gboolean finished,
                           gpointer user_data)
{
    GswordStudyPanel *panel = user_data;

    (void)view;
    if (finished && panel->pending_commentary_target != NULL)
        apply_commentary_target(panel);
}
