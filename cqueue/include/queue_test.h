#ifndef QUEUE_TEST_H
#define QUEUE_TEST_H

#include <stdbool.h>
#include <stddef.h>

#include "queue.h"

/*
 * Read-only introspection helpers used by the test suite.
 *
 * This header is NOT part of the installed public API. Do not ship it to
 * library consumers; install include/queue.h only.
 */

size_t queue_test_size(Queue *q);
size_t queue_test_capacity(Queue *q);
size_t queue_test_head(Queue *q);
size_t queue_test_tail(Queue *q);
bool queue_test_shutdown(Queue *q);
size_t queue_test_waiting_consumers(Queue *q);
size_t queue_test_waiting_producers(Queue *q);

#endif /* QUEUE_TEST_H */
