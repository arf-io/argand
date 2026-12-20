/* Tidewatch: the feed. It reads this machine twice a second, keeps a short
 * history of each reading, and sends the scene what changed ten times a
 * second, with the values eased so the charts glide between readings. A
 * feed only ever sends scene commands, so every platform read below is a
 * small function that returns plain numbers: they are the only part that
 * differs per operating system. */
#include "exhibit_embed.h"

#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#if defined(__APPLE__)
#include <libproc.h>
#include <mach/mach.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/sysctl.h>
#include <net/if.h>
#include <net/if_var.h>
#include <net/route.h>
#define TIDEWATCH_PLATFORM 1
#elif defined(__linux__)
#include <sys/statvfs.h>
#define TIDEWATCH_PLATFORM 1
#else
#define TIDEWATCH_PLATFORM 0
#endif

#define MAX_CORES 256
#define CPU_SLOTS 90        /* samples across the CPU chart: 45 s at two readings a second */
#define NET_SLOTS 60
#define AREA_BARS 180       /* bars in a filled chart: about one per column of braille */
#define SAMPLE_SECONDS 0.5
#define FEED_US ARGAND_FRAME_US

/* The Tidal Glass story. */
#define FAINT "#2d505e"
#define DIM "#5a8491"
#define TEXT "#a7cbd2"
#define BRIGHT "#e6f6f5"
#define MINT "#8fd6c2"

/* ---- readings: one small function per source and platform ---------------- */

