#include <arpa/inet.h>
#include <errno.h>
#include <error.h>
#include <ft_tracetaroute.h>
#include <netdb.h>
#include <netinet/ip_icmp.h>

float compute_rtt(struct timeval start, struct timeval end);

void print_verbose_packet(const char *buffer, size_t len);

static uint16_t calc_checksum(const char *buffer, unsigned int len) {
    uint32_t sum = 0x00;

    for (unsigned int i = 0; i < len - 1; i += 2) {
        sum += *(uint16_t *)(buffer + i);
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
    unsigned int base_size = sizeof(struct icmphdr);
    unsigned char c = '0';

    hdr->type = ICMP_ECHO;
    hdr->code = 0;
    hdr->checksum = 0;
    hdr->un.echo.id = htons(opts->identifier);
    hdr->un.echo.sequence = htons(sequence);

    for (unsigned int i = base_size; i < len; i++) {
        packet[i] = c++;
    }
    hdr->checksum = calc_checksum((const char *)packet, len);
    ;
}

int send_ping_icmp(t_status *status, struct addrinfo *addr, t_options *opts,
                   uint16_t seq) {
    size_t size = sizeof(struct icmphdr) + opts->data_size;
    static char *buffer = NULL;
    ssize_t ret = 0;

    if (buffer == NULL) {
        buffer = malloc(size);
        if (buffer == NULL)
            error(-1, errno, "allocating out buffer of size %lu", size);
    }
    format_ping(buffer, size, seq, opts);
    ret = sendto(status->icmp_fd, buffer, size,
                 opts->dont_route ? MSG_DONTROUTE : 0, addr->ai_addr,
                 addr->ai_addrlen);
    if (ret < 0) {
        if (errno == ENOBUFS)
            return (-1);
        error(1, errno, "sending packet: %d", errno);
    }
    return (0);
}

void handle_reply_icmp(const char *buffer, size_t len, t_status *status,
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
            .rtt =
                type == ICMP_TIME_EXCEEDED
                    ? compute_rtt(status->probes[probe_idx].send_stamp, stamp)
                    : -1.f};
        status->probes_received += 1;
        break;

    case ICMP_ECHOREPLY:
        if (len < sizeof(struct iphdr) + sizeof(struct icmphdr)) {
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
            .rtt = compute_rtt(status->probes[probe_idx].send_stamp, stamp)};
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
