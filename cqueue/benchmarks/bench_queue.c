/*
 * Comprehensive benchmark for circular_queue.
 *
 * Measures:
 *   - Throughput (items/sec, ops/sec)
 *   - Latency percentiles (p50, p95, p99, max) for enqueue and dequeue
 *   - CPU utilization (user/sys time via getrusage)
 *   - Error rates
 *
 * Usage:
 *   bench_queue [--producers N] [--consumers N] [--capacity N]
 *               [--items N] [--runs N] [--warmup N] [--json]
 *               [--output FILE]
 *
 * All parameters can also be set via environment variables:
 *   PRODUCERS, CONSUMERS, CAPACITY, ITEMS_PER_PRODUCER, RUNS, WARMUP
 */
#include "queue.h"
#include <pthread.h>
#include <stdatomic.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/time.h>

#define MAX_SAMPLES (8000000)
#define DEFAULT_PRODUCERS 1
#define DEFAULT_CONSUMERS 1
#define DEFAULT_CAPACITY 64
#define DEFAULT_ITEMS_PER_PRODUCER 1000000
#define DEFAULT_RUNS 5
#define DEFAULT_WARMUP 1

typedef struct {
    int producers;
    int consumers;
    size_t capacity;
    long items_per_producer;
    int runs;
    int warmup;
    int json_output;
    char *output_file;
} BenchConfig;

static BenchConfig g_config = {
    .producers = DEFAULT_PRODUCERS,
    .consumers = DEFAULT_CONSUMERS,
    .capacity = DEFAULT_CAPACITY,
    .items_per_producer = DEFAULT_ITEMS_PER_PRODUCER,
    .runs = DEFAULT_RUNS,
    .warmup = DEFAULT_WARMUP,
    .json_output = 0,
    .output_file = NULL
};

static Queue *g_queue;

static atomic_int g_started = 0;
static atomic_int g_errors = 0;
static atomic_long g_total_enqueue_latency_ns = 0;
static atomic_long g_total_dequeue_latency_ns = 0;
static atomic_long g_enqueue_count = 0;
static atomic_long g_dequeue_count = 0;

static atomic_size_t g_enqueue_latency_idx = 0;
static atomic_size_t g_dequeue_latency_idx = 0;

static long *g_enqueue_latencies = NULL;
static long *g_dequeue_latencies = NULL;

typedef struct {
    int id;
    long consumed;
    long enqueue_latency_sum;
    long dequeue_latency_sum;
    long enqueue_count;
    long dequeue_count;
} ConsumerArgs;

typedef struct {
    int id;
    long enqueue_latency_sum;
    long enqueue_count;
} ProducerArgs;

static void wait_for_start(void)
{
    while (!atomic_load(&g_started))
        sched_yield();
}

static inline long timespec_diff_ns(struct timespec start, struct timespec end)
{
    return (end.tv_sec - start.tv_sec) * 1000000000L + (end.tv_nsec - start.tv_nsec);
}

static void record_latency(long *arr, atomic_size_t *idx, size_t max, long latency_ns)
{
    size_t i = atomic_fetch_add(idx, 1);
    if (i < max)
        arr[i] = latency_ns;
}

static void *producer(void *arg)
{
    ProducerArgs *args = arg;
    int id = args->id;
    long first = (long)id * g_config.items_per_producer + 1;

    wait_for_start();

    for (long i = first; i < first + g_config.items_per_producer; i++) {
        struct timespec t1, t2;
        clock_gettime(CLOCK_MONOTONIC, &t1);

        QueueError err = enqueue(g_queue, (int)i);

        clock_gettime(CLOCK_MONOTONIC, &t2);
        long latency = timespec_diff_ns(t1, t2);

        args->enqueue_latency_sum += latency;
        args->enqueue_count++;

        atomic_fetch_add(&g_enqueue_count, 1);
        atomic_fetch_add(&g_total_enqueue_latency_ns, latency);
        record_latency(g_enqueue_latencies, &g_enqueue_latency_idx, MAX_SAMPLES, latency);

        if (err != QUEUE_OK) {
            atomic_store(&g_errors, 1);
            break;
        }
    }

    return NULL;
}

