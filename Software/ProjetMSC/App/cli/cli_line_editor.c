#include "cli/cli_line_editor.h"

#include <string.h>

static void emit_bytes(const cli_line_editor_t *ed, const char *data, size_t len)
{
  if ((ed->write_fn != NULL) && (data != NULL) && (len > 0U))
  {
    ed->write_fn(ed->write_ctx, data, len);
  }
}

static void emit_str(const cli_line_editor_t *ed, const char *s)
{
  if (s != NULL)
  {
    emit_bytes(ed, s, strlen(s));
  }
}

static void redraw_line(const cli_line_editor_t *ed)
{
  emit_str(ed, "\r\x1b[2K");
  emit_str(ed, ed->prompt);
  emit_bytes(ed, ed->line, ed->len);
}

static bool is_blank_line(const char *s, size_t len)
{
  for (size_t i = 0U; i < len; i++)
  {
    if ((s[i] != ' ') && (s[i] != '\t'))
    {
      return false;
    }
  }
  return true;
}

static void history_push(cli_line_editor_t *ed, const char *line)
{
  if (ed->hist_count > 0U)
  {
    size_t last_idx = (ed->hist_write_idx + CLI_HISTORY_MAX - 1U) % CLI_HISTORY_MAX;
    if (strcmp(ed->history[last_idx], line) == 0)
    {
      return;
    }
  }

  size_t copy_len = strlen(line);
  if (copy_len >= CLI_LINE_MAX)
  {
    copy_len = CLI_LINE_MAX - 1U;
  }
  memcpy(ed->history[ed->hist_write_idx], line, copy_len);
  ed->history[ed->hist_write_idx][copy_len] = '\0';

  ed->hist_write_idx = (ed->hist_write_idx + 1U) % CLI_HISTORY_MAX;
  if (ed->hist_count < CLI_HISTORY_MAX)
  {
    ed->hist_count++;
  }
}

static void load_history_entry(cli_line_editor_t *ed, int offset)
{
  size_t idx = (ed->hist_write_idx + CLI_HISTORY_MAX - 1U - (size_t)offset) % CLI_HISTORY_MAX;
  size_t n = strlen(ed->history[idx]);
  if (n >= CLI_LINE_MAX)
  {
    n = CLI_LINE_MAX - 1U;
  }
  memcpy(ed->line, ed->history[idx], n);
  ed->line[n] = '\0';
  ed->len = n;
}

static void history_prev(cli_line_editor_t *ed)
{
  if (ed->hist_count == 0U)
  {
    return;
  }

  if (ed->hist_browse_offset < 0)
  {
    memcpy(ed->draft, ed->line, ed->len);
    ed->draft[ed->len] = '\0';
    ed->hist_browse_offset = 0;
  }
  else if ((size_t)(ed->hist_browse_offset + 1) < ed->hist_count)
  {
    ed->hist_browse_offset++;
  }
  else
  {
    return;
  }

  load_history_entry(ed, ed->hist_browse_offset);
  redraw_line(ed);
}

static void history_next(cli_line_editor_t *ed)
{
  if (ed->hist_browse_offset < 0)
  {
    return;
  }

  if (ed->hist_browse_offset > 0)
  {
    ed->hist_browse_offset--;
    load_history_entry(ed, ed->hist_browse_offset);
  }
  else
  {
    ed->hist_browse_offset = -1;
    size_t n = strlen(ed->draft);
    if (n >= CLI_LINE_MAX)
    {
      n = CLI_LINE_MAX - 1U;
    }
    memcpy(ed->line, ed->draft, n);
    ed->line[n] = '\0';
    ed->len = n;
  }

  redraw_line(ed);
}

static bool handle_enter(cli_line_editor_t *ed, char *out_line, size_t out_size)
{
  emit_str(ed, "\r\n");
  ed->line[ed->len] = '\0';

  if (is_blank_line(ed->line, ed->len))
  {
    ed->len = 0U;
    ed->line[0] = '\0';
    ed->hist_browse_offset = -1;
    cli_editor_print_prompt(ed);
    return false;
  }

  history_push(ed, ed->line);

  if ((out_line != NULL) && (out_size > 0U))
  {
    size_t copy_len = ed->len;
    if (copy_len >= out_size)
    {
      copy_len = out_size - 1U;
    }
    memcpy(out_line, ed->line, copy_len);
    out_line[copy_len] = '\0';
  }

  ed->len = 0U;
  ed->line[0] = '\0';
  ed->hist_browse_offset = -1;
  return (out_line != NULL) && (out_size > 0U);
}

