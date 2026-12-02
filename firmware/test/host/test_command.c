/* Testes do módulo command (spec 004: specs/features/004-manual-feed.md). */
#include <string.h>

#include "command.h"
#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

static bool parse(const char *json, feed_command_t *out)
{
    return command_parse_json(json, strlen(json), out);
}

/* AC-FEED-16 */
static void test_AC_FEED_16_parses_feed_command(void)
{
    feed_command_t cmd = {0};
    TEST_ASSERT_TRUE(parse("{\"commands\":[{\"id\":7,\"type\":\"feed\",\"portion_grams\":30,"
                           "\"expires_at\":\"2026-12-01T12:02:00+00:00\"}]}", &cmd));
    TEST_ASSERT_EQUAL_INT32(7, cmd.id);
    TEST_ASSERT_EQUAL_UINT16(30, cmd.portion_grams);
}

/* AC-FEED-17 */
static void test_AC_FEED_17_nothing_to_execute_on_empty_or_invalid(void)
{
    const char *cases[] = {
        "{\"commands\":[]}",
        "{\"commands\":[{\"id\":7,\"type\":\"feed\"",              /* JSON cortado */
        "{\"data\":[]}",                                           /* sem a chave */
        "{\"commands\":[{\"id\":7,\"type\":\"reboot\"}]}",          /* tipo desconhecido */
        "{\"commands\":[{\"type\":\"feed\",\"portion_grams\":30}]}", /* sem id */
        "{\"commands\":[{\"id\":0,\"type\":\"feed\"}]}",            /* id inválido */
        "",
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        feed_command_t cmd = {0};
        TEST_ASSERT_FALSE_MESSAGE(parse(cases[i], &cmd), cases[i]);
    }
}

/* AC-FEED-18 */
static void test_AC_FEED_18_same_command_is_not_executed_twice(void)
{
    command_history_t h = {0};
    TEST_ASSERT_FALSE(command_already_done(&h, 7));
    command_mark_done(&h, 7);   /* executou; a confirmação falhou */
    TEST_ASSERT_TRUE(command_already_done(&h, 7));   /* o 7 voltou: só reconfirma */
}

/* AC-FEED-19 */
static void test_AC_FEED_19_next_command_is_executed(void)
{
    command_history_t h = {0};
    command_mark_done(&h, 7);
    TEST_ASSERT_FALSE(command_already_done(&h, 8));
}

/* AC-FEED-18: o histórico guarda os últimos COMMAND_HISTORY_MAX ids. */
static void test_AC_FEED_18_history_keeps_last_ids(void)
{
    command_history_t h = {0};
    for (int32_t id = 1; id <= COMMAND_HISTORY_MAX + 2; id++) {
        command_mark_done(&h, id);
    }
    TEST_ASSERT_TRUE(command_already_done(&h, COMMAND_HISTORY_MAX + 2));
    TEST_ASSERT_TRUE(command_already_done(&h, 3));
    TEST_ASSERT_FALSE(command_already_done(&h, 1));   /* o mais antigo saiu */
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_AC_FEED_16_parses_feed_command);
    RUN_TEST(test_AC_FEED_17_nothing_to_execute_on_empty_or_invalid);
    RUN_TEST(test_AC_FEED_18_same_command_is_not_executed_twice);
    RUN_TEST(test_AC_FEED_18_history_keeps_last_ids);
    RUN_TEST(test_AC_FEED_19_next_command_is_executed);
    return UNITY_END();
}
