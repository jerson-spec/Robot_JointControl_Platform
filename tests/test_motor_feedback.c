#include <stdint.h>
#include <stdio.h>
#include <time.h>
#include <errno.h>
#include <string.h>

#include "motor_protocol.h"
#include "motor_query_cli.h"

typedef struct {
    unsigned int count;
    double min_ms;
    double max_ms;
    double sum_ms;
} rtt_stats_t;

typedef struct{
	unsigned int attempts;
	unsigned int success;
	unsigned int timeouts;
	unsigned int errors;
	unsigned int time_errors;
}query_stats_t;

enum feedback_time_error{
	FEEDBACK_START_TIME_ERROR = -3,
	FEEDBACK_END_TIME_ERROR = -4,
	FEEDBACK_INVALID_TIME = -5,
};

static int time_after(struct timespec a, struct timespec b)
{
    return a.tv_sec > b.tv_sec ||
           (a.tv_sec == b.tv_sec && a.tv_nsec > b.tv_nsec);
}

static double elapsed_ms(struct timespec start, struct timespec end)
{
    int64_t elapsed_ns = (end.tv_sec - start.tv_sec) * 1000000000LL
                         + (end.tv_nsec - start.tv_nsec);

    return elapsed_ns / 1000000.0;
}

static void rtt_stats_update(rtt_stats_t *stats, double rtt_ms)
{
	if(stats->count == 0)
		stats->max_ms = stats->min_ms = rtt_ms;
	else{
		if(rtt_ms > stats->max_ms)	stats->max_ms = rtt_ms;
		if(rtt_ms < stats->min_ms)	stats->min_ms = rtt_ms;
	}
	stats->sum_ms += rtt_ms;
	stats->count++;
}

static void query_stats_update(query_stats_t *stats, int ret)
{
    switch (ret) {
    case MOTOR_QUERY_OK:
		stats->attempts ++;
		stats->success ++;
        break;

    case MOTOR_QUERY_ERROR:
		stats->attempts ++;
		stats->errors ++;
        break;

    case MOTOR_QUERY_TIMEOUT:
		stats->attempts ++;
		stats->timeouts ++;
        break;

    case FEEDBACK_START_TIME_ERROR:
		stats->time_errors ++;
        break;

    case FEEDBACK_END_TIME_ERROR:
    case FEEDBACK_INVALID_TIME:
		stats->attempts ++;
		stats->success ++;
		stats->time_errors ++;
        break;
    }
}


static void rtt_stats_print(const char *name, const rtt_stats_t *stats)
{
	if(stats->count == 0)
		return;
	else
		printf("%-8s count=%02u min=%.3f avg=%.3f max=%.3f ms\n",name, stats->count,
			stats->min_ms, stats->sum_ms / stats->count, stats->max_ms);
}

static void query_stats_print(const char *name, const query_stats_t *stats)
{
	if(stats->attempts == 0)
		printf("%-8s attempts=%02u success=%02u timeout=%02u error=%u "
			"time_error=%u rate=N/A\n",name, stats->attempts, stats->success, 
			 stats->timeouts,  stats->errors, stats->time_errors);
	else{
		double rate = 100.0 * stats->success / stats->attempts;
		printf("%-8s attempts=%02u success=%02u timeout=%02u error=%u "
			"time_error=%u rate=%.2f%%\n",name, stats->attempts,  stats->success, 
			 stats->timeouts,  stats->errors,  stats->time_errors, rate);
	}
}


/*
*	return value:
*		(-1)、(-2): Query errors are propagated unchanged from motor_query(). 
*		FEEDBACK_START_TIME_ERROR	(-3):	Failed to retrieve before query!
*		FEEDBACK_END_TIME_ERROR		(-4):	Failed to retrieve after query!
*		FEEDBACK_INVALID_TIME		(-5):	Abnormal timestamp or RTT!
*		(0) for success!
*/
static int motor_query_timed(can_t *can, canid_t id, uint8_t command,
                             motor_reply_fn parse_reply, void *result,
                             struct timespec t0, double *t_elapsed_ms, 
                             double *t_rtt_ms, int round)
{
	int ret;
    struct timespec t_now;
    struct timespec t_start;
    if (clock_gettime(CLOCK_MONOTONIC, &t_start) != 0) {
        fprintf(stderr, "round %d clock_gettime failed before 0x%02X: %s\n",
                round + 1, command, strerror(errno));
        return FEEDBACK_START_TIME_ERROR;
    }

	ret = motor_query(can, id, command, parse_reply, result);
    if (ret != 0) {
        fprintf(stderr, "round %d motor query error(0x%x)!\n", round + 1, command);
        return ret;
    }

    if (clock_gettime(CLOCK_MONOTONIC, &t_now) != 0) {
        fprintf(stderr, "round %d clock_gettime failed after 0x%02X: %s\n",
                round + 1, command, strerror(errno));
        return FEEDBACK_END_TIME_ERROR;
    }

    *t_elapsed_ms = elapsed_ms(t0, t_now);
	*t_rtt_ms = elapsed_ms(t_start, t_now);
	
    if (*t_elapsed_ms < 0 || *t_rtt_ms < 0) {
        fprintf(stderr, "round %d invalid timestamp after 0x%02X: "
				"elapsed = %.3f ms, rtt = %.3f ms\n",
                round + 1, command, *t_elapsed_ms, *t_rtt_ms);
        return FEEDBACK_INVALID_TIME;
    }
	
    return 0;
}

