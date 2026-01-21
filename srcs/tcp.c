#include <arpa/inet.h>
#include <errno.h>
#include <error.h>
#include <ft_tracetaroute.h>
#include <netdb.h>
#include <netinet/tcp.h>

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

static void format_ping(char *packet, unsigned int len, uint16_t src_port,
                        uint16_t dest_port) {
    struct tcphdr *hdr =
        (struct tcphdr *)(packet + sizeof(struct pseudo_iphdr));
    unsigned int base_size = sizeof(struct tcphdr);
    unsigned char c = '0';

    ft_bzero(hdr, base_size);
    hdr->th_sport = htons(src_port);
    hdr->th_dport = htons(dest_port);
    hdr->th_seq = htonl((uint32_t)rand());
    hdr->th_off = (uint8_t)(sizeof(struct tcphdr) / sizeof(uint32_t));
    hdr->th_flags = TH_SYN;
    hdr->th_win = htons(4096 - sizeof(struct iphdr));

    for (unsigned int i = base_size + sizeof(struct pseudo_iphdr); i < len;
         i++) {
        packet[i] = c++;
    }
    hdr->th_sum = calc_checksum((const char *)packet, len);
}

int send_ping_tcp(t_status *status, struct addrinfo *addr, t_options *opts,
                  uint16_t src_port) {
    size_t size =
        sizeof(struct pseudo_iphdr) + sizeof(struct tcphdr) + opts->data_size;
    static char *buffer = NULL;
    ssize_t ret = 0;

    if (buffer == NULL) {
        buffer = calloc(size, 1);
        if (buffer == NULL)
            error(-1, errno, "allocating out buffer of size %lu", size);
    }
    struct pseudo_iphdr *piphdr = (struct pseudo_iphdr *)buffer;
    piphdr->daddr =
        (uint32_t)((struct sockaddr_in *)addr->ai_addr)->sin_addr.s_addr;
    piphdr->saddr = status->saddr.sin_addr.s_addr;
    piphdr->protocol = IPPROTO_TCP;
    piphdr->tcp_len = htons(size - sizeof(struct pseudo_iphdr));
    format_ping(buffer, size, src_port, opts->dest_port);
    ret = sendto(status->tcp_fd, buffer + sizeof(struct pseudo_iphdr),
                 size - sizeof(struct pseudo_iphdr),
                 opts->dont_route ? MSG_DONTROUTE : 0, addr->ai_addr,
                 addr->ai_addrlen);
    if (ret < 0) {
        if (errno == ENOBUFS)
            return (-1);
        error(1, errno, "sending packet: %d", errno);
    }
    return (0);
}

void _handle_reply_icmp(const char *buffer, size_t len, t_status *status,
                        t_options *opts) {
    struct timeval stamp;
    uint8_t type;
    struct iphdr *iphdr = (struct iphdr *)buffer;
    struct icmphdr *icmphdr = (struct icmphdr *)(buffer + sizeof(struct iphdr));
    struct tcphdr *org_tcphdr =
        (struct tcphdr *)(buffer + 2 * sizeof(struct iphdr) +
                          sizeof(struct icmphdr));
    unsigned int probe_idx, max_idx = GET_MAX_IDX(opts);

    gettimeofday(&stamp, NULL);
    type = icmphdr->type;
    switch (type) {
    case ICMP_TIME_EXCEEDED:
    case ICMP_DEST_UNREACH:
    case ICMP_PARAMETERPROB:
    case ICMP_SOURCE_QUENCH:
    case ICMP_REDIRECT:

        if (len < 2 * sizeof(struct iphdr) + sizeof(struct icmphdr) +
                      8) { // Warning, router may discard
                           // content of original TCP packet and return only
                           // first 8 bytes
            printf("Warning: corrupted packet of %lu bytes with code %hhu\n",
                   len, type);
            error(-1, errno, "corrupted packet");
        }
        probe_idx = GET_IDX_FROM_SEQ(opts, ntohs(org_tcphdr->source));
        if (probe_idx > max_idx || status->probes[probe_idx].rep == true)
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

    case ICMP_ECHO:
        break;

    default:
        printf("Received unexpected type of %hhu\n", type);
        print_verbose_packet(buffer, len);
        break;
    }
}

void _handle_reply_tcp(const char *buffer, size_t len, t_status *status,
                       t_options *opts) {
    struct timeval stamp;
    struct iphdr *iphdr = (struct iphdr *)buffer;
    struct tcphdr *tcphdr = (struct tcphdr *)(buffer + sizeof(struct iphdr));
    unsigned int probe_idx, max_idx = GET_MAX_IDX(opts);

    gettimeofday(&stamp, NULL);
    if (len < sizeof(struct iphdr) + sizeof(struct tcphdr)) {
        printf("Warning: corrupted packet of %lu bytes\n", len);
        error(-1, errno, "corrupted packet");
    }
    if (ntohs(tcphdr->dest) == opts->dest_port) // loopback
        return;
    probe_idx = GET_IDX_FROM_SEQ(opts, ntohs(tcphdr->dest));
    if (probe_idx > max_idx) {
        printf("port = %hu\n", ntohs(tcphdr->dest));
        printf("Warning: corrupted packet of idx %u\n", probe_idx);
        error(-1, errno, "corrupted packet");
    }
    if (status->probes[probe_idx].rep == true)
        return;
    status->probes[probe_idx].rep = true;
    status->probes[probe_idx].rep_data = (t_probe_rep){
        .type = ICMP_ECHOREPLY,
        .data = *iphdr,
        .rtt = compute_rtt(status->probes[probe_idx].send_stamp, stamp)};
    status->probes_received += 1;
}

void handle_reply_tcp(const char *buffer, size_t len, t_status *status,
                      t_options *opts) {
    switch (((struct iphdr *)buffer)->protocol) {
    case IPPROTO_ICMP:
        _handle_reply_icmp(buffer, len, status, opts);
        break;

    case IPPROTO_TCP:
        _handle_reply_tcp(buffer, len, status, opts);
        break;

    default:
        error(-1, errno, "received message of unhandled protocol %hhu",
              ((struct iphdr *)buffer)->protocol);
    }
}