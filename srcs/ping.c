#include <arpa/inet.h>
#include <errno.h>
#include <error.h>
#include <ft_tracetaroute.h>
#include <math.h>
#include <netdb.h>
#include <netinet/ip_icmp.h>
#include <signal.h>
#include <string.h>
#include <sys/select.h>
#include <sys/time.h>
#include <time.h>

int register_socket(t_options *opts);
float compute_rtt(struct timeval start, struct timeval end);
void print_verbose_packet(const char *buffer, unsigned int size);
int fill_addr_info(const char *hostname, struct addrinfo **rslt);

static bool stop = false;

static uint16_t calc_checksum(const char *buffer, unsigned int len) {
    uint32_t sum = 0x00;

    for (unsigned int i = 0; i < len - 1; i += 2) {
        uint16_t word = ((uint16_t)buffer[i] << 8) | (uint8_t)buffer[i + 1];
        sum += word;
    }
    if (len % 2 == 1) {
        uint16_t word = (uint16_t)buffer[len - 1] << 8;
        sum += word;
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (uint16_t)(~sum & 0xFFFF);
}

static void format_ping(char *packet, unsigned int len, uint16_t sequence,
                        t_options *opts) {
    struct icmphdr *hdr = (struct icmphdr *)packet;
    unsigned int base_size = sizeof(struct icmphdr) + sizeof(struct timeval);
    unsigned char c = '0';

    hdr->type = ICMP_ECHO;
    hdr->code = 0;
    hdr->checksum = 0;
    hdr->un.echo.id = htons(opts->identifier);
    hdr->un.echo.sequence = htons(sequence);

    for (unsigned int i = base_size; i < len; i++) {
        packet[i] = c++;
    }
    uint16_t checksum = calc_checksum((const char *)packet, len);
    hdr->checksum = htons(checksum);
    ;
}

static char *get_ip_name(struct sockaddr *addr, bool resolve) {
    static char hostname[128] = {0};
    if (resolve == false) {
        return inet_ntoa(((struct sockaddr_in *)addr)->sin_addr);
    }
    getnameinfo(addr, sizeof(*addr), hostname, sizeof(hostname), NULL, 0, 0);
    return (hostname);
}

static void sigint_handler(int signal) {
    if (signal == SIGINT) {
        stop = true;
    }
}

void set_ttl(int fd, uint8_t ttl);

static int send_ping(struct addrinfo *addr, t_options *opts, uint16_t seq,
                     int fd) {
    size_t size = sizeof(struct icmphdr) + opts->data_size;
    char *buffer = malloc(size);
    ssize_t ret = 0;

    if (buffer == NULL)
        error(-1, errno, "allocating out buffer of size %lu", size);
    gettimeofday((struct timeval *)(buffer + sizeof(struct icmphdr)), NULL);
    format_ping(buffer, size, seq, opts);
    ret = sendto(fd, buffer, size, opts->dont_route ? MSG_DONTROUTE : 0,
                 addr->ai_addr, addr->ai_addrlen);
    free(buffer);
    if (ret < 0) {
        if (errno == ENOBUFS)
            return (-1);
        error(1, errno, "sending packet: %d", errno);
    }
    return (0);
}

/// @brief
/// @param last
/// @param timeout
/// @return
static bool check_timeout(struct timeval *last, float timeout) {
    struct timeval current, rslt;
    gettimeofday(&current, NULL);
    timersub(&current, last, &rslt);
    if ((float)rslt.tv_sec + (float)rslt.tv_usec / 1.0E6F > timeout) {
        return (true);
    }
    return (false);
}

/// @brief
/// @param addr
/// @param opts
/// @param fd
/// @param requests
static void send_loop(struct addrinfo *addr, t_options *opts, int fd,
                      t_status *status) {
    static struct timeval last_ping;

    while (status->probes_sent - status->probes_received < opts->sim_queries &&
           status->probes_sent < status->max_idx) {
        int current_hop = GET_HOP_FROM_IDX(opts, status->probes_sent);
        int current_probe = GET_PROBE_FROM_IDX(opts, status->probes_sent);
        if (opts->send_wait && timerisset(&last_ping) &&
            check_timeout(&last_ping, opts->send_wait) == false)
            break;
        uint16_t seq = GET_IDX_FROM_OPTS(opts, current_hop, current_probe) +
                       opts->start_seq;
        if (send_ping(addr, opts, seq, fd))
            break;
        status->probes[status->probes_sent] =
            (t_probe){.seq = seq, .rep = false, .ttl = (uint8_t)current_hop};
        if (opts->send_wait)
            gettimeofday(&last_ping, NULL);
        status->probes_sent += 1;
        current_hop = GET_HOP_FROM_IDX(opts, status->probes_sent);
        if (status->probes_sent % opts->nqueries == 0) {
            set_ttl(fd, current_hop);
        }
    }
}

static void handle_reply(const char *buffer, size_t len, t_status *status,
                         t_options *opts) {
    struct timeval stamp;
    uint8_t type;
    struct iphdr *iphdr = (struct iphdr *)buffer;
    struct icmphdr *icmphdr = (struct icmphdr *)(buffer + sizeof(struct iphdr));
    unsigned int probe_idx, max_idx = GET_MAX_IDX(opts);

    gettimeofday(&stamp, NULL);
    type = icmphdr->type;
    switch (type) {
    case ICMP_TIME_EXCEEDED:
    case ICMP_DEST_UNREACH:
    case ICMP_PARAMETERPROB:
    case ICMP_SOURCE_QUENCH:
    case ICMP_REDIRECT:

        if (len <
            2 * sizeof(struct iphdr) +
                2 * sizeof(struct icmphdr)) { // Warning, router may discard
                                              // content of original ICMP packet
            printf("Warning: corrupted packet of %lu bytes with code %hhu\n",
                   len, type);
            error(-1, errno, "corrupted packet");
        }
        icmphdr = (struct icmphdr *)(buffer + 2 * sizeof(struct iphdr) +
                                     sizeof(struct icmphdr));
        probe_idx = GET_IDX_FROM_SEQ(opts, ntohs(icmphdr->un.echo.sequence));
        if (icmphdr->type != ICMP_ECHO || probe_idx > max_idx ||
            status->probes[probe_idx].rep == true)
            break;
        status->probes[probe_idx].rep = true;
        status->probes[probe_idx].rep_data = (t_probe_rep){
            .type = type,
            .data = *iphdr,
            .rtt = type == ICMP_TIME_EXCEEDED
                       ? compute_rtt(*(struct timeval *)(icmphdr + 1), stamp)
                       : -1.f};
        status->probes_received += 1;
        break;

    case ICMP_ECHOREPLY:
        if (len < sizeof(struct iphdr) + sizeof(struct icmphdr) +
                      sizeof(struct timeval)) {
            printf("Warning: corrupted packet of %lu bytes with code %hhu\n",
                   len, type);
            error(-1, errno, "corrupted packet");
        }
        probe_idx = GET_IDX_FROM_SEQ(opts, ntohs(icmphdr->un.echo.sequence));
        if (probe_idx > max_idx) {
            printf("Warning: corrupted packet of type %hhu and of idx %u\n",
                   icmphdr->type, probe_idx);
            print_verbose_packet(buffer, len);
            error(-1, errno, "corrupted packet");
        }
        if (status->probes[probe_idx].rep == true)
            break;
        status->probes[probe_idx].rep = true;
        status->probes[probe_idx].rep_data = (t_probe_rep){
            .type = ICMP_ECHOREPLY,
            .data = *iphdr,
            .rtt = compute_rtt(*(struct timeval *)(icmphdr + 1), stamp)};
        status->probes_received += 1;
        break;

    case ICMP_ECHO:
        break;

    default:
        printf("Received unexpected type of %hhu\n", type);
        print_verbose_packet(buffer, len);
        break;
    }
}

static void rcv_reply(int fd, t_status *status, t_options *opts) {
    ssize_t ret = 0;
    char buffer[4096];
    struct sockaddr src;
    socklen_t src_len = sizeof(src);

    ret = recvfrom(fd, buffer, 4096, 0, &src, &src_len);
    if (ret <= 0)
        error(-1, errno, "reading reply");
    if ((size_t)ret < sizeof(struct iphdr) + sizeof(struct icmphdr))
        error(-1, 0, "received packet too small : %ld bytes", ret);
    handle_reply(buffer, (size_t)ret, status, opts);
}

/// @brief
/// @param requests
/// @param opts
/// @return ```true``` if every probe from last hop was answered
static bool print_replies(t_status *status, t_options *opts) {
    static unsigned int print_idx = 0;
    static uint64_t current_addr = (uint64_t)UINT32_MAX + 1;
    struct sockaddr_in sockaddr = {.sin_family = AF_INET};

    while (print_idx < status->max_idx &&
           status->probes[print_idx].rep == true) {
        t_probe *probe = &status->probes[print_idx];
        if (GET_PROBE_FROM_IDX(opts, print_idx) == 0)
            printf(" %hhu  ", GET_HOP_FROM_IDX(opts, print_idx));
        if (probe->rep_data.rtt == -1.f) {
            printf("* ");
        } else if (probe->rep_data.data.saddr != current_addr) {
            current_addr = probe->rep_data.data.saddr;
            sockaddr.sin_addr = (struct in_addr){.s_addr = current_addr};
            printf("%s (%s)  %.3f ms  ",
                   get_ip_name((struct sockaddr *)&sockaddr, !opts->numeric),
                   get_ip_name((struct sockaddr *)&sockaddr, false),
                   probe->rep_data.rtt);
        } else {
            printf("%.3f ms  ", probe->rep_data.rtt);
        }
        fflush(stdout);
        print_idx++;
        if (print_idx % opts->nqueries == 0)
            ++status->current_hop;
        if (GET_PROBE_FROM_IDX(opts, print_idx) == 0) {
            printf("\n");
            current_addr = (uint64_t)UINT32_MAX + 1;
            if (status->probes[print_idx - 1].rep_data.type == ICMP_ECHOREPLY)
                return (true);
        }
        if (print_idx >= status->max_idx)
            return (true);
    }
    return (false);
}

static void compute_timeout(struct timeval *timeout, t_status *status,
                            t_options *opts) {
    struct timeval send_timeout = {.tv_sec = (long)opts->send_wait,
                                   .tv_usec = USEC_FROM_FLOAT(opts->send_wait)};
    float rtt;

    timeout->tv_sec = DEFAULT_TIMEOUT_MAX;
    timeout->tv_usec = 0;
    for (unsigned int i = GET_IDX_FROM_OPTS(opts, status->current_hop, 0);
         i < status->probes_sent; i++) {
        if (status->probes[i].rep == true &&
            status->probes[i].rep_data.rtt > 0.f) {
            rtt = status->probes[i].rep_data.rtt * 0.001f;
            // If probe received in current hop
            if (GET_HOP_FROM_IDX(opts, i) == status->current_hop) {
                rtt *= DEFAULT_TIMEOUT_FACTOR_HERE;
            } else { // If probe received in next hop
                rtt *= DEFAULT_TIMEOUT_FCTOR_NEXT;
            }
            timeout->tv_sec = (long)rtt;
            timeout->tv_usec = USEC_FROM_FLOAT(rtt);
            break;
        }
    }
    if (opts->send_wait > 0.f && timercmp(&send_timeout, timeout, <)) {
        memcpy(timeout, &send_timeout, sizeof(send_timeout));
    }
}
/*
tant que sim-queries != N
    send N sim-queries avec interval senwait
tant que rien n'arrive avec timeout de sendwait, poll(timeout = 500)
    timeout => defaut = 5000
    si rslt dans current hop => timeout = rtt * 3.0
    si rslt dans next hop => timeout = rtt * 10.0
    si sendwait < timeout => sendwait, timeout -= sendwait
si qlq chose arrive, recv(), sim-queries -= 1
tant qu'une info disponible est pas print => on la print

 */

/*

DEFAULT = ASSET_TIMEOUT FROM_REQUEST
    - same hop rtt ?
    - last opt rtt ?
    - next hop rtt ?

SEND with send_interval
    compute remaining interval before next send
    TIMEOUT = min(timeout || remaining_interval)

*/
void ping_loop(struct addrinfo *addr, t_options *opts, int fd,
               t_status *status) {
    fd_set readfds = {0};
    struct timeval timeout = {.tv_sec = DEFAULT_TIMEOUT_MAX};
    int ret;

    while (stop == false) {
        if (status->probes_received > status->probes_sent)
            error(-1, errno, "fatal");
        FD_ZERO(&readfds);
        FD_SET(fd, &readfds);
        send_loop(addr, opts, fd, status);
        compute_timeout(&timeout, status, opts);
        ret = select(fd + 1, &readfds, NULL, NULL, &timeout);
        if (ret < 0) {
            if (errno == EINTR) {
                break;
            }
            error(-1, errno, "pselect() : %d", errno);
        }
        if (ret == 0) { // Timeout
            for (unsigned int i = 0; i < status->probes_sent; i++) {
                if (status->probes[i].rep == true)
                    continue;
                status->probes[i].rep = true;
                status->probes[i].rep_data.rtt = -1.f;
                status->probes[i].rep_data.type = NR_ICMP_TYPES + 1;
                status->probes_received += 1;
            }
        } else if (ret > 0) { // If something to read
            rcv_reply(fd, status, opts);
        }
        if (print_replies(status, opts) == true) {
            break;
        }
    }
}

int traceroute(const char *hostname, t_options *opts) {
    struct addrinfo *addr = NULL;
    t_status status = {.probes = calloc(GET_MAX_IDX(opts), sizeof(t_probe)),
                       .max_idx = GET_MAX_IDX(opts)};
    int fd = -1;

    if (status.probes == NULL)
        error(-1, errno, "allocating data");
    sigaction(SIGINT, &(struct sigaction){.sa_handler = sigint_handler}, NULL);
    if ((fd = register_socket(opts)) < 0) {
        free(status.probes);
        return (1);
    }
    if (fill_addr_info(hostname, &addr) || addr->ai_addr == NULL) {
        free(status.probes);
        return (1);
    }
    printf("traceroute to %s (%s), %hhu hops max, %lu bytes packets",
           addr->ai_canonname, get_ip_name(addr->ai_addr, true), opts->max_ttl,
           (opts->data_size + sizeof(struct icmphdr) + sizeof(struct iphdr)));
    printf("\n");
    ping_loop(addr, opts, fd, &status);
    freeaddrinfo(addr);
    free(status.probes);
    return (0);
}