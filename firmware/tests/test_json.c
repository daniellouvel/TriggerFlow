#include "tf_json.h"
#include "test_util.h"
#include <stdio.h>
#include <string.h>

void test_json(TestResult *r) {
    printf("test_json\n");

    {
        const char *js = "{\"a\":1,\"b\":\"hello\",\"c\":[1,2,3],\"d\":{\"x\":true}}";
        tf_json_token_t toks[32];
        int n = tf_json_parse(js, strlen(js), toks, 32);
        TF_CHECK(r, n > 0);
        TF_CHECK(r, toks[0].type == TF_JSON_OBJECT);
        TF_CHECK(r, toks[0].size == 4);

        int a = tf_json_object_get(js, toks, 0, "a");
        TF_CHECK(r, a >= 0 && tf_json_number(js, &toks[a]) == 1.0);

        int b = tf_json_object_get(js, toks, 0, "b");
        char buf[16];
        TF_CHECK(r, b >= 0 && tf_json_streq(js, &toks[b], "hello"));
        TF_CHECK(r, tf_json_string(js, &toks[b], buf, sizeof(buf)) == 5 && strcmp(buf, "hello") == 0);

        int c = tf_json_object_get(js, toks, 0, "c");
        TF_CHECK(r, c >= 0 && toks[c].type == TF_JSON_ARRAY && toks[c].size == 3);
        int c1 = tf_json_array_get(toks, c, 1);
        TF_CHECK(r, c1 >= 0 && tf_json_number(js, &toks[c1]) == 2.0);

        int d = tf_json_object_get(js, toks, 0, "d");
        TF_CHECK(r, d >= 0 && toks[d].type == TF_JSON_OBJECT);
        int x = tf_json_object_get(js, toks, d, "x");
        TF_CHECK(r, x >= 0 && tf_json_streq(js, &toks[x], "true") == false); /* it's a PRIMITIVE, not a STRING */
        TF_CHECK(r, toks[x].type == TF_JSON_PRIMITIVE);

        int missing = tf_json_object_get(js, toks, 0, "nope");
        TF_CHECK(r, missing == -1);
    }

    {
        /* String escapes decode correctly (used for names/free-text fields). */
        const char *js = "{\"s\":\"line1\\nline2 \\\"quoted\\\"\"}";
        tf_json_token_t toks[8];
        int n = tf_json_parse(js, strlen(js), toks, 8);
        TF_CHECK(r, n > 0);
        int s = tf_json_object_get(js, toks, 0, "s");
        char buf[64];
        size_t len = tf_json_string(js, &toks[s], buf, sizeof(buf));
        TF_CHECK(r, len == strlen("line1\nline2 \"quoted\""));
        TF_CHECK(r, strcmp(buf, "line1\nline2 \"quoted\"") == 0);
    }

    {
        /* Negative/decimal numbers, and running out of token slots. */
        const char *js = "[-8.25, 100, 0]";
        tf_json_token_t toks[8];
        int n = tf_json_parse(js, strlen(js), toks, 8);
        TF_CHECK(r, n > 0);
        int e0 = tf_json_array_get(toks, 0, 0);
        TF_CHECK(r, tf_json_number(js, &toks[e0]) == -8.25);

        tf_json_token_t tiny[2];
        int rc = tf_json_parse(js, strlen(js), tiny, 2);
        TF_CHECK(r, rc == -2); /* not enough slots for a 4-element tree */
    }

    {
        /* Malformed input is rejected, not silently misparsed. */
        tf_json_token_t toks[8];
        TF_CHECK(r, tf_json_parse("{\"a\":}", 6, toks, 8) < 0);
        TF_CHECK(r, tf_json_parse("{\"a\":1", 6, toks, 8) < 0);
    }
}
