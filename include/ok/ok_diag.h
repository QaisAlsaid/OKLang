#ifndef OK_DIAG_H
#define OK_DIAG_H

#include "ok/ok_fwd.h"
#include "ok/ok_source.h"
#include "ok/ok_string.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif // __cplusplus

typedef enum {
  OK_REPORT_STATUS_OK,
  OK_REPORT_STATUS_FAILED,
  OK_REPORT_STATUS_SKIPPED,
} ok_report_status;

typedef enum {
  OK_DIAG_FLAG_NONE = 0,
  OK_DIAG_FLAG_PANIC = 1 << 0,
  OK_DIAG_FLAG_OOM = 1 << 1,
  OK_DIAG_FLAG_EOF = 1 << 2,
  OK_DIAG_FLAG_ERROR = 1 << 3,
  OK_DIAG_FLAG_WARN = 1 << 4,
  OK_DIAG_FLAG_DEBUG_LOG = 1 << 5,
} ok_diag_flags;

typedef struct {
  const ok_string_view source_path;
  const ok_string_view source_code;
  const ok_line_info* source_span;
  const ok_string_view message;
  const ok_string_view* notes;
  uint32_t notes_count;
  uint32_t flags;
} ok_diagnostic;

typedef ok_report_status (*ok_diag_sink)(ok* p_ok, const ok_diagnostic* p_diagnostic);

#ifdef __cplusplus
}
#endif // __cplusplus

#endif // OK_DIAG_H
