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


typedef struct {
	int *buffer;
	size_t capacity;
	size_t size;
	size_t tail;
	size_t head;
	bool shutdown;

	int waiting_consumers;
	int waiting_producers;
	int active_operations;

	pthread_mutex_t mutex;

	pthread_cond_t not_empty;
	pthread_cond_t not_full;
} Queue;


QueueError queue_init(Queue *q, size_t capacity);
QueueError enqueue(Queue *q , int element);
QueueError dequeue(Queue *q , int *out);
QueueError queue_destroy(Queue *q);
QueueError queue_shutdown(Queue *q);


size_t queue_test_waiting_consumers(Queue *q);
size_t queue_test_waiting_producers(Queue *q);


#endif 
