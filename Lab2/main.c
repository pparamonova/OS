#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>

#define DECK_SIZE 52
#define RANKS 13
#define MAX_THREADS 4096
#define SEED_MULTIPLIER 2654435761u

typedef struct {
    long num_experiments;
    unsigned int seed;
    long successes;
} ThreadData;

static void *worker(void *arg) {
    ThreadData *data = (ThreadData *)arg;
    unsigned int seed = data->seed;
    long local = 0;

    for (long i = 0; i < data->num_experiments; i++) {
        int card1 = rand_r(&seed) % DECK_SIZE;
        int card2 = rand_r(&seed) % DECK_SIZE;

        while (card2 == card1) {
            card2 = rand_r(&seed) % DECK_SIZE;
        }

        if ((card1 % RANKS) == (card2 % RANKS)) {
            local++;
        }
    }

    data->successes = local;
    return NULL;
}

static double get_time_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1000000.0;
}

static int parse_positive_long(const char *s, long *out) {
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || v <= 0) {
        return -1;
    }
    *out = v;
    return 0;
}

int main(int argc, char *argv[]) {
    long total_experiments = 1000000;
    long num_threads = 1;
    int opt;

    while ((opt = getopt(argc, argv, "n:t:")) != -1) {
        switch (opt) {
        case 'n':
            if (parse_positive_long(optarg, &total_experiments) != 0) {
                fprintf(stderr, "Error: -n must be a positive integer\n");
                return EXIT_FAILURE;
            }
            break;
        case 't':
            if (parse_positive_long(optarg, &num_threads) != 0 || num_threads > MAX_THREADS) {
                fprintf(stderr, "Error: -t must be an integer from 1  to %d\n", MAX_THREADS);
                return EXIT_FAILURE;
            }
            break;
        default:
            fprintf(stderr, "Usage: %s [-n experiments] [-t threads]\n", argv[0]);
            return EXIT_FAILURE;
        }
    }

    unsigned int base_seed = (unsigned int)time(NULL) ^ (unsigned int)getpid();
    
    // printf("PID: %d\n\n", (int)getpid());
    printf("Sequential version started...\n");

    ThreadData seq_data = {total_experiments, base_seed, 0};

    double start_seq = get_time_ms();
    worker(&seq_data);
    double time_seq = get_time_ms() - start_seq;
    double prob_seq = (double)seq_data.successes / (double)total_experiments;

    printf("Sequential Time: %.2f ms\n", time_seq);
    printf("Probability (Seq): %.6f\n\n", prob_seq);

    printf("Parallel version started with %ld threads...\n", num_threads);

    pthread_t *threads = malloc((size_t)num_threads * sizeof(pthread_t));
    ThreadData *thread_data = malloc((size_t)num_threads * sizeof(ThreadData));
    if (threads == NULL || thread_data == NULL) {
        fprintf(stderr, "Error: out of memory\n");
        free(threads);
        free(thread_data);
        return EXIT_FAILURE;
    }

    long exp_per_thread = total_experiments / num_threads;
    long remainder = total_experiments % num_threads;

    double start_par = get_time_ms();

    long created = 0;
    for (long i = 0; i < num_threads; i++) {
        thread_data[i].num_experiments = exp_per_thread + (i < remainder ? 1 : 0);
        thread_data[i].seed = base_seed ^ ((unsigned int)(i + 1) * SEED_MULTIPLIER);
        thread_data[i].successes = 0;

        int rc = pthread_create(&threads[i], NULL, worker, &thread_data[i]);
        if (rc != 0) {
            fprintf(stderr, "Error: pthread_create failed for thread %ld (code %d)\n", i, rc);
            break;
        }
        created++;
    }

    long total_successes_par = 0;
    for (long i = 0; i < created; i++) {
        pthread_join(threads[i], NULL);
        total_successes_par += thread_data[i].successes;
    }

    if (created != num_threads) {
        free(threads);
        free(thread_data);
        return EXIT_FAILURE;
    }

    double time_par = get_time_ms() - start_par;
    double prob_par = (double)total_successes_par / (double)total_experiments;

    printf("Parallel Time: %.2f ms\n", time_par);
    printf("Probability (Par): %.6f\n", prob_par);

    double speedup = time_seq / time_par;
    double efficiency = speedup / (double)num_threads;

    printf("\nMetrics\n");
    printf("Speedup: %.4f\n", speedup);
    printf("Efficiency: %.4f\n", efficiency);

    free(threads);
    free(thread_data);

    return EXIT_SUCCESS;
}