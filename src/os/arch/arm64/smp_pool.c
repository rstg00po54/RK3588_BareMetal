#include "smp_pool.h"
#include "loader_memory_map.h"
#include "log/log.h"

struct pool_job {
    uint64_t argument, owner, result, done;
};

struct pool {
    uint64_t lock;
    uint64_t padding[7];
    uint64_t next;
    uint64_t first_ready[8];
    uint64_t completed[8];
    struct pool_job jobs[SMP_POOL_JOBS];
};

_Static_assert(sizeof(struct pool) <= LM_CACHE_TEST_BYTES, "pool fits in one scratch page");

static uint64_t counter(void)
{
    uint64_t t;
    __asm__ volatile("isb; mrs %0,cntpct_el0" : "=r"(t) :: "memory");
    return t;
}

static void release(volatile uint64_t *lock)
{
    __asm__ volatile("stlr xzr,[%0]" :: "r"(lock) : "memory");
}

static int acquire(volatile uint64_t *lock, uint64_t deadline, uint64_t *retries)
{
    for (;;) {
        uint64_t old;
        uint32_t status;
        __asm__ volatile(
            "ldaxr %0,[%2]\n"
            "cbnz %0,1f\n"
            "stxr %w1,%3,[%2]\n"
            "b 2f\n"
            "1: clrex\n"
            "mov %w1,#1\n"
            "2:"
            : "=&r"(old), "=&r"(status)
            : "r"(lock), "r"(1ull) : "memory");
        if (!status)
            return 1;
        if (++*retries >= 65536u || counter() >= deadline)
            return 0;
    }
}

static void publish(volatile uint64_t *p, uint64_t v)
{
    __asm__ volatile("stlr %1,[%0]" :: "r"(p), "r"(v) : "memory");
}

static uint64_t observe(const volatile uint64_t *p)
{
    uint64_t v;
    __asm__ volatile("ldar %0,[%1]" : "=r"(v) : "r"(p) : "memory");
    return v;
}

void smp_pool_prepare(uintptr_t addr)
{
    volatile struct pool *p = (volatile struct pool *)addr;
    p->lock = p->next = 0;
    for (unsigned i = 0; i < 8; ++i)
        p->first_ready[i] = p->completed[i] = 0;
    for (unsigned j = 0; j < SMP_POOL_JOBS; ++j) {
        p->jobs[j].argument = 32u + j * 3u;
        p->jobs[j].owner = p->jobs[j].result = p->jobs[j].done = 0;
    }
}

/* The first round requires each core to take one job before anyone
 * claims a second. Later work is pulled dynamically, no per-core quota.
 * Jobs have exclusive owners; the spinlock protects the shared cursor.
 * The arithmetic and result write happen OUTSIDE the critical section. */
uint64_t __attribute__((noinline, used, externally_visible))
smp_pool_worker(uint64_t addr, uint64_t cpu, uint64_t deadline,
                uint64_t result[10])
{
    volatile struct pool *p = (volatile struct pool *)(uintptr_t)addr;
    uint64_t count = 0, retries = 0;
    if (cpu >= 8u)
        return 0;
    for (;;) {
        if (counter() >= deadline || !acquire(&p->lock, deadline, &retries))
            break;
        uint64_t index = p->next;
        if (index >= SMP_POOL_JOBS) {
            release(&p->lock);
            if (index != SMP_POOL_JOBS)
                break;
            p->completed[cpu] = count;
            result[6] = retries;
            result[7] = count;
            return count != 0;
        }
        volatile struct pool_job *job = &p->jobs[index];
        if (job->owner || job->done) {
            release(&p->lock);
            break;
        }
        job->owner = cpu + 1u;
        p->next = index + 1u;
        uint64_t n = job->argument;
        release(&p->lock);
        if (n != 32u + index * 3u)
            break;
        volatile uint64_t sum = 0;
        for (uint64_t k = 1; k <= n; ++k)
            sum += k * k;
        job->result = sum;
        publish(&job->done, 1);
        ++count;
        if (count == 1u) {
            publish(&p->first_ready[cpu], 1);
            for (unsigned i = 0; i < 8; ++i) {
                while (!observe(&p->first_ready[i])) {
                    if (counter() >= deadline)
                        goto failed;
                }
            }
        }
    }
failed:
    p->completed[cpu] = count;
    result[6] = retries;
    result[7] = count;
    return 0;
}

int smp_pool_verify(uintptr_t addr)
{
    volatile const struct pool *p = (volatile const struct pool *)addr;
    uint64_t counts[8] = {0};
    if (p->lock || p->next != SMP_POOL_JOBS)
        return 0;
    for (unsigned j = 0; j < SMP_POOL_JOBS; ++j) {
        uint64_t n = 32u + j * 3u;
        uint64_t owner = p->jobs[j].owner;
        if (!owner || owner > 8u || p->jobs[j].done != 1u ||
            p->jobs[j].argument != n ||
            p->jobs[j].result != n * (n + 1u) * (2u * n + 1u) / 6u)
            return 0;
        ++counts[owner - 1u];
    }
    for (unsigned i = 0; i < 8; ++i) {
        os_log_dec("SMP pool CPU ", i, "");
        os_log_dec("  completed jobs ", counts[i], "");
        if (!counts[i] || counts[i] != p->completed[i] ||
            p->first_ready[i] != 1u)
            return 0;
    }
    return 1;
}
