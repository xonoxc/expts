#include "lf_queue.h"
#include <stdatomic.h>
#include <stdlib.h>


typedef struct {
	atomic_size_t sequence;
	unsigned char *data;
} LFSlot;


struct LFQueue {
	LFSlot *buffer;
	size_t capacity;
	size_t element_size;

	atomic_size_t enqueue_pos;
	atomic_size_t dequeue_pos;

	unsigned char *storage;
};


static LFQueueError queue_init(LFQueue *q , size_t capacity , size_t element_size);


LFQueue *create_lock_free(size_t capacity , size_t element_size) 
{
	LFQueue *q = malloc(sizeof(*q));
	if (!q) 
		return NULL;


	LFQueueError err = queue_init(q , capacity , element_size);
	if (err != LF_QUEUE_OK) {
		free(q);
		return NULL;
	}

	return q;
}



static LFQueueError queue_init(LFQueue *q , size_t capacity , size_t element_size) 
{
	if(!q || capacity == 0 || element_size == 0)
		return LF_QUEUE_INVALID;


	if (capacity > SIZE_MAX / sizeof(LFSlot) || capacity > SIZE_MAX / element_size) 
		return LF_QUEUE_INVALID;


	LFSlot *buffer = malloc(sizeof(LFSlot) * capacity);
	if (!buffer) 
		return LF_QUEUE_INVALID;


	unsigned char *storage =  malloc(capacity * element_size);
	if (!storage)  {
		free(buffer);
	    return LF_QUEUE_INVALID;
	}

	for (size_t i = 0 ; i < capacity ; i++) {
		atomic_init(
			&buffer[i].sequence , i);
		buffer[i].data = storage + i * element_size;
	}

	q-> buffer = buffer;

	q-> capacity = capacity;
	q-> enqueue_pos = 0;
	q-> dequeue_pos = 0;
	q-> element_size = element_size;
	q-> storage = storage;


	return LF_QUEUE_OK;
}


LFQueueError try_enqueue(LFQueue *q ,  const void *element) 
{
	// implement this fucker next
	return LF_QUEUE_OK;
}

void lf_queue_destroy(LFQueue * q) 
{
	if (!q) return;

	free(q-> buffer);
	free(q-> storage);

	free(q);
}
