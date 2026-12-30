#ifndef OK_DEF_H
#define OK_DEF_H

#include <stdio.h>
#include <stdlib.h>

#define STRINGIFY_IMPL(x) #x
#define STRINGIFY(x) STRINGIFY_IMPL(x)

#if defined(NDEBUG)
#define ASSERT(x)                                                                                                      \
  do {                                                                                                                 \
    if (!(x)) {                                                                                                        \
      fprintf(stderr, "%s:%d in %s: assertion '%s' failed.\n", __FILE__, __LINE__, __func__, STRINGIFY(x));            \
      fflush(stderr);                                                                                                  \
      abort();                                                                                                         \
    }                                                                                                                  \
  } while (0)

#define ASSERT_MSG(x, msg)                                                                                             \
  do {                                                                                                                 \
    if (!(x)) {                                                                                                        \
      fprintf(stderr, "%s:%d in %s: assertion '%s' failed. %s\n", __FILE__, __LINE__, __func__, STRINGIFY(x), msg);    \
      fflush(stderr);                                                                                                  \
      abort();                                                                                                         \
    }                                                                                                                  \
  } while (0)

#define VERIFY(x) ASSERT(x)
#define VERIFY_MSG(x, msg) ASSERT_MSG(x, msg)
#else
#define ASSERT(x)
#define ASSERT_MSG(x, msg)
#define VERIFY(x) ((void)(x))
#define VERIFY_MSG(x, msg)
#endif // defined(NDEBUG)

#define CRASH(x)                                                                                                       \
  do {                                                                                                                 \
    if (!(x)) {                                                                                                        \
      fprintf(stderr,                                                                                                  \
              "%s:%d in %s: (YOU ENCOUNTERED  A BUG). the assertion '%s' failed.\n",                                   \
              __FILE__,                                                                                                \
              __LINE__,                                                                                                \
              __func__,                                                                                                \
              STRINGIFY(x));                                                                                           \
      fflush(stderr);                                                                                                  \
      abort();                                                                                                         \
    }                                                                                                                  \
  } while (0)

#define CRASH_MSG(x, msg)                                                                                              \
  do {                                                                                                                 \
    if (!(x)) {                                                                                                        \
      fprintf(stderr,                                                                                                  \
              "%s:%d in %s: (YOU ENCOUNTERED A BUG). '%s' failed. %s\n",                                               \
              __FILE__,                                                                                                \
              __LINE__,                                                                                                \
              __func__,                                                                                                \
              STRINGIFY(x),                                                                                            \
              msg);                                                                                                    \
      fflush(stderr);                                                                                                  \
      abort();                                                                                                         \
    }                                                                                                                  \
  } while (0)

#endif // OK_DEF_H
