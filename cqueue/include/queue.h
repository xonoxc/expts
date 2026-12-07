#ifndef QUEUE_H
#define QUEUE_H

#include <stddef.h>


#define QUEUE_VERSION_MAJOR 0
#define QUEUE_VERSION_MINOR 1
#define QUEUE_VERSION_PATCH 0
#define QUEUE_VERSION_STRING "0.1.0"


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


#endif 