static void *consumer(void *arg)
{
    ConsumerArgs *args = arg;

    wait_for_start();

    for (;;) {
        struct timespec t1, t2;
        int value;
        clock_gettime(CLOCK_MONOTONIC, &t1);

        QueueError err = dequeue(g_queue, &value);

        clock_gettime(CLOCK_MONOTONIC, &t2);
        long latency = timespec_diff_ns(t1, t2);

        args->dequeue_latency_sum += latency;
        args->dequeue_count++;

        atomic_fetch_add(&g_dequeue_count, 1);
        atomic_fetch_add(&g_total_dequeue_latency_ns, latency);
        record_latency(g_dequeue_latencies, &g_dequeue_latency_idx, MAX_SAMPLES, latency);

        if (err == QUEUE_OK) {
            args->consumed++;
            continue;
        }

        if (err == QUEUE_SHUTDOWN)
            break;

        atomic_store(&g_errors, 1);
        break;
    }

    return NULL;
}

static double elapsed_seconds(struct timespec start, struct timespec end)
{
    return (end.tv_sec - start.tv_sec) + (end.tv_nsec - start.tv_nsec) / 1e9;
}

static long percentile(long *arr, size_t count, double p)
{
    if (count == 0)
        return 0;
    size_t idx = (size_t)((p / 100.0) * (count - 1));
    return arr[idx];
}

static int compare_long(const void *a, const void *b)
{
    long va = *(const long *)a;
    long vb = *(const long *)b;
    return (va > vb) - (va < vb);
}

static void print_latency_stats(const char *label, long *latencies, size_t count, long total_sum)
{
    if (count == 0) {
        printf("%s: no samples\n", label);
        return;
    }

    long *sorted = malloc(count * sizeof(long));
    if (!sorted) {
        printf("%s: failed to allocate sort buffer\n", label);
        return;
    }
    memcpy(sorted, latencies, count * sizeof(long));
    qsort(sorted, count, sizeof(long), compare_long);

    double avg_ns = (double)total_sum / count;
    long p50 = percentile(sorted, count, 50.0);
    long p95 = percentile(sorted, count, 95.0);
    long p99 = percentile(sorted, count, 99.0);
    long max = sorted[count - 1];

    printf("%s latency:\n", label);
    printf("  avg:   %10.2f us (%.2f ns)\n", avg_ns / 1000.0, avg_ns);
    printf("  p50:   %10.2f us (%ld ns)\n", p50 / 1000.0, p50);
    printf("  p95:   %10.2f us (%ld ns)\n", p95 / 1000.0, p95);
    printf("  p99:   %10.2f us (%ld ns)\n", p99 / 1000.0, p99);
    printf("  max:   %10.2f us (%ld ns)\n", max / 1000.0, max);

    free(sorted);
}

static void get_cpu_time(struct rusage *ru)
{
    getrusage(RUSAGE_SELF, ru);
}

static void print_cpu_stats(struct rusage *start, struct rusage *end)
{
    long user_sec = end->ru_utime.tv_sec - start->ru_utime.tv_sec;
    long user_usec = end->ru_utime.tv_usec - start->ru_utime.tv_usec;
    long sys_sec = end->ru_stime.tv_sec - start->ru_stime.tv_sec;
    long sys_usec = end->ru_stime.tv_usec - start->ru_stime.tv_usec;

    if (user_usec < 0) {
        user_usec += 1000000;
        user_sec--;
    }
    if (sys_usec < 0) {
        sys_usec += 1000000;
        sys_sec--;
    }

    double user_time = user_sec + user_usec / 1e6;
    double sys_time = sys_sec + sys_usec / 1e6;
    double total_cpu = user_time + sys_time;

    printf("CPU time:\n");
    printf("  user:  %.3f s\n", user_time);
    printf("  sys:   %.3f s\n", sys_time);
    printf("  total: %.3f s\n", total_cpu);
}

