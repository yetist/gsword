/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-link.c: application link parser tests
 */

#include "gsword-link.h"

#include <glib.h>
#include <string.h>

static void
test_link_single_payload(void)
{
    GswordLink link;

    g_assert_true(gsword_link_parse("gsword://verse/John.3.16", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_VERSE);
    g_assert_cmpstr(link.payload, ==, "John.3.16");
    g_assert_null(link.module);
    g_assert_null(link.key);
    gsword_link_clear(&link);

    g_assert_true(gsword_link_parse("gsword://strong/G1063", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_STRONG);
    g_assert_cmpstr(link.payload, ==, "G1063");
    gsword_link_clear(&link);

    g_assert_true(gsword_link_parse("gsword://note/42", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_NOTE);
    g_assert_cmpstr(link.payload, ==, "42");
    gsword_link_clear(&link);
}

static void
test_link_two_part(void)
{
    GswordLink link;

    g_assert_true(gsword_link_parse(
        "gsword://lexicon/ChisStrongsGreek/26", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_LEXICON);
    g_assert_cmpstr(link.module, ==, "ChisStrongsGreek");
    g_assert_cmpstr(link.key, ==, "26");
    gsword_link_clear(&link);

    g_assert_true(gsword_link_parse(
        "gsword://commentary/My%20Commentary/John.3.16", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_COMMENTARY);
    g_assert_cmpstr(link.module, ==, "My Commentary");
    g_assert_cmpstr(link.key, ==, "John.3.16");
    gsword_link_clear(&link);
}

static void
test_link_external(void)
{
    GswordLink link;

    g_assert_true(gsword_link_parse("https://example.com/a?b=1", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_EXTERNAL);
    g_assert_cmpstr(link.payload, ==, "https://example.com/a?b=1");
    gsword_link_clear(&link);

    g_assert_true(gsword_link_parse(
        "gsword://external/https%3A%2F%2Fexample.com%2Fa%3Fb%3D1", &link));
    g_assert_cmpint(link.type, ==, GSWORD_LINK_TYPE_EXTERNAL);
    g_assert_cmpstr(link.payload, ==, "https://example.com/a?b=1");
    gsword_link_clear(&link);

    g_assert_false(gsword_link_parse(
        "gsword://external/javascript%3Aalert%281%29", &link));
    g_assert_false(gsword_link_parse(
        "gsword://external/file%3A%2F%2F%2Fetc%2Fpasswd", &link));
}

static void
test_link_rejects(void)
{
    GswordLink link;

    g_assert_false(gsword_link_parse(NULL, &link));
    g_assert_false(gsword_link_parse("", &link));
    g_assert_false(gsword_link_parse("javascript:alert(1)", &link));
    g_assert_false(gsword_link_parse("gsword://unknown/value", &link));
    g_assert_false(gsword_link_parse("gsword://verse/", &link));
    g_assert_false(gsword_link_parse("gsword://lexicon/onlyonepart", &link));
    g_assert_false(gsword_link_parse("gsword://module/name/path", &link));
    g_assert_false(gsword_link_parse("gsword://verse/%0A", &link));
    g_assert_false(gsword_link_parse("gsword://verse/a%5Cb", &link));
}

static void
test_link_type_names(void)
{
    g_assert_cmpstr(gsword_link_type_name(GSWORD_LINK_TYPE_VERSE), ==,
                    "verse");
    g_assert_cmpstr(gsword_link_type_name(GSWORD_LINK_TYPE_STRONG), ==,
                    "strong");
    g_assert_cmpstr(gsword_link_type_name(GSWORD_LINK_TYPE_UNKNOWN), ==,
                    "unknown");
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/link/single", test_link_single_payload);
    g_test_add_func("/link/two-part", test_link_two_part);
    g_test_add_func("/link/external", test_link_external);
    g_test_add_func("/link/rejects", test_link_rejects);
    g_test_add_func("/link/type-names", test_link_type_names);

    return g_test_run();
}
