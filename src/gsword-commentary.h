/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-commentary.h: convert OSIS commentary milestones to linked sections
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_COMMENTARY_H__
#define __GSWORD_COMMENTARY_H__ 1

#include <glib.h>

G_BEGIN_DECLS

/**
 * gsword_commentary_format_html:
 * @html: rendered commentary HTML, possibly containing OSIS milestone divs
 *
 * Converts `sID`/`eID` section milestones into ordinary HTML section wrappers
 * and adds a `gsword://verse/...` reference link from `annotateRef`. Paragraph
 * milestones are removed. Unknown or malformed milestones are dropped rather
 * than passed to the sanitizer.
 *
 * Returns: (transfer full): transformed HTML, or an empty string
 */
gchar *gsword_commentary_format_html(const gchar *html);

G_END_DECLS

#endif /* __GSWORD_COMMENTARY_H__ */