static void run_single_benchmark(int run_idx, FILE *out)
{
    atomic_init(&g_started, 0);
    atomic_init(&g_errors, 0);
    atomic_init(&g_total_enqueue_latency_ns, 0);
    atomic_init(&g_total_dequeue_latency_ns, 0);
    atomic_init(&g_enqueue_count, 0);
    atomic_init(&g_dequeue_count, 0);
    atomic_init(&g_enqueue_latency_idx, 0);
    atomic_init(&g_dequeue_latency_idx, 0);

    long total_items = (long)g_config.producers * g_config.items_per_producer;

    g_queue = queue_create(g_config.capacity);
    if (!g_queue) {
        fprintf(stderr, "Queue creation failed\n");
        return;
    }

    pthread_t producer_threads[g_config.producers];
    pthread_t consumer_threads[g_config.consumers];
    ProducerArgs producer_args[g_config.producers];
    ConsumerArgs consumer_args[g_config.consumers];

    memset(producer_args, 0, sizeof(producer_args));
    memset(consumer_args, 0, sizeof(consumer_args));

    for (int i = 0; i < g_config.consumers; i++) {
        consumer_args[i].id = i;
        if (pthread_create(&consumer_threads[i], NULL, consumer, &consumer_args[i]) != 0) {
            fprintf(stderr, "Consumer creation failed\n");
            queue_destroy(g_queue);
            return;
        }
    }

    for (int i = 0; i < g_config.producers; i++) {
        producer_args[i].id = i;
        if (pthread_create(&producer_threads[i], NULL, producer, &producer_args[i]) != 0) {
            fprintf(stderr, "Producer creation failed\n");
            queue_shutdown(g_queue);
            for (int j = 0; j < i; j++)
                pthread_join(producer_threads[j], NULL);
            queue_destroy(g_queue);
            return;
        }
    }

    struct rusage ru_start, ru_end;
    get_cpu_time(&ru_start);

    struct timespec start, end;
    clock_gettime(CLOCK_MONOTONIC, &start);
    atomic_store(&g_started, 1);

    for (int i = 0; i < g_config.producers; i++)
        pthread_join(producer_threads[i], NULL);

    if (queue_shutdown(g_queue) != QUEUE_OK) {
        fprintf(stderr, "Queue shutdown failed\n");
    }

    for (int i = 0; i < g_config.consumers; i++)
        pthread_join(consumer_threads[i], NULL);

    clock_gettime(CLOCK_MONOTONIC, &end);
    get_cpu_time(&ru_end);

    double elapsed = elapsed_seconds(start, end);

    long total_consumed = 0;
    long total_enqueue_latency = 0;
    long total_dequeue_latency = 0;
    long enqueue_ops = 0;
    long dequeue_ops = 0;

    for (int i = 0; i < g_config.producers; i++) {
        total_enqueue_latency += producer_args[i].enqueue_latency_sum;
        enqueue_ops += producer_args[i].enqueue_count;
    }
    for (int i = 0; i < g_config.consumers; i++) {
        total_consumed += consumer_args[i].consumed;
        total_dequeue_latency += consumer_args[i].dequeue_latency_sum;
        dequeue_ops += consumer_args[i].dequeue_count;
    }

    int errors = atomic_load(&g_errors);

    if (out) {
        if (g_config.json_output) {
            fprintf(out, "  {\n");
            fprintf(out, "    \"run\": %d,\n", run_idx);
            fprintf(out, "    \"producers\": %d,\n", g_config.producers);
            fprintf(out, "    \"consumers\": %d,\n", g_config.consumers);
            fprintf(out, "    \"capacity\": %zu,\n", g_config.capacity);
            fprintf(out, "    \"items_per_producer\": %ld,\n", g_config.items_per_producer);
            fprintf(out, "    \"elapsed_sec\": %.6f,\n", elapsed);
            fprintf(out, "    \"total_consumed\": %ld,\n", total_consumed);
            fprintf(out, "    \"items_per_sec\": %.0f,\n", total_consumed / elapsed);
            fprintf(out, "    \"ops_per_sec\": %.0f,\n", (2.0 * total_consumed) / elapsed);
            fprintf(out, "    \"errors\": %d,\n", errors);
            fprintf(out, "    \"enqueue_avg_ns\": %.2f,\n", enqueue_ops ? (double)total_enqueue_latency / enqueue_ops : 0);
            fprintf(out, "    \"dequeue_avg_ns\": %.2f,\n", dequeue_ops ? (double)total_dequeue_latency / dequeue_ops : 0);
            fprintf(out, "    \"enqueue_count\": %ld,\n", enqueue_ops);
            fprintf(out, "    \"dequeue_count\": %ld\n", dequeue_ops);
            fprintf(out, "  }");
        } else {
            fprintf(out, "\n--- Queue Benchmark (run %d) ---\n", run_idx);
            fprintf(out, "Producers:         %d\n", g_config.producers);
            fprintf(out, "Consumers:         %d\n", g_config.consumers);
            fprintf(out, "Capacity:          %zu\n", g_config.capacity);
            fprintf(out, "Items/producer:    %ld\n", g_config.items_per_producer);
            fprintf(out, "Items produced:    %ld\n", total_items);
            fprintf(out, "Items consumed:    %ld\n", total_consumed);
            fprintf(out, "Elapsed:           %.4f seconds\n", elapsed);
            fprintf(out, "Items/sec:         %.0f\n", total_consumed / elapsed);
            fprintf(out, "Queue ops/sec:     %.0f\n", (2.0 * total_consumed) / elapsed);
            fprintf(out, "Errors:            %d\n", errors);

            print_cpu_stats(&ru_start, &ru_end);

            size_t enq_count = atomic_load(&g_enqueue_latency_idx);
            size_t deq_count = atomic_load(&g_dequeue_latency_idx);
            print_latency_stats("Enqueue", g_enqueue_latencies, enq_count, total_enqueue_latency);
            print_latency_stats("Dequeue", g_dequeue_latencies, deq_count, total_dequeue_latency);
        }
    }

    queue_destroy(g_queue);
}