void cli_editor_init(cli_line_editor_t *ed,
                     const char *prompt,
                     cli_write_fn_t write_fn,
                     void *write_ctx)
{
  if (ed == NULL)
  {
    return;
  }

  memset(ed, 0, sizeof(*ed));
  ed->hist_browse_offset = -1;
  ed->esc_state = CLI_ESC_NORMAL;
  ed->prompt = (prompt != NULL) ? prompt : "";
  ed->write_fn = write_fn;
  ed->write_ctx = write_ctx;
}

void cli_editor_print_prompt(const cli_line_editor_t *ed)
{
  if (ed == NULL)
  {
    return;
  }
  emit_str(ed, ed->prompt);
}

bool cli_editor_feed_byte(cli_line_editor_t *ed,
                          uint8_t byte,
                          char *out_line,
                          size_t out_size)
{
  if (ed == NULL)
  {
    return false;
  }

  /* Deduplicate CRLF so '\r\n' only triggers Enter once */
  if (byte == (uint8_t)'\n')
  {
    if (ed->last_was_cr)
    {
      ed->last_was_cr = false;
      return false;
    }
  }
  else
  {
    ed->last_was_cr = false;
  }

  /* Handle ANSI escape sequences */
  if (ed->esc_state != CLI_ESC_NORMAL)
  {
    if (byte == 0x03U) /* Ctrl+C cancels escape sequence */
    {
      ed->esc_state = CLI_ESC_NORMAL;
    }
    else if (byte == 0x1BU) /* Restart escape sequence */
    {
      ed->esc_state = CLI_ESC_GOT_ESC;
      return false;
    }
    else if (ed->esc_state == CLI_ESC_GOT_ESC)
    {
      if (byte == (uint8_t)'[')
      {
        ed->esc_state = CLI_ESC_GOT_CSI;
      }
      else if (byte == (uint8_t)'O')
      {
        ed->esc_state = CLI_ESC_GOT_SS3;
      }
      else
      {
        ed->esc_state = CLI_ESC_NORMAL;
      }
      return false;
    }
    else if (ed->esc_state == CLI_ESC_GOT_CSI)
    {
      if ((byte >= 0x20U) && (byte <= 0x3FU))
      {
        /* Parameter / intermediate bytes: keep absorbing */
        return false;
      }
      ed->esc_state = CLI_ESC_NORMAL;
      if (byte == (uint8_t)'A')
      {
        history_prev(ed);
      }
      else if (byte == (uint8_t)'B')
      {
        history_next(ed);
      }
      return false;
    }
    else /* CLI_ESC_GOT_SS3 */
    {
      ed->esc_state = CLI_ESC_NORMAL;
      if (byte == (uint8_t)'A')
      {
        history_prev(ed);
      }
      else if (byte == (uint8_t)'B')
      {
        history_next(ed);
      }
      return false;
    }
  }

  switch (byte)
  {
    case 0x1BU: /* ESC */
      ed->esc_state = CLI_ESC_GOT_ESC;
      return false;

    case (uint8_t)'\r':
      ed->last_was_cr = true;
      return handle_enter(ed, out_line, out_size);

    case (uint8_t)'\n':
      return handle_enter(ed, out_line, out_size);

    case 0x08U: /* Backspace */
    case 0x7FU: /* DEL */
      if (ed->len > 0U)
      {
        ed->len--;
        ed->line[ed->len] = '\0';
        ed->hist_browse_offset = -1;
        emit_str(ed, "\b \b");
      }
      return false;

    case 0x03U: /* Ctrl+C */
      ed->len = 0U;
      ed->line[0] = '\0';
      ed->hist_browse_offset = -1;
      emit_str(ed, "^C\r\n");
      cli_editor_print_prompt(ed);
      return false;

    case 0x15U: /* Ctrl+U */
      ed->len = 0U;
      ed->line[0] = '\0';
      ed->hist_browse_offset = -1;
      redraw_line(ed);
      return false;

    case 0x10U: /* Ctrl+P: previous command */
      history_prev(ed);
      return false;

    case 0x0EU: /* Ctrl+N: next command */
      history_next(ed);
      return false;

    default:
      if ((byte >= 0x20U) && (byte <= 0x7EU))
      {
        if (ed->len < (CLI_LINE_MAX - 1U))
        {
          char ch = (char)byte;
          ed->line[ed->len++] = ch;
          ed->line[ed->len] = '\0';
          ed->hist_browse_offset = -1;
          emit_bytes(ed, &ch, 1U);
        }
      }
      return false;
  }
}
