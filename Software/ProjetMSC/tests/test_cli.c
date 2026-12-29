#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cli/cli_line_editor.h"

typedef struct {
  char   buf[2048];
  size_t len;
} sink_t;

static void sink_write(void *ctx, const char *data, size_t len)
{
  sink_t *s = (sink_t *)ctx;
  assert((s->len + len) < sizeof(s->buf));
  memcpy(s->buf + s->len, data, len);
  s->len += len;
  s->buf[s->len] = '\0';
}

static void sink_reset(sink_t *s)
{
  s->len = 0U;
  s->buf[0] = '\0';
}

static bool feed_str(cli_line_editor_t *ed, const char *s, char *out, size_t out_size)
{
  bool ready = false;
  for (size_t i = 0U; s[i] != '\0'; i++)
  {
    if (cli_editor_feed_byte(ed, (uint8_t)s[i], out, out_size))
    {
      ready = true;
    }
  }
  return ready;
}

static void test_echo_and_enter(void)
{
  sink_t sink;
  sink_reset(&sink);
  cli_line_editor_t ed;
  cli_editor_init(&ed, "> ", sink_write, &sink);

  cli_editor_print_prompt(&ed);
  assert(strcmp(sink.buf, "> ") == 0);

  /* Printable echo + CR validation */
  char out[CLI_LINE_MAX];
  sink_reset(&sink);
  assert(!feed_str(&ed, "status", out, sizeof(out)));
  assert(strcmp(sink.buf, "status") == 0);

  assert(cli_editor_feed_byte(&ed, (uint8_t)'\r', out, sizeof(out)));
  assert(strcmp(out, "status") == 0);
  assert(strcmp(sink.buf, "status\r\n") == 0);

  /* Trailing LF right after CR must be ignored (no double prompt) */
  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, (uint8_t)'\n', out, sizeof(out)));
  assert(sink.len == 0U);

  /* Standalone LF must still trigger Enter */
  cli_editor_print_prompt(&ed);
  sink_reset(&sink);
  assert(feed_str(&ed, "tmc\n", out, sizeof(out)));
  assert(strcmp(out, "tmc") == 0);
  assert(strcmp(sink.buf, "tmc\r\n") == 0);

  /* Blank / whitespace-only lines must not return true and must reprint prompt */
  sink_reset(&sink);
  assert(!feed_str(&ed, "   \t\r", out, sizeof(out)));
  assert(strcmp(sink.buf, "   \r\n> ") == 0);

  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, (uint8_t)'\n', out, sizeof(out)));
  assert(sink.len == 0U);

  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, (uint8_t)'\n', out, sizeof(out)));
  assert(strcmp(sink.buf, "\r\n> ") == 0);
}

static void test_editing_keys(void)
{
  sink_t sink;
  sink_reset(&sink);
  cli_line_editor_t ed;
  cli_editor_init(&ed, "> ", sink_write, &sink);

  char out[CLI_LINE_MAX];

  /* Backspace on empty line does nothing */
  assert(!cli_editor_feed_byte(&ed, 0x08U, out, sizeof(out)));
  assert(!cli_editor_feed_byte(&ed, 0x7FU, out, sizeof(out)));
  assert(sink.len == 0U);

  /* Both 0x08 and 0x7F delete one char and emit "\b \b" */
  assert(!feed_str(&ed, "abx", out, sizeof(out)));
  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, 0x08U, out, sizeof(out)));
  assert(strcmp(sink.buf, "\b \b") == 0);

  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, 0x7FU, out, sizeof(out)));
  assert(strcmp(sink.buf, "\b \b") == 0);

  assert(feed_str(&ed, "z\r", out, sizeof(out)));
  assert(strcmp(out, "az") == 0);

  /* Ctrl+C cancels current line */
  sink_reset(&sink);
  assert(!feed_str(&ed, "goto 10", out, sizeof(out)));
  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, 0x03U, out, sizeof(out)));
  assert(strcmp(sink.buf, "^C\r\n> ") == 0);
  assert(ed.len == 0U);

  /* Ctrl+U clears current line */
  assert(!feed_str(&ed, "typo", out, sizeof(out)));
  sink_reset(&sink);
  assert(!cli_editor_feed_byte(&ed, 0x15U, out, sizeof(out)));
  assert(strcmp(sink.buf, "\r\x1b[2K> ") == 0);
  assert(ed.len == 0U);
}

