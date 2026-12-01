/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-strong.c: Strong's tag parsing and candidate tests
 */

#include "gsword-strong.h"

#include <glib.h>
#include <string.h>

static void
test_strong_parse(void)
{
    GswordStrongTag tag;

    g_assert_true(gsword_strong_tag_parse("G1063", &tag));
    g_assert_cmpint(tag.language, ==, GSWORD_STRONG_LANGUAGE_GREEK);
    g_assert_cmpstr(tag.number, ==, "1063");
    g_assert_cmpstr(tag.canonical, ==, "G1063");
    g_assert_cmpstr(tag.original, ==, "G1063");
    gsword_strong_tag_clear(&tag);

    g_assert_true(gsword_strong_tag_parse("{H0430}", &tag));
    g_assert_cmpint(tag.language, ==, GSWORD_STRONG_LANGUAGE_HEBREW);
    g_assert_cmpstr(tag.number, ==, "430");
    g_assert_cmpstr(tag.canonical, ==, "H430");
    g_assert_cmpstr(tag.original, ==, "H0430");
    gsword_strong_tag_clear(&tag);

    g_assert_true(gsword_strong_tag_parse("strong:G0026", &tag));
    g_assert_cmpint(tag.language, ==, GSWORD_STRONG_LANGUAGE_GREEK);
    g_assert_cmpstr(tag.number, ==, "26");
    g_assert_cmpstr(tag.canonical, ==, "G26");
    g_assert_cmpstr(tag.original, ==, "G0026");
    gsword_strong_tag_clear(&tag);

    g_assert_true(gsword_strong_tag_parse("430", &tag));
    g_assert_cmpint(tag.language, ==, GSWORD_STRONG_LANGUAGE_UNKNOWN);
    g_assert_cmpstr(tag.canonical, ==, "430");
    gsword_strong_tag_clear(&tag);

    g_assert_false(gsword_strong_tag_parse("", &tag));
    g_assert_false(gsword_strong_tag_parse("strong:", &tag));
    g_assert_false(gsword_strong_tag_parse("G", &tag));
    g_assert_false(gsword_strong_tag_parse("agape", &tag));
    g_assert_false(gsword_strong_tag_parse("G0", &tag));
}

static gboolean
candidates_contain(GPtrArray *candidates, const gchar *value,
                   guint *position)
{
    for (guint i = 0; i < candidates->len; i++) {
        if (g_strcmp0(g_ptr_array_index(candidates, i), value) == 0) {
            if (position != NULL)
                *position = i;
            return TRUE;
        }
    }
    return FALSE;
}

static void
test_strong_candidates(void)
{
    GswordStrongTag tag;
    GPtrArray *candidates;
    guint numeric_pos = 0;
    guint prefixed_pos = 0;
    guint padded_pos = 0;

    g_assert_true(gsword_strong_tag_parse("G0026", &tag));

    candidates = gsword_strong_tag_candidates(
        &tag, GSWORD_STRONG_KEY_STYLE_NUMERIC);
    g_assert_true(candidates_contain(candidates, "26", &numeric_pos));
    g_assert_true(candidates_contain(candidates, "G26", &prefixed_pos));
    g_assert_true(candidates_contain(candidates, "0026", &padded_pos));
    g_assert_true(candidates_contain(candidates, "00026", NULL));
    g_assert_cmpuint(numeric_pos, <, prefixed_pos);
    g_assert_cmpuint(numeric_pos, <, padded_pos);
    g_ptr_array_unref(candidates);

    candidates = gsword_strong_tag_candidates(
        &tag, GSWORD_STRONG_KEY_STYLE_PREFIXED);
    g_assert_true(candidates_contain(candidates, "G26", &prefixed_pos));
    g_assert_true(candidates_contain(candidates, "26", &numeric_pos));
    g_assert_cmpuint(prefixed_pos, <, numeric_pos);
    g_ptr_array_unref(candidates);

    gsword_strong_tag_clear(&tag);

    g_assert_true(gsword_strong_tag_parse("H430", &tag));
    candidates = gsword_strong_tag_candidates(
        &tag, GSWORD_STRONG_KEY_STYLE_NUMERIC);
    g_assert_true(candidates_contain(candidates, "430", NULL));
    g_assert_true(candidates_contain(candidates, "H430", NULL));
    g_assert_true(candidates_contain(candidates, "0430", NULL));
    g_assert_false(candidates_contain(candidates, "G430", NULL));
    g_ptr_array_unref(candidates);
    gsword_strong_tag_clear(&tag);
}

static void
test_strong_languages(void)
{
    g_assert_cmpstr(gsword_strong_language_name(
                        GSWORD_STRONG_LANGUAGE_GREEK), ==, "Greek");
    g_assert_cmpstr(gsword_strong_language_name(
                        GSWORD_STRONG_LANGUAGE_HEBREW), ==, "Hebrew");
    g_assert_cmpstr(gsword_strong_language_name(
                        GSWORD_STRONG_LANGUAGE_UNKNOWN), ==, "unknown");
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/strong/parse", test_strong_parse);
    g_test_add_func("/strong/candidates", test_strong_candidates);
    g_test_add_func("/strong/languages", test_strong_languages);

    return g_test_run();
}
