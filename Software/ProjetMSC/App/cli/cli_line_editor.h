#ifndef CLI_LINE_EDITOR_H
#define CLI_LINE_EDITOR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CLI_LINE_MAX    96U
#define CLI_HISTORY_MAX 8U

typedef void (*cli_write_fn_t)(void *ctx, const char *data, size_t len);

typedef enum {
  CLI_ESC_NORMAL = 0,
  CLI_ESC_GOT_ESC,
  CLI_ESC_GOT_CSI,
  CLI_ESC_GOT_SS3
} cli_esc_state_t;

typedef struct {
  char            line[CLI_LINE_MAX];
  size_t          len;
  char            history[CLI_HISTORY_MAX][CLI_LINE_MAX];
  size_t          hist_count;
  size_t          hist_write_idx;
  int             hist_browse_offset; /* -1 when not browsing, 0 = most recent */
  char            draft[CLI_LINE_MAX];
  cli_esc_state_t esc_state;
  bool            last_was_cr;
  const char     *prompt;
  cli_write_fn_t  write_fn;
  void           *write_ctx;
} cli_line_editor_t;

void cli_editor_init(cli_line_editor_t *ed,
                     const char *prompt,
                     cli_write_fn_t write_fn,
                     void *write_ctx);

void cli_editor_print_prompt(const cli_line_editor_t *ed);

/**
 * @brief Feed one received byte into the interactive line editor.
 * @return true when a non-blank command line is ready in out_line.
 *         The caller executes out_line and then calls cli_editor_print_prompt().
 */
bool cli_editor_feed_byte(cli_line_editor_t *ed,
                          uint8_t byte,
                          char *out_line,
                          size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* CLI_LINE_EDITOR_H */