static void test_history_and_ansi(void)
{
  sink_t sink;
  sink_reset(&sink);
  cli_line_editor_t ed;
  cli_editor_init(&ed, "> ", sink_write, &sink);

  char out[CLI_LINE_MAX];

  /* Empty history ignores Up/Down */
  assert(!feed_str(&ed, "\x1b[A\x1b[B", out, sizeof(out)));
  assert(sink.len == 0U);

  /* Push commands and verify consecutive duplicates are skipped */
  assert(feed_str(&ed, "status\r", out, sizeof(out)));
  /* Mutate out with strtok to prove history stored its own copy */
  assert(strcmp(strtok(out, " "), "status") == 0);

  assert(feed_str(&ed, "status\r", out, sizeof(out)));
  assert(ed.hist_count == 1U);

  assert(feed_str(&ed, "goto 10 20\r", out, sizeof(out)));
  assert(strcmp(strtok(out, " "), "goto") == 0);
  assert(ed.hist_count == 2U);

  /* Start typing a draft, browse up twice, then back down to restore draft */
  assert(!feed_str(&ed, "drf", out, sizeof(out)));
  sink_reset(&sink);
  assert(!feed_str(&ed, "\x1b[A", out, sizeof(out)));
  assert(strcmp(ed.line, "goto 10 20") == 0);
  assert(strcmp(sink.buf, "\r\x1b[2K> goto 10 20") == 0);

  /* SS3 Up arrow (ESC O A) */
  sink_reset(&sink);
  assert(!feed_str(&ed, "\x1bOA", out, sizeof(out)));
  assert(strcmp(ed.line, "status") == 0);

  /* Extra Up stays at oldest entry */
  assert(!cli_editor_feed_byte(&ed, 0x10U, out, sizeof(out))); /* Ctrl+P */
  assert(strcmp(ed.line, "status") == 0);

  /* Down via ESC O B and Ctrl+N restores draft */
  assert(!feed_str(&ed, "\x1bOB", out, sizeof(out)));
  assert(strcmp(ed.line, "goto 10 20") == 0);

  assert(!cli_editor_feed_byte(&ed, 0x0EU, out, sizeof(out))); /* Ctrl+N */
  assert(strcmp(ed.line, "drf") == 0);

  /* Extra Down does nothing */
  sink_reset(&sink);
  assert(!feed_str(&ed, "\x1b[B", out, sizeof(out)));
  assert(sink.len == 0U);
  assert(strcmp(ed.line, "drf") == 0);

  /* Unhandled ANSI sequences (Left, Right, Delete) must be swallowed silently */
  sink_reset(&sink);
  assert(!feed_str(&ed, "\x1b[C\x1b[D\x1b[3~", out, sizeof(out)));
  assert(sink.len == 0U);
  assert(strcmp(ed.line, "drf") == 0);

  /* Clear draft, verify ring wrap beyond CLI_HISTORY_MAX (8 entries) */
  assert(!cli_editor_feed_byte(&ed, 0x15U, out, sizeof(out)));
  for (int i = 0; i < 12; i++)
  {
    char cmd[16];
    (void)snprintf(cmd, sizeof(cmd), "cmd%d\r", i);
    assert(feed_str(&ed, cmd, out, sizeof(out)));
  }
  assert(ed.hist_count == CLI_HISTORY_MAX);

  /* Walk back all 8 entries: cmd11 .. cmd4 */
  for (int expected = 11; expected >= 4; expected--)
  {
    assert(!feed_str(&ed, "\x1b[A", out, sizeof(out)));
    char exp[16];
    (void)snprintf(exp, sizeof(exp), "cmd%d", expected);
    assert(strcmp(ed.line, exp) == 0);
  }
  /* One more Up remains at cmd4 */
  assert(!feed_str(&ed, "\x1b[A", out, sizeof(out)));
  assert(strcmp(ed.line, "cmd4") == 0);
}

static void test_truncation(void)
{
  sink_t sink;
  sink_reset(&sink);
  cli_line_editor_t ed;
  cli_editor_init(&ed, "> ", sink_write, &sink);

  char out[CLI_LINE_MAX];
  for (size_t i = 0U; i < (CLI_LINE_MAX + 20U); i++)
  {
    assert(!cli_editor_feed_byte(&ed, (uint8_t)'a', out, sizeof(out)));
  }
  assert(ed.len == (CLI_LINE_MAX - 1U));
  assert(sink.len == (CLI_LINE_MAX - 1U));

  assert(cli_editor_feed_byte(&ed, (uint8_t)'\r', out, sizeof(out)));
  assert(strlen(out) == (CLI_LINE_MAX - 1U));
}

int main(void)
{
  test_echo_and_enter();
  test_editing_keys();
  test_history_and_ansi();
  test_truncation();
  printf("[PASS] CLI line editor & history tests\n");
  printf("ALL CLI TESTS PASSED\n");
  return 0;
}
