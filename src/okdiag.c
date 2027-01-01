#include <stdarg.h>
#include <stdio.h>

#include "okdiag.h"

void diag_init(diag* p_diag, diag_specs p_specs) {
  p_diag->alloc = p_specs.alloc;
  p_diag->sink = p_specs.sink;
  p_diag->ok = p_specs.ok;
}

void diag_deinit(diag* p_diag) {
  p_diag->ok = NULL;
  p_diag->sink = NULL;
}
ok_report_status diag_report(diag* p_diag,
                             bool* p_panic,
                             bool* p_had_error,
                             const ok_string_view p_source_path,
                             const ok_string_view p_source_code,
                             const ok_line_info* p_source_span,
                             const ok_string_view p_message,
                             const ok_string_view* p_notes,
                             uint32_t p_notes_count,
                             uint32_t p_flags) {
  ok_report_status status = OK_REPORT_STATUS_OK;
  const ok_diag_flags panicf = (p_panic != NULL && *p_panic) ? OK_DIAG_FLAG_PANIC : OK_DIAG_FLAG_NONE;
  if (p_diag->sink != NULL) {
    ok_diagnostic diag = {.source_path = p_source_path,
                          .source_code = p_source_code,
                          .source_span = p_source_span,
                          .message = p_message,
                          .notes = p_notes,
                          .notes_count = p_notes_count,
                          .flags = p_flags | panicf};
    status = p_diag->sink(p_diag->ok, &diag);
  }
  if ((p_flags & (OK_DIAG_FLAG_ERROR | OK_DIAG_FLAG_PANIC)) != 0 && p_panic != NULL) {
    *p_panic = true;
  }
  if ((p_flags & OK_DIAG_FLAG_ERROR) != 0 && p_had_error != NULL) {
    *p_had_error = true;
  }

  return status;
}

ok_report_status diag_default_sink(ok* p_ok, const ok_diagnostic* p_diagnostic) {
  (void)p_ok;
  if ((p_diagnostic->flags & OK_DIAG_FLAG_PANIC) != 0) {
    return OK_REPORT_STATUS_SKIPPED;
  }
  char buff[512];
  ok_report_status status = OK_REPORT_STATUS_FAILED;
  size_t written = diag_format(p_diagnostic, buff, sizeof(buff));
  if ((p_diagnostic->flags & OK_DIAG_FLAG_OOM) == 0) {
    // TODO: dynamic allocation
  }
  if (written <= sizeof(buff)) {
    status = OK_REPORT_STATUS_OK;
  }
  const size_t to_write = written < sizeof(buff) ? written : sizeof(buff) - 1;
  if (fwrite(buff, sizeof(char), to_write, stderr) < to_write) {
    status = OK_REPORT_STATUS_FAILED;
  }
  return status;
}

static void append_fmt(char* p_buf, size_t p_cap, size_t* p_pos, const char* p_fmt, ...) {
  char* dst = (p_buf != NULL && *p_pos < p_cap) ? (p_buf + *p_pos) : NULL;
  const size_t avail = (p_buf != NULL && *p_pos < p_cap) ? (p_cap - *p_pos) : 0;

  va_list args;
  va_start(args, p_fmt);
  const int n = vsnprintf(dst, avail, p_fmt, args);
  va_end(args);

  if (n > 0) {
    *p_pos += (size_t)n;
  }
}

static const char* severity_str(ok_diag_flags p_flags) {
  if ((p_flags & OK_DIAG_FLAG_ERROR) != 0) {
    return "error: ";
  }
  if ((p_flags & OK_DIAG_FLAG_WARN) != 0) {
    return "warning: ";
  }
  return "";
}

size_t diag_format(const ok_diagnostic* p_diagnostic, char* p_buff, size_t p_size) {
  size_t pos = 0;

  const ok_string_view path =
      (p_diagnostic->source_path.chars != NULL) ? p_diagnostic->source_path : ok_create_string_view("", 0, true);
  if (p_diagnostic->source_span != NULL) {
    append_fmt(p_buff,
               p_size,
               &pos,
               "%.*s:%u:%u: ",
               (int)ok_string_view_get_length(&path),
               path.chars,
               p_diagnostic->source_span->line,
               p_diagnostic->source_span->column);
  } else {
    append_fmt(p_buff,
               p_size,
               &pos,
               "%.*s: ",
               (int)ok_string_view_get_length(&path),

               path.chars);
  }

  append_fmt(p_buff,
             p_size,
             &pos,
             "%s%.*s\n",
             severity_str(p_diagnostic->flags),
             (int)ok_string_view_get_length(&p_diagnostic->message),
             p_diagnostic->message.chars);

  for (uint32_t i = 0; i < p_diagnostic->notes_count; ++i) {
    append_fmt(p_buff,
               p_size,
               &pos,
               "  note: %.*s\n",
               (int)ok_string_view_get_length(&p_diagnostic->notes[i]),
               p_diagnostic->notes[i].chars);
  }

  return pos;
}