static void parse_args(int argc, char **argv)
{
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--producers") == 0 && i + 1 < argc)
            g_config.producers = atoi(argv[++i]);
        else if (strcmp(argv[i], "--consumers") == 0 && i + 1 < argc)
            g_config.consumers = atoi(argv[++i]);
        else if (strcmp(argv[i], "--capacity") == 0 && i + 1 < argc)
            g_config.capacity = atol(argv[++i]);
        else if (strcmp(argv[i], "--items") == 0 && i + 1 < argc)
            g_config.items_per_producer = atol(argv[++i]);
        else if (strcmp(argv[i], "--runs") == 0 && i + 1 < argc)
            g_config.runs = atoi(argv[++i]);
        else if (strcmp(argv[i], "--warmup") == 0 && i + 1 < argc)
            g_config.warmup = atoi(argv[++i]);
        else if (strcmp(argv[i], "--json") == 0)
            g_config.json_output = 1;
        else if (strcmp(argv[i], "--output") == 0 && i + 1 < argc)
            g_config.output_file = argv[++i];
        else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [options]\n", argv[0]);
            printf("Options:\n");
            printf("  --producers N       Number of producer threads (default: %d)\n", DEFAULT_PRODUCERS);
            printf("  --consumers N       Number of consumer threads (default: %d)\n", DEFAULT_CONSUMERS);
            printf("  --capacity N        Queue capacity (default: %d)\n", DEFAULT_CAPACITY);
            printf("  --items N           Items per producer (default: %d)\n", DEFAULT_ITEMS_PER_PRODUCER);
            printf("  --runs N            Number of benchmark runs (default: %d)\n", DEFAULT_RUNS);
            printf("  --warmup N          Number of warmup runs (default: %d)\n", DEFAULT_WARMUP);
            printf("  --json              Output JSON\n");
            printf("  --output FILE       Write output to file\n");
            printf("  --help              Show this help\n");
            exit(0);
        }
    }

    const char *env;
    if ((env = getenv("PRODUCERS"))) g_config.producers = atoi(env);
    if ((env = getenv("CONSUMERS"))) g_config.consumers = atoi(env);
    if ((env = getenv("CAPACITY"))) g_config.capacity = atol(env);
    if ((env = getenv("ITEMS_PER_PRODUCER"))) g_config.items_per_producer = atol(env);
    if ((env = getenv("RUNS"))) g_config.runs = atoi(env);
    if ((env = getenv("WARMUP"))) g_config.warmup = atoi(env);
}

int main(int argc, char **argv)
{
    parse_args(argc, argv);

    if (g_config.producers <= 0 || g_config.consumers <= 0 || g_config.capacity == 0) {
        fprintf(stderr, "Invalid configuration: producers=%d consumers=%d capacity=%zu\n",
                g_config.producers, g_config.consumers, g_config.capacity);
        return EXIT_FAILURE;
    }

    g_enqueue_latencies = calloc(MAX_SAMPLES, sizeof(long));
    g_dequeue_latencies = calloc(MAX_SAMPLES, sizeof(long));
    if (!g_enqueue_latencies || !g_dequeue_latencies) {
        fprintf(stderr, "Failed to allocate latency buffers\n");
        return EXIT_FAILURE;
    }

    FILE *out = stdout;
    if (g_config.output_file) {
        out = fopen(g_config.output_file, "w");
        if (!out) {
            fprintf(stderr, "Failed to open output file: %s\n", g_config.output_file);
            return EXIT_FAILURE;
        }
    }

    if (g_config.json_output)
        fprintf(out, "[\n");

    for (int w = 0; w < g_config.warmup; w++) {
        run_single_benchmark(-1, NULL);
    }

    for (int r = 0; r < g_config.runs; r++) {
        if (g_config.json_output && r > 0)
            fprintf(out, ",\n");
        run_single_benchmark(r, out);
    }

    if (g_config.json_output)
        fprintf(out, "\n]\n");

    if (out != stdout)
        fclose(out);

    free(g_enqueue_latencies);
    free(g_dequeue_latencies);

    return 0;
}