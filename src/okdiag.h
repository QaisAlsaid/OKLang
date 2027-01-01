#ifndef OK_SRC_DIAG_H
#define OK_SRC_DIAG_H

#include <stdbool.h>
#include <stddef.h>

#include "ok/ok_diag.h"
#include "ok/ok_source.h"
#include "ok/ok_string.h"
#include "okmm.h"
#include "okstring.h"

typedef struct {
  allocators* alloc;
  ok_diag_sink sink;
  ok* ok;
} diag;

typedef struct diag_specs {
  allocators* alloc;
  ok_diag_sink sink;
  ok* ok;
} diag_specs;

void diag_init(diag* p_diag, diag_specs p_specs);
void diag_deinit(diag* p_diag);

ok_report_status diag_report(diag* p_diag,
                             bool* p_panic,
                             bool* p_had_error,
                             const ok_string_view p_source_path,
                             const ok_string_view p_source_code,
                             const ok_line_info* p_source_span,
                             const ok_string_view p_message,
                             const ok_string_view* p_notes,
                             uint32_t p_notes_count,
                             uint32_t p_flags);

ok_report_status diag_default_sink(ok* p_ok, const ok_diagnostic* p_diagnostic);
size_t diag_format(const ok_diagnostic* p_diagnostic, char* p_buff, size_t p_size);

#endif // OK_SRC_DIAG_H