static double clock_seconds(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

#if defined(__APPLE__)
/* mach_host_self() takes a new port reference on every call; take one for the life of the process. */
static mach_port_t host_port(void)
{
    static mach_port_t port;
    if (!port) port = mach_host_self();
    return port;
}
#endif

/* Cumulative busy and total ticks of every core; the core count, or 0. */
static int read_cpu(uint64_t busy[], uint64_t total[])
{
#if defined(__APPLE__)
    natural_t count = 0;
    mach_msg_type_number_t size = 0;
    processor_info_array_t info = NULL;
    if (host_processor_info(host_port(), PROCESSOR_CPU_LOAD_INFO, &count, &info, &size) != KERN_SUCCESS) return 0;
    const processor_cpu_load_info_t load = (processor_cpu_load_info_t)info;
    if (count > MAX_CORES) count = MAX_CORES;
    for (natural_t i = 0; i < count; ++i) {
        busy[i] = (uint64_t)load[i].cpu_ticks[CPU_STATE_USER] + load[i].cpu_ticks[CPU_STATE_SYSTEM] + load[i].cpu_ticks[CPU_STATE_NICE];
        total[i] = busy[i] + load[i].cpu_ticks[CPU_STATE_IDLE];
    }
    vm_deallocate(mach_task_self(), (vm_address_t)info, size * sizeof(integer_t));
    return (int)count;
#elif defined(__linux__)
    FILE *file = fopen("/proc/stat", "r");
    if (!file) return 0;
    char line[512];
    int count = 0;
    while (count < MAX_CORES && fgets(line, sizeof line, file)) {
        unsigned core;
        unsigned long long user, nice, system, idle, iowait = 0, irq = 0, softirq = 0, steal = 0;
        if (strncmp(line, "cpu", 3) || line[3] < '0' || line[3] > '9') continue;
        if (sscanf(line, "cpu%u %llu %llu %llu %llu %llu %llu %llu %llu", &core, &user, &nice, &system, &idle, &iowait, &irq, &softirq, &steal) < 5) continue;
        busy[count] = user + nice + system + irq + softirq + steal;
        total[count] = busy[count] + idle + iowait;
        ++count;
    }
    fclose(file);
    return count;
#else
    (void)busy; (void)total;
    return 0;
#endif
}

/* Memory in use and installed, swap in use and configured, in bytes. */
static bool read_memory(double *used, double *total, double *swap_used, double *swap_total)
{
#if defined(__APPLE__)
    uint64_t installed = 0;
    size_t size = sizeof installed;
    if (sysctlbyname("hw.memsize", &installed, &size, NULL, 0)) return false;
    vm_statistics64_data_t vm;
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    vm_size_t page = 0;
    if (host_page_size(host_port(), &page) != KERN_SUCCESS) return false;
    if (host_statistics64(host_port(), HOST_VM_INFO64, (host_info64_t)&vm, &count) != KERN_SUCCESS) return false;
    /* What Activity Monitor calls Memory Used: app memory, wired and compressed. */
    *used = ((double)vm.internal_page_count - (double)vm.purgeable_count + (double)vm.wire_count + (double)vm.compressor_page_count) * (double)page;
    *total = (double)installed;
    struct xsw_usage swap;
    size = sizeof swap;
    int name[2] = {CTL_VM, VM_SWAPUSAGE};
    if (sysctl(name, 2, &swap, &size, NULL, 0)) { *swap_used = 0; *swap_total = 0; }
    else { *swap_used = (double)swap.xsu_used; *swap_total = (double)swap.xsu_total; }
    return true;
#elif defined(__linux__)
    FILE *file = fopen("/proc/meminfo", "r");
    if (!file) return false;
    char line[256];
    double mem_total = -1, available = -1, swap_size = 0, swap_free = 0;
    while (fgets(line, sizeof line, file)) {
        double kilobytes;
        if (sscanf(line, "MemTotal: %lf", &kilobytes) == 1) mem_total = kilobytes * 1024;
        else if (sscanf(line, "MemAvailable: %lf", &kilobytes) == 1) available = kilobytes * 1024;
        else if (sscanf(line, "SwapTotal: %lf", &kilobytes) == 1) swap_size = kilobytes * 1024;
        else if (sscanf(line, "SwapFree: %lf", &kilobytes) == 1) swap_free = kilobytes * 1024;
    }
    fclose(file);
    if (mem_total <= 0 || available < 0) return false;
    *used = mem_total - available;
    *total = mem_total;
    *swap_used = swap_size - swap_free;
    *swap_total = swap_size;
    return true;
#else
    (void)used; (void)total; (void)swap_used; (void)swap_total;
    return false;
#endif
}

/* The 1, 5 and 15 minute load averages and the number of processes. */
static bool read_load(double load[3], int *processes)
{
#if defined(__APPLE__)
    if (getloadavg(load, 3) != 3) return false;
    /* The first call only sizes the list: it over-counts, so list them and count what came back. */
    *processes = -1;
    const int room = proc_listallpids(NULL, 0) + 64;
    int *pids = room > 64 ? malloc((size_t)room * sizeof *pids) : NULL;
    if (pids) {
        const int count = proc_listallpids(pids, room * (int)sizeof *pids);
        if (count > 0) *processes = count;
        free(pids);
    }
    return true;
#elif defined(__linux__)
    /* One line holds the three averages and the process counts. getloadavg
     * is outside POSIX, so it is not asked for here. */
    FILE *file = fopen("/proc/loadavg", "r");
    if (!file) return false;
    int running = 0, all = 0;
    const int read = fscanf(file, "%lf %lf %lf %d/%d", &load[0], &load[1], &load[2], &running, &all);
    fclose(file);
    if (read < 3) return false;
    *processes = read == 5 ? all : -1;
    return true;
#else
    (void)load; (void)processes;
    return false;
#endif
}

/* Bytes received and sent since boot by the physical interfaces. */
static bool read_network(uint64_t *received, uint64_t *sent)
{
#if defined(__APPLE__)
    /* The 64-bit counters: getifaddrs' if_data wraps at 4 GiB. Only en* count, so
     * a VPN tunnel's traffic is not counted again on the interface it rides on. */
    int name[6] = {CTL_NET, PF_ROUTE, 0, 0, NET_RT_IFLIST2, 0};
    size_t size = 0;
    if (sysctl(name, 6, NULL, &size, NULL, 0) || size == 0) return false;
    char *list = malloc(size);
    if (!list) return false;
    if (sysctl(name, 6, list, &size, NULL, 0)) { free(list); return false; }
    *received = 0;
    *sent = 0;
    for (char *at = list; at < list + size;) {
        const struct if_msghdr *header = (const struct if_msghdr *)(const void *)at;
        if (header->ifm_msglen == 0) break;
        if (header->ifm_type == RTM_IFINFO2) {
            const struct if_msghdr2 *info = (const struct if_msghdr2 *)(const void *)at;
            char interface[IF_NAMESIZE] = "";
            if (if_indextoname(info->ifm_index, interface) && !strncmp(interface, "en", 2)) {
                *received += info->ifm_data.ifi_ibytes;
                *sent += info->ifm_data.ifi_obytes;
            }
        }
        at += header->ifm_msglen;
    }
    free(list);
    return true;
#elif defined(__linux__)
    FILE *file = fopen("/proc/net/dev", "r");
    if (!file) return false;
    char line[512];
    *received = 0;
    *sent = 0;
    while (fgets(line, sizeof line, file)) {
        char *colon = strchr(line, ':');
        if (!colon) continue;
        *colon = 0;
        const char *interface = line + strspn(line, " ");
        if (!strcmp(interface, "lo") || !strncmp(interface, "veth", 4) || !strncmp(interface, "docker", 6) || !strncmp(interface, "br-", 3)) continue;
        unsigned long long rx, tx, skip[7];
        if (sscanf(colon + 1, "%llu %llu %llu %llu %llu %llu %llu %llu %llu", &rx, &skip[0], &skip[1], &skip[2], &skip[3], &skip[4], &skip[5], &skip[6], &tx) != 9) continue;
        *received += rx;
        *sent += tx;
    }
    fclose(file);
    return true;
#else
    (void)received; (void)sent;
    return false;
#endif
}

/* Bytes used and total of the volume the user's files are on. */
static bool read_disk(double *used, double *total)
{
#if defined(__APPLE__)
    /* "/" is the sealed system snapshot; the Data volume is where files live. */
    struct statfs fs;
    if (statfs("/System/Volumes/Data", &fs) && statfs("/", &fs)) return false;
    *total = (double)fs.f_blocks * (double)fs.f_bsize;
    *used = (double)(fs.f_blocks - fs.f_bavail) * (double)fs.f_bsize;
    return *total > 0;
#elif defined(__linux__)
    struct statvfs fs;
    if (statvfs("/", &fs)) return false;
    *total = (double)fs.f_blocks * (double)fs.f_frsize;
    *used = (double)(fs.f_blocks - fs.f_bavail) * (double)fs.f_frsize;
    return *total > 0;
#else
    (void)used; (void)total;
    return false;
#endif
}

/* Seconds since boot. */
static bool read_uptime(double *seconds)
{
#if defined(__APPLE__)
    struct timeval boot;
    size_t size = sizeof boot;
    int name[2] = {CTL_KERN, KERN_BOOTTIME};
    if (sysctl(name, 2, &boot, &size, NULL, 0) || boot.tv_sec == 0) return false;
    *seconds = difftime(time(NULL), boot.tv_sec);
    return true;
#elif defined(__linux__)
    FILE *file = fopen("/proc/uptime", "r");
    if (!file) return false;
    const bool ok = fscanf(file, "%lf", seconds) == 1;
    fclose(file);
    return ok;
#else
    (void)seconds;
    return false;
#endif
}

/* ---- state: what the feed remembers between frames ----------------------- */

typedef struct Tide {
    double sampled;                         /* clock_seconds() of the last reading */
    ArgandTimeUs frame_us;                  /* scene time of the last frame */
    int cores;
    uint64_t busy[MAX_CORES], total[MAX_CORES];
    double core[MAX_CORES], core_shown[MAX_CORES];  /* each core's load, 0..1, as read and as shown */
    bool have_cpu;
    double cpu_shown;                       /* percent, eased */
    double cpu[CPU_SLOTS];                  /* the readings the chart shows, oldest first */
    int cpu_count;
    double memory_series[CPU_SLOTS];        /* percent of memory in use, oldest first */
    int memory_count;
    bool have_memory;
    double memory, memory_total, swap, swap_total;
    double memory_shown;
    bool have_load;
    double load[3];
    int processes;
    bool have_disk;
    double disk, disk_total;
    bool have_uptime;
    double uptime;
    bool have_net, net_primed;
    uint64_t received, sent;
    double rx[NET_SLOTS], tx[NET_SLOTS];
    int net_count;
    double rx_rate, tx_rate;
    double net_scale;                       /* the chart's top, bytes per second, eased */
    char host[64];
    bool demo;                              /* no machine to read: the readings are made up, and the screen says so */
    bool frozen;                            /* space: the charts hold still while the readings go on */
    int cursor;                             /* readings back from the newest under the inspection mark; -1: none */
} Tide;

/* Append a reading to a rolling series; the new count. */
static int keep(double *series, int count, int slots, double value)
{
    if (count >= slots) {
        memmove(series, series + 1, (size_t)(count - 1) * sizeof *series);
        count = slots - 1;
    }
    series[count] = value;
    return count + 1;
}

/* Read everything once. `seconds` is the time since the previous reading. */
static void sample(Tide *tide, double seconds)
{
    uint64_t busy[MAX_CORES], total[MAX_CORES];
    const int cores = read_cpu(busy, total);
    if (cores > 0 && cores == tide->cores) {
        double all_busy = 0, all_total = 0;
        bool steady = true;
        for (int i = 0; i < cores; ++i) steady &= busy[i] >= tide->busy[i] && total[i] > tide->total[i];
        if (steady) {
            for (int i = 0; i < cores; ++i) {
                const double span = (double)(total[i] - tide->total[i]);
                const double work = (double)(busy[i] - tide->busy[i]);
                tide->core[i] = work / span;
                all_busy += work;
                all_total += span;
            }
            tide->cpu_count = keep(tide->cpu, tide->cpu_count, CPU_SLOTS, 100.0 * all_busy / all_total);
            tide->have_cpu = true;
        }
    } else tide->have_cpu = false;
    tide->cores = cores;
    memcpy(tide->busy, busy, (size_t)cores * sizeof busy[0]);
    memcpy(tide->total, total, (size_t)cores * sizeof total[0]);

    tide->have_memory = read_memory(&tide->memory, &tide->memory_total, &tide->swap, &tide->swap_total);
    if (tide->have_memory && tide->memory_total > 0)
        tide->memory_count = keep(tide->memory_series, tide->memory_count, CPU_SLOTS, 100.0 * tide->memory / tide->memory_total);
    tide->have_load = read_load(tide->load, &tide->processes);
    tide->have_disk = read_disk(&tide->disk, &tide->disk_total);
    tide->have_uptime = read_uptime(&tide->uptime);

    uint64_t received = 0, sent = 0;
    tide->have_net = false;
    if (read_network(&received, &sent)) {
        if (tide->net_primed && seconds > 0.05 && received >= tide->received && sent >= tide->sent) {
            tide->rx_rate = (double)(received - tide->received) / seconds;
            tide->tx_rate = (double)(sent - tide->sent) / seconds;
            tide->net_count = keep(tide->rx, tide->net_count, NET_SLOTS, tide->rx_rate);
            keep(tide->tx, tide->net_count, NET_SLOTS, tide->tx_rate);
            tide->have_net = true;
        }
        tide->received = received;
        tide->sent = sent;
        tide->net_primed = true;
    } else tide->net_primed = false;
}

/* Where there is no machine to read (a page in a browser has none), the
 * console shows a made-up one and says so: eight cores under a load that
 * wanders, memory that breathes, a link that comes and goes. `at` is the
 * clock in seconds. */
static double wander(double t, double seed)
{
    return 0.5 + 0.25 * sin(t * 0.37 + seed * 12.9) + 0.15 * sin(t * 1.13 + seed * 4.1) + 0.10 * sin(t * 2.71 + seed * 7.7);
}

static void sample_demo(Tide *tide, double at)
{
    enum { DEMO_CORES = 8 };
    const double swell = 0.3 + 0.4 * wander(at * 0.21, 0.0);
    double all = 0;
    for (int i = 0; i < DEMO_CORES; ++i) {
        double load = swell * (0.25 + 1.5 * wander(at * (0.8 + 0.07 * i), i + 1.0));
        load = load < 0.02 ? 0.02 : load > 1.0 ? 1.0 : load;
        tide->core[i] = load;
        all += load;
    }
    tide->cores = DEMO_CORES;
    tide->cpu_count = keep(tide->cpu, tide->cpu_count, CPU_SLOTS, 100.0 * all / DEMO_CORES);
    tide->have_cpu = true;

    tide->memory_total = 16.0 * 1073741824.0;
    tide->memory = tide->memory_total * (0.48 + 0.2 * wander(at * 0.06, 9.0));
    tide->swap = tide->swap_total = 0;
    tide->memory_count = keep(tide->memory_series, tide->memory_count, CPU_SLOTS, 100.0 * tide->memory / tide->memory_total);
    tide->have_memory = true;

    tide->load[0] = all;
    tide->load[1] = DEMO_CORES * (0.3 + 0.4 * wander(at * 0.05, 0.0)) * 0.95;
    tide->load[2] = DEMO_CORES * (0.3 + 0.4 * wander(at * 0.015, 0.0)) * 0.9;
    tide->processes = 412 + (int)(24.0 * wander(at * 0.11, 3.0));
    tide->have_load = true;

    tide->disk_total = 512e9;
    tide->disk = 301e9 + fmod(at, 86400.0) * 2.0e4;
    tide->have_disk = true;
    tide->uptime = 3.0 * 86400.0 + 4.0 * 3600.0 + at;
    tide->have_uptime = true;

    const double link = wander(at * 0.9, 5.0), burst = wander(at * 2.3, 6.0);
    tide->rx_rate = 2.6e6 * link * link + 4.0e5 * burst;
    tide->tx_rate = 5.2e5 * burst * burst + 6.0e4 * link;
    tide->net_count = keep(tide->rx, tide->net_count, NET_SLOTS, tide->rx_rate);
    keep(tide->tx, tide->net_count, NET_SLOTS, tide->tx_rate);
    tide->have_net = true;
}

/* ---- the scene commands -------------------------------------------------- */

typedef struct Batch {
    char text[32768];
    size_t length;
    bool full;
} Batch;

static void add(Batch *batch, const char *format, ...)
{
    if (batch->full) return;
    va_list args;
    va_start(args, format);
    const int count = vsnprintf(batch->text + batch->length, sizeof batch->text - batch->length, format, args);
    va_end(args);
    if (count < 0 || (size_t)count >= sizeof batch->text - batch->length) batch->full = true;
    else batch->length += (size_t)count;
}

/* An external string as a JSON string body: quotes, backslashes and anything not printable ASCII become '?'. */
static void escape(char *out, size_t size, const char *in)
{
    size_t length = 0;
    for (; *in && length + 1 < size; ++in) out[length++] = (*in == '"' || *in == '\\' || (unsigned char)*in < 0x20 || (unsigned char)*in > 0x7e) ? '?' : *in;
    out[length] = 0;
}

static void human_bytes(char *out, size_t size, double bytes, const char *unit)
{
    static const char *const prefix[] = {"", "K", "M", "G", "T"};
    int p = 0;
    while (bytes >= 999.5 && p < 4) { bytes /= 1000.0; ++p; }
    if (p == 0) snprintf(out, size, "%.0f %sB%s", bytes, prefix[p], unit);
    else snprintf(out, size, "%.*f %sB%s", bytes < 9.995 ? 2 : bytes < 99.95 ? 1 : 0, bytes, prefix[p], unit);
}

static void gibibytes(char *out, size_t size, double bytes)
{
    snprintf(out, size, "%.1f", bytes / 1073741824.0);
}

/* A label whose reading is there, or an em dash in faint. */
static void label(Batch *batch, const char *id, bool ok, const char *color, const char *format, ...)
{
    char text[128] = "";
    if (ok) {
        va_list args;
        va_start(args, format);
        vsnprintf(text, sizeof text, format, args);
        va_end(args);
        add(batch, "{\"op\":\"label\",\"id\":\"%s\",\"text\":\"%s\",\"foreground\":\"%s\"},", id, text, color);
    } else add(batch, "{\"op\":\"label\",\"id\":\"%s\",\"text\":\"\\u2014\",\"foreground\":\"%s\"},", id, FAINT);
}

/* The points of a rolling chart. `slide` (0..1) is how far the newest reading has travelled
 * into its slot: the whole line moves left by a column per reading, and the right edge is
 * always the value eased between the last two readings, so the chart glides. */
static void points(Batch *batch, const double *series, int count, int slots, double slide)
{
    const double last = slots - 1;
    bool first = true;
    for (int i = 0; i < count; ++i) {
        double x = last - (count - 1 - i) + (1.0 - slide), y = series[i];
        if (x < 0) continue;
        if (x > last) {
            if (i == 0) continue;
            y = series[i - 1] + (series[i] - series[i - 1]) * slide;
            x = last;
        }
        add(batch, "%s{\"x\":%.3f,\"y\":%.2f}", first ? "" : ",", x, y);
        first = false;
    }
}

/* The same series as a filled area: one bar per column of the chart, read off the line at that column. */
static void area(Batch *batch, const char *id, const double *series, int count, int slots, double slide)
{
    add(batch, "{\"op\":\"plot\",\"id\":\"%s\",\"data\":[", id);
    for (int k = 0; k < AREA_BARS; ++k) {
        const double at = (double)k * (slots - 1) / (AREA_BARS - 1) - (slots - 1) + (count - 1) - (1.0 - slide);
        double y = 0;
        if (at >= 0) {
            const int i = (int)at;
            const double f = at - i;
            y = i + 1 < count ? series[i] + (series[i + 1] - series[i]) * f : series[i];
        }
        add(batch, "%s{\"y\":%.2f}", k ? "," : "", y);
    }
    add(batch, "]},");
}

static double approach(double shown, double target, double seconds, double tau)
{
    return shown + (target - shown) * (1.0 - exp(-seconds / tau));
}

static void feed(Exhibit *exhibit, ArgandTimeUs now)
{
    if (exhibit->last_feed && now - exhibit->last_feed < FEED_US) return;
    exhibit->last_feed = now;
    Tide *tide = exhibit->data;
    const double at = clock_seconds();
    const double seconds = (double)(now - tide->frame_us) / 1e6;     /* scene time, so easing follows the frames */
    tide->frame_us = now;
    if (!tide->frozen && (!tide->sampled || at - tide->sampled >= SAMPLE_SECONDS)) {
        if (tide->demo) sample_demo(tide, at);
        else sample(tide, tide->sampled ? at - tide->sampled : 0.0);
        tide->sampled = at;
    }
    const double slide = tide->frozen ? 1.0 : fmin(1.0, (at - tide->sampled) / SAMPLE_SECONDS);

    /* Ease what is shown toward what was read. */
    for (int i = 0; i < tide->cores; ++i) tide->core_shown[i] = approach(tide->core_shown[i], tide->core[i], seconds, 0.25);
    if (tide->cpu_count) tide->cpu_shown = approach(tide->cpu_shown, tide->cpu[tide->cpu_count - 1], seconds, 0.3);
    tide->memory_shown = tide->have_memory ? approach(tide->memory_shown, tide->memory / tide->memory_total, seconds, 0.4) : 0.0;
    double top = 16384.0;
    for (int i = 0; i < tide->net_count; ++i) top = fmax(top, fmax(tide->rx[i], tide->tx[i]) * 1.15);
    tide->net_scale = tide->net_scale > 0 ? approach(tide->net_scale, top, seconds, 0.6) : top;

    Batch batch = {.length = 0};
    add(&batch, "[");

    /* The header. */
    char name[96], text[64];
    escape(name, sizeof name, tide->host);
    label(&batch, "host", name[0] != 0, DIM, "%s", name);
    const time_t wall = time(NULL);
    struct tm local;
    localtime_r(&wall, &local);
    strftime(text, sizeof text, "%a %d %b  %H:%M:%S", &local);
    label(&batch, "clock", true, TEXT, "%s", text);
    const long up = (long)tide->uptime;
    if (up >= 86400) snprintf(text, sizeof text, "up %ldd %ldh", up / 86400, up % 86400 / 3600);
    else if (up >= 3600) snprintf(text, sizeof text, "up %ldh %ldm", up / 3600, up % 3600 / 60);
    else snprintf(text, sizeof text, "up %ldm", up / 60);
    label(&batch, "uptime", tide->have_uptime, DIM, "%s", text);

    /* CPU: the number, the chart, one bar per core. */
    if (tide->have_cpu)
        add(&batch, "{\"op\":\"digits\",\"id\":\"cpu-digits\",\"text\":\"%3d\",\"foreground\":\"" BRIGHT "\"},", (int)(tide->cpu_shown + 0.5));
    else add(&batch, "{\"op\":\"digits\",\"id\":\"cpu-digits\",\"text\":\" --\",\"foreground\":\"" FAINT "\"},");
    add(&batch, "{\"op\":\"plot\",\"id\":\"cpu-chart\",\"data\":[");
    points(&batch, tide->cpu, tide->cpu_count, CPU_SLOTS, slide);
    add(&batch, "]},");
    area(&batch, "cpu-area", tide->cpu, tide->cpu_count, CPU_SLOTS, slide);
    if (tide->cores > 0)
        add(&batch, "{\"op\":\"panel\",\"id\":\"cpu-panel\",\"title\":{\"text\":\" CPU  \\u00b7  %d CORES \",\"style\":{\"foreground\":\"" DIM "\"}}},", tide->cores);
    /* One stock bar per core, its load as the height. */
    add(&batch, "{\"op\":\"plot\",\"id\":\"cores\",\"data\":[");
    const int shown_cores = tide->have_cpu ? tide->cores : 0;
    for (int i = 0; i < shown_cores; ++i)
        add(&batch, "%s{\"x\":%.4f,\"y\":%.3f}", i ? "," : "", (i + 0.5) / shown_cores, argand_kit_clamp(tide->core_shown[i], 0.0, 1.0));
    add(&batch, "]},");

    /* Memory and swap. */
    char used[32], installed[32], swap_used[32], swap_size[32];
    gibibytes(used, sizeof used, tide->memory);
    gibibytes(installed, sizeof installed, tide->memory_total);
    gibibytes(swap_used, sizeof swap_used, tide->swap);
    gibibytes(swap_size, sizeof swap_size, tide->swap_total);
    label(&batch, "mem-text", tide->have_memory, TEXT, "%s / %s GiB \\u00b7 %.0f%%", used, installed, tide->memory_shown * 100.0);
    add(&batch, "{\"op\":\"progress\",\"id\":\"mem-bar\",\"value\":%d},", (int)(tide->memory_shown * 1000.0));
    area(&batch, "mem-area", tide->memory_series, tide->memory_count, CPU_SLOTS, slide);
    if (tide->swap_total > 0) label(&batch, "swap-text", tide->have_memory, DIM, "swap %s / %s GiB", swap_used, swap_size);
    else label(&batch, "swap-text", tide->have_memory, DIM, "no swap");

    /* Load averages and the process count. */
    label(&batch, "load-1-v", tide->have_load, BRIGHT, "%.2f", tide->load[0]);
    label(&batch, "load-5-v", tide->have_load, TEXT, "%.2f", tide->load[1]);
    label(&batch, "load-15-v", tide->have_load, TEXT, "%.2f", tide->load[2]);
    label(&batch, "load-p-v", tide->have_load && tide->processes > 0, TEXT, "%d", tide->processes);

    /* Network: two sparklines on one eased scale, and the current rates. */
    char rate[40];
    add(&batch, "{\"op\":\"plot\",\"id\":\"rx-chart\",\"domain\":{\"x\":{\"min\":0,\"max\":%d},\"y\":{\"min\":0,\"max\":%.0f}},\"data\":[", NET_SLOTS - 1, tide->net_scale);
    points(&batch, tide->rx, tide->net_count, NET_SLOTS, slide);
    add(&batch, "]},{\"op\":\"plot\",\"id\":\"tx-chart\",\"domain\":{\"x\":{\"min\":0,\"max\":%d},\"y\":{\"min\":0,\"max\":%.0f}},\"data\":[", NET_SLOTS - 1, tide->net_scale);
    points(&batch, tide->tx, tide->net_count, NET_SLOTS, slide);
    add(&batch, "]},");
    human_bytes(rate, sizeof rate, tide->rx_rate, "/s");
    label(&batch, "rx-rate", tide->net_count > 0, TEXT, "%s", rate);
    human_bytes(rate, sizeof rate, tide->tx_rate, "/s");
    label(&batch, "tx-rate", tide->net_count > 0, TEXT, "%s", rate);

    /* The root volume. */
    char disk_used[32], disk_size[32];
    human_bytes(disk_used, sizeof disk_used, tide->disk, "");
    human_bytes(disk_size, sizeof disk_size, tide->disk_total, "");
    label(&batch, "disk-text", tide->have_disk, TEXT, "%s / %s \\u00b7 %.0f%%", disk_used, disk_size, tide->disk_total > 0 ? 100.0 * tide->disk / tide->disk_total : 0.0);
    add(&batch, "{\"op\":\"progress\",\"id\":\"disk-bar\",\"value\":%d},", tide->have_disk && tide->disk_total > 0 ? (int)(1000.0 * tide->disk / tide->disk_total) : 0);

    /* The inspection mark: a vertical line through the CPU chart at a past reading, and what was read there. */
    if (tide->cursor >= 0 && tide->cpu_count > 0) {
        if (tide->cursor > tide->cpu_count - 1) tide->cursor = tide->cpu_count - 1;
        const double x = (CPU_SLOTS - 1) - tide->cursor - (1.0 - slide);
        const int i = tide->cpu_count - 1 - tide->cursor, m = tide->memory_count - 1 - tide->cursor;
        add(&batch, "{\"op\":\"plot\",\"id\":\"cpu-mark\",\"data\":[{\"x\":%.3f,\"y\":0},{\"x\":%.3f,\"y\":100}]},", x < 0 ? 0 : x, x < 0 ? 0 : x);
        char memory[32] = "";
        if (m >= 0 && tide->have_memory) snprintf(memory, sizeof memory, "  \\u00b7  memory %.0f%%", tide->memory_series[m]);
        add(&batch, "{\"op\":\"label\",\"id\":\"notice\",\"text\":\"%.1f s ago  \\u00b7  cpu %.0f%%%s\"},", tide->cursor * SAMPLE_SECONDS, tide->cpu[i], memory);
    } else {
        add(&batch, "{\"op\":\"plot\",\"id\":\"cpu-mark\",\"data\":[]},");
        add(&batch, "{\"op\":\"label\",\"id\":\"notice\",\"text\":\"%s\"},",
            tide->frozen ? "held" : tide->demo ? "made-up readings" : "");
    }
    add(&batch, "{\"op\":\"label\",\"id\":\"hint\",\"text\":\"%s\"}",
        "read twice a second   space hold   \\u2190 \\u2192 or wheel inspect the past   r live");
    add(&batch, "]");
    if (!batch.full) exhibit_command(exhibit, "%s", batch.text);
}

static void tidewatch_open(Exhibit *exhibit)
{
    Tide *tide = calloc(1, sizeof *tide);
    exhibit->data = tide;
    if (!tide) return;
    tide->cursor = -1;
    /* A platform this feed cannot read shows the made-up machine, and so does
     * TIDEWATCH_DEMO in the environment, for pictures and tests. */
    tide->demo = !TIDEWATCH_PLATFORM || getenv("TIDEWATCH_DEMO");
    /* ARGAND_KIT_ANONYMOUS keeps the machine's name off screen, for pictures that are shared. */
    if (tide->demo) snprintf(tide->host, sizeof tide->host, "a made-up machine");
    else if (getenv("ARGAND_KIT_ANONYMOUS")) snprintf(tide->host, sizeof tide->host, "this machine");
#if TIDEWATCH_PLATFORM
    else if (gethostname(tide->host, sizeof tide->host - 1)) tide->host[0] = 0;
#endif
    char *dot = strchr(tide->host, '.');
    if (dot) *dot = 0;
}

/* Space holds the charts; the arrow keys and the wheel move the inspection
 * mark back and forth through the readings; r returns to live. */
static bool tidewatch_input(Exhibit *exhibit, const ArgandEvent *event)
{
    Tide *tide = exhibit->data;
    if (!tide) return false;
    int step = 0;
    if (event->kind == ARGAND_EVENT_WHEEL) step = event->data.wheel.dy > 0 ? -1 : 1;
    else if (event->kind == ARGAND_EVENT_KEY && event->data.key.state != ARGAND_KEY_RELEASE && !(event->data.key.modifiers & (ARGAND_MOD_CONTROL | ARGAND_MOD_ALT))) {
        const uint32_t key = event->data.key.key;
        if (key == ' ') { tide->frozen = !tide->frozen; return true; }
        if (key == 'r') { tide->cursor = -1; tide->frozen = false; return true; }
        if (key == ARGAND_KEY_LEFT) step = 1;
        else if (key == ARGAND_KEY_RIGHT) step = -1;
        else if (key == ARGAND_KEY_HOME) step = CPU_SLOTS;
        else return false;
    } else return false;
    const int last = tide->cpu_count > 0 ? tide->cpu_count - 1 : 0;
    tide->cursor = tide->cursor < 0 ? (step > 0 ? 0 : -1) : tide->cursor + step;
    if (tide->cursor > last) tide->cursor = last;
    if (tide->cursor < -1) tide->cursor = -1;
    exhibit->last_feed = 0;                 /* show it at the next frame */
    return true;
}

static void tidewatch_close(Exhibit *exhibit)
{
    free(exhibit->data);
    exhibit->data = NULL;
}

const ExhibitSpec exhibit_tidewatch = {
    .id = "tidewatch", .title = "TIDEWATCH",
    .line = "Processors, memory, load, network and disk of the computer it runs on, twice a second. In a browser it makes the numbers up.",
    .medium = "panel \xc2\xb7 text-effect \xc2\xb7 digits \xc2\xb7 plot (braille line) \xc2\xb7 progress \xc2\xb7 label \xc2\xb7 paint",
    .story = ARGAND_KIT_STORY_TIDAL, .document = doc_tidewatch, .open = tidewatch_open, .feed = feed, .close = tidewatch_close, .input = tidewatch_input,
    .code = EXHIBIT_SOURCES_tidewatch,
};
