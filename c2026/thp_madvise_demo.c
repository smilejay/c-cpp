#define _GNU_SOURCE
#include <errno.h>
#include <getopt.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

/* MADV_HUGEPAGE is a hint; successful madvise does not guarantee THP. */
static unsigned long number(const char *s, unsigned long min, unsigned long max)
{
    char *end;
    errno = 0;
    unsigned long n = strtoul(s, &end, 10);
    if (errno || !*s || *s == '-' || *end || n < min || n > max) {
        fprintf(stderr, "Invalid number '%s' (expected %lu..%lu)\n", s, min, max);
        exit(2);
    }
    return n;
}

static void show_setting(const char *name)
{
    char path[256], value[256];
    snprintf(path, sizeof(path), "/sys/kernel/mm/transparent_hugepage/%s", name);
    FILE *f = fopen(path, "r");
    if (f) {
        if (fgets(value, sizeof(value), f)) printf("THP %s: %s", name, value);
        fclose(f);
    }
}

/* Report only the VMA containing our mapping, rather than the whole process. */
static int show_smaps(const void *addr, size_t length)
{
    FILE *f = fopen("/proc/self/smaps", "r");
    if (!f) { perror("fopen /proc/self/smaps"); return -1; }
    char *line = NULL;
    size_t capacity = 0;
    int found = 0, have_anon = 0;
    unsigned long anon_kb = 0;
    while (getline(&line, &capacity, f) != -1) {
        uintptr_t start, end;
        if (sscanf(line, "%" SCNxPTR "-%" SCNxPTR, &start, &end) == 2) {
            if (found) break;
            found = (uintptr_t)addr >= start && (uintptr_t)addr < end;
            if (found) printf("VMA: %s", line);
            continue;
        }
        if (!found) continue;
        if (!strncmp(line, "Size:", 5) || !strncmp(line, "Rss:", 4) ||
            !strncmp(line, "KernelPageSize:", 15) ||
            !strncmp(line, "MMUPageSize:", 12) ||
            !strncmp(line, "AnonHugePages:", 14) ||
            !strncmp(line, "THPeligible:", 12) || !strncmp(line, "VmFlags:", 8))
            printf("%s", line);
        if (sscanf(line, "AnonHugePages: %lu kB", &anon_kb) == 1) have_anon = 1;
    }
    free(line);
    fclose(f);
    if (!found || !have_anon) {
        fprintf(stderr, "Cannot find the mapping's AnonHugePages in smaps\n");
        return -1;
    }
    printf("Observed THP: %lu / %zu KiB (%.1f%%)\n", anon_kb,
           length / 1024, 100.0 * (double)anon_kb / (double)(length / 1024));
    if (!anon_kb) puts("No THP observed yet; advice success alone is not proof of allocation.");
    return 0;
}

int main(int argc, char **argv)
{
    size_t mib = 64;
    unsigned int hold = 0;
    int advice = MADV_HUGEPAGE, opt;
    const struct option options[] = {
        {"no-thp", no_argument, NULL, 'n'},
        {"size-mb", required_argument, NULL, 's'},
        {"hold-seconds", required_argument, NULL, 'w'},
        {"help", no_argument, NULL, 'h'},
        {NULL, 0, NULL, 0}
    };
    while ((opt = getopt_long(argc, argv, "ns:w:h", options, NULL)) != -1) {
        switch (opt) {
        case 'n': advice = MADV_NOHUGEPAGE; break;
        case 's': mib = number(optarg, 1, 1024); break;
        case 'w': hold = (unsigned int)number(optarg, 0, 3600); break;
        case 'h':
            printf("Usage: %s [--no-thp] [--size-mb 1..1024] [--hold-seconds 0..3600]\n", argv[0]);
            return 0;
        default: return 2;
        }
    }
    if (optind != argc) { fprintf(stderr, "Unexpected positional argument\n"); return 2; }
    setvbuf(stdout, NULL, _IONBF, 0);
    long base_page = sysconf(_SC_PAGESIZE);
    size_t huge_page = 0;
    FILE *f = fopen("/sys/kernel/mm/transparent_hugepage/hpage_pmd_size", "r");
    if (!f) { perror("Read THP PMD size"); return 1; }
    int read_ok = fscanf(f, "%zu", &huge_page);
    fclose(f);
    if (base_page <= 0 || read_ok != 1 || huge_page < (size_t)base_page ||
        huge_page % (size_t)base_page != 0) {
        fprintf(stderr, "Invalid base/THP page size\n"); return 1;
    }
    size_t requested = mib * 1024 * 1024;
    if (requested > SIZE_MAX - huge_page ||
        requested + huge_page - 1 > SIZE_MAX - huge_page) {
        fprintf(stderr, "Mapping size overflow\n"); return 1;
    }
    size_t length = ((requested + huge_page - 1) / huge_page) * huge_page;
    size_t total = length + huge_page;

    /* Over-map and trim: retain a PMD-aligned anonymous private mapping. */
    void *raw = mmap(NULL, total, PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) { perror("mmap"); return 1; }
    size_t prefix = (huge_page - (uintptr_t)raw % huge_page) % huge_page;
    unsigned char *region = (unsigned char *)raw + prefix;
    size_t suffix = total - prefix - length;
    if (prefix && munmap(raw, prefix)) { perror("munmap prefix"); return 1; }
    if (suffix && munmap(region + length, suffix)) { perror("munmap suffix"); return 1; }

    printf("PID: %ld\nAddress: %p\nRequested: %zu MiB; mapped: %zu MiB\n",
           (long)getpid(), (void *)region, mib, length / 1024 / 1024);
    printf("Base page: %ld bytes; THP PMD page: %zu bytes\n", base_page, huge_page);
    show_setting("enabled");
    show_setting("defrag");

    /* Apply advice BEFORE touching the pages. */
    if (madvise(region, length, advice)) {
        perror("madvise"); munmap(region, length); return 1;
    }
    printf("madvise(%s): success\n",
           advice == MADV_HUGEPAGE ? "MADV_HUGEPAGE" : "MADV_NOHUGEPAGE");

    /* Write faults allocate real anonymous memory, avoiding the shared zero page. */
    volatile unsigned char *touch = region;
    for (size_t i = 0; i < length; i += (size_t)base_page) touch[i] = 1;
    puts("After writing one byte per base page:");
    int result = show_smaps(region, length);
    if (hold) {
        printf("Holding for %u seconds; inspect /proc/%ld/smaps in another terminal.\n",
               hold, (long)getpid());
        unsigned int remaining = hold;
        while (remaining) remaining = sleep(remaining);
        puts("After hold (khugepaged may have collapsed pages):");
        if (show_smaps(region, length)) result = -1;
    }
    if (munmap(region, length)) { perror("munmap"); return 1; }
    puts("Mapping released.");
    return result ? 1 : 0;
}
