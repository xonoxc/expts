/*
 * Basic external client for circular_queue.
 *
 * Demonstrates a producer and a consumer using only the public API.
 * Build and run with `make example`.
 */
#include <pthread.h>
#include <stdio.h>

#include "queue.h"

#define ITEM_COUNT 10

static void *produce(void *arg)
{
	Queue *q = arg;

	for (int i = 1; i <= ITEM_COUNT; i++) {
		if (enqueue(q, i) != QUEUE_OK) {
			fprintf(stderr, "enqueue failed\n");
			break;
		}
	}

	/* No more work will be produced: release the consumer once drained. */
	queue_shutdown(q);

	return NULL;
}

static void *consume(void *arg)
{
	Queue *q = arg;
	int value;

	while (dequeue(q, &value) == QUEUE_OK)
		printf("%d\n", value);

	return NULL;
}

static int start(pthread_t *thread, void *(*fn)(void *), Queue *q)
{
	return pthread_create(thread, NULL, fn, q);
}

int main(void)
{
	Queue *q = queue_create(4);
	if (q == NULL) {
		fprintf(stderr, "queue_create failed\n");
		return 1;
	}

	pthread_t consumer_thread;
	pthread_t producer_thread;

	if (start(&consumer_thread, consume, q) != 0) {
		fprintf(stderr, "failed to start consumer\n");
		queue_shutdown(q);
		queue_destroy(q);
		return 1;
	}

	if (start(&producer_thread, produce, q) != 0) {
		fprintf(stderr, "failed to start producer\n");
		queue_shutdown(q);
		pthread_join(consumer_thread, NULL);
		queue_destroy(q);
		return 1;
	}

	pthread_join(producer_thread, NULL);
	pthread_join(consumer_thread, NULL);

	if (queue_destroy(q) != QUEUE_OK) {
		fprintf(stderr, "queue_destroy failed\n");
		return 1;
	}

	return 0;
}
