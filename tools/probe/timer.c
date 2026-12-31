// how long 5 ms last on this Mac, by the way of waiting and the thread's or process's class
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <mach/task_policy.h>
#include <pthread.h>
#include <pthread/qos.h>
#include <stdio.h>
#include <time.h>
#include <sys/time.h>
static double now(void) { return clock_gettime_nsec_np(CLOCK_UPTIME_RAW) / 1e6; }
static pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t c = PTHREAD_COND_INITIALIZER;
static void nano(void) { struct timespec t = { 0, 5000000 }; nanosleep(&t, 0); }
static void cond(void) { struct timespec t = { 0, 5000000 }; pthread_mutex_lock(&m); pthread_cond_timedwait_relative_np(&c, &m, &t); pthread_mutex_unlock(&m); }
static void machw(void) { mach_timebase_info_data_t b; mach_timebase_info(&b); mach_wait_until(mach_absolute_time() + 5000000ull * b.denom / b.numer); }
static void run(const char* what) {
  void (*f[])(void) = { nano, cond, machw }; const char* n[] = { "nanosleep", "cond", "mach_wait" };
  for (int k = 0; k < 3; k++) { double a = now(), mx = 0; for (int i = 0; i < 40; i++) { double s = now(); f[k](); s = now() - s; if (s > mx) mx = s; }
    printf("%-34s %-10s avg %.1f ms, max %.1f\n", what, n[k], (now() - a) / 40, mx); }
}
static void* t_plain(void* x) { run("thread: as made"); return 0; }
static void* t_ui(void* x) { pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); run("thread: user interactive"); return 0; }
static void* t_lat(void* x) { thread_latency_qos_policy_data_t p = { LATENCY_QOS_TIER_0 }; int r = thread_policy_set(mach_thread_self(), THREAD_LATENCY_QOS_POLICY, (thread_policy_t)&p, THREAD_LATENCY_QOS_POLICY_COUNT); printf("set %d\n", r); run("thread: latency tier 0"); return 0; }
static void* t_rt(void* x) { mach_timebase_info_data_t b; mach_timebase_info(&b); double ms = 1e6 * b.denom / b.numer; thread_time_constraint_policy_data_t p = { 5 * ms, 0.5 * ms, 2 * ms, 1 };
  int r = thread_policy_set(mach_thread_self(), THREAD_TIME_CONSTRAINT_POLICY, (thread_policy_t)&p, THREAD_TIME_CONSTRAINT_POLICY_COUNT); printf("set %d\n", r); run("thread: time constraint"); return 0; }
static void go(void* (*f)(void*)) { pthread_t t; pthread_create(&t, 0, f, 0); pthread_join(t, 0); }
int main(void) {
  printf("main qos %x\n", qos_class_self()); run("main"); go(t_plain); go(t_ui); go(t_lat); go(t_rt);
  struct task_qos_policy q = { LATENCY_QOS_TIER_0, THROUGHPUT_QOS_TIER_0 };
  int r = task_policy_set(mach_task_self(), TASK_BASE_QOS_POLICY, (task_policy_t)&q, TASK_QOS_POLICY_COUNT); printf("task set %d\n", r);
  run("task tier 0: main"); go(t_plain); return 0; }