int main(int argc, char **argv)
{
    canid_t id;
    if (parse_motor_query_args(argc, argv, &id) < 0)
        return -1;

    can_t can;
    can_init(&can);
    int ret = can_open(&can);
	
	query_stats_t status_query_stats = {0};
	query_stats_t position_query_stats = {0};
	query_stats_t speed_query_stats = {0};
	
    if (ret == 0) {
        ret = -1;
        struct timespec next;
        if (clock_gettime(CLOCK_MONOTONIC, &next) != 0) {
            fprintf(stderr, "clock get time error!in line(%d)\n", __LINE__);
            goto close;
        }
        const struct timespec t0 = next;
		
		rtt_stats_t status_rtt_stats = {0};
		rtt_stats_t position_rtt_stats = {0};
		rtt_stats_t speed_rtt_stats = {0};
		
        /* 10 轮顺序查询，共用同一个接收队列。 */
        for (int i = 0; i < 10; ++i) {
            int err;
			int val;
            motor_status_t status;
            double position, speed;
            struct timespec cur;
            double t_status_ms, t_position_ms, t_speed_ms;
            double status_rtt_ms, position_rtt_ms, speed_rtt_ms;
			
            if (i > 0) {
                next.tv_sec += 1;

                if (clock_gettime(CLOCK_MONOTONIC, &cur) != 0) {
                    perror("clock_gettime during scheduling");
                    goto close;
                }
                while (time_after(cur, next))
                    next.tv_sec += 1;

                do {
                    err = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
                } while (err == EINTR);

                if (err != 0) {
                    fprintf(stderr, "clock sleep error: %s in round [%d]!\n",
                        strerror(err), i + 1);
                    goto close;
                }
            }

            /** status **/
			val = motor_query_timed(&can, id, MOTOR_STATUS, status_reply, &status,
				t0, &t_status_ms, &status_rtt_ms, i);
			query_stats_update(&status_query_stats, val);
			
            if (val != 0)
                goto close;

            /** position **/
			val = motor_query_timed(&can, id, MOTOR_POSITION, position_reply, &position,
				t0, &t_position_ms, &position_rtt_ms, i);
			query_stats_update(&position_query_stats, val);
			
            if (val != 0)
                goto close;

            /** speed **/
			val = motor_query_timed(&can, id, MOTOR_SPEED, speed_reply, &speed,
                 t0, &t_speed_ms, &speed_rtt_ms, i);
			 query_stats_update(&speed_query_stats, val);
			 
            if (val != 0)
                goto close;

			rtt_stats_update(&status_rtt_stats  , status_rtt_ms);
			rtt_stats_update(&position_rtt_stats, position_rtt_ms);
			rtt_stats_update(&speed_rtt_stats   , speed_rtt_ms);

            printf("round [%02d]: En:%d, Re:%d, St:%d, Sp:%d, angle:%.1f°, rpm:%.1f, "
                   "t_status_ms:%.3f, t_position_ms:%.3f, t_speed_ms:%.3f, "
                   "status_rtt_ms:%.3f, position_rtt_ms:%.3f, speed_rtt_ms:%.3f;\n",
                   i + 1, status.enabled, status.reached, status.stalled,
                   status.stall_protected, position, speed,
                   t_status_ms, t_position_ms, t_speed_ms,
                   status_rtt_ms, position_rtt_ms, speed_rtt_ms);
        }
		
		rtt_stats_print("status"  , &status_rtt_stats);
		rtt_stats_print("position", &position_rtt_stats);
		rtt_stats_print("speed"   , &speed_rtt_stats);
		
        ret = 0;
    }
close:
	query_stats_print("status"	, &status_query_stats);
	query_stats_print("position", &position_query_stats);
	query_stats_print("speed"   , &speed_query_stats);
	
    can_close(&can);
    return ret;
}
