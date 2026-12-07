#ifndef LF_QUEUE_H

#define LF_QUEUE_H


typedef enum {
	LF_QUEUE_OK,
	LF_QUEUE_INVALID,
	LF_QUEUE_SYSTEM_ERROR,
	LF_QUEUE_SHUTDOWN,
	LF_QUEUE_INVALID_OPERATION,
} LFQueueError;


/*
 * Opaque Lock-free queue structure 
 * */
typedef struct LFQueue LFQueue;


void lf_queue_destroy(LFQueue * q);


#endif 


