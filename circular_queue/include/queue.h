#ifndef QUEUE_H
#define QUEUE_H

#include <stddef.h>
#include <pthread.h>
#include <stdbool.h>


typedef enum {
	QUEUE_OK,
	QUEUE_INVALID,
	QUEUE_SYSTEM_ERROR,
	QUEUE_SHUTDOWN,
	QUEUE_INVALID_OPERATION,
} QueueError;

/*
 *
 * Opaque interface for queue
 * **/
typedef struct Queue Queue;


Queue *queue_create(size_t capacity);
QueueError enqueue(Queue *q , int element);
QueueError dequeue(Queue *q , int *out);
QueueError queue_destroy(Queue *q);
QueueError queue_shutdown(Queue *q);


size_t queue_test_waiting_consumers(Queue *q);
size_t queue_test_waiting_producers(Queue *q);
size_t queue_test_size(Queue *q);
size_t queue_test_capacity(Queue *q);
size_t queue_test_head(Queue *q);
size_t queue_test_tail(Queue *q);
bool queue_test_shutdown(Queue *q);


#endif 
