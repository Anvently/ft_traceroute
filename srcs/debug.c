#include <arpa/inet.h>
#include <ft_tracetaroute.h>
#include <netinet/ip.h>
#include <netinet/ip_icmp.h>
#include <netinet/tcp.h>

void print_verbose_ip(struct iphdr *iphdr);
void print_verbose_icmp(struct icmphdr *icmp_hdr, size_t size);
void print_verbose_tcp(struct tcphdr *tcphdr);
void print_verbose_pseudo_iphdr(struct pseudo_iphdr *iphdr);
void print_verbose_packet(const char *buffer, size_t len);

void print_verbose_ip(struct iphdr *iphdr) {

    printf("IP Hdr Dump:\n");
    for (unsigned int i = 0; i < sizeof(struct iphdr); i += 2)
        printf(" %04x", ntohs(*((uint16_t *)((char *)iphdr + i))));
    printf("\nVr HL TOS  Len   ID Flg  off TTL Pro  cks      Src	Dst	Data\n"
           " %hhx  %hhx  %02hhx %04hx %04hx   %hhx %04hx  %02hhx  %02hhx %04hx "
           "%-11s",
           (uint8_t)iphdr->version, (uint8_t)iphdr->ihl, iphdr->tos,
           ntohs(iphdr->tot_len), ntohs(iphdr->id),
           (ntohs(iphdr->frag_off) & (0b111 << 13)) >> 13,
           ntohs(iphdr->frag_off) & ~(0b111 << 13), iphdr->ttl, iphdr->protocol,
           ntohs(iphdr->check),
           inet_ntoa((struct in_addr){.s_addr = iphdr->saddr}));
    printf(" %s\n", inet_ntoa((struct in_addr){.s_addr = iphdr->daddr}));
}

void print_verbose_icmp(struct icmphdr *icmp_hdr, size_t size) {
    struct iphdr *iphdr;

    printf(
        "ICMP: type %hhu, code %hhu, size %hu\n", icmp_hdr->type,
        icmp_hdr->code,
        (uint16_t)(size - (sizeof(struct icmphdr) + 2 * sizeof(struct iphdr))));
    switch (icmp_hdr->type) {
    case ICMP_ECHO:
        printf(
            "ICMP: type %hhu, code %hhu, size %hu, id 0x%04hx, seq 0x%04hx\n",
            icmp_hdr->type, icmp_hdr->code,
            (uint16_t)(size -
                       (sizeof(struct icmphdr) + 2 * sizeof(struct iphdr))),
            ntohs(icmp_hdr->un.echo.id), ntohs(icmp_hdr->un.echo.sequence));
        break;
    case ICMP_ECHOREPLY:
    case ICMP_TIMESTAMP:
        return;

    default:
        iphdr = (struct iphdr *)(icmp_hdr + 1);
        printf("Original Packet:\n");
        print_verbose_packet((const char *)iphdr,
                             size - sizeof(struct icmphdr));
        break;
    }
}

void print_verbose_tcp(struct tcphdr *tcphdr) {
    printf("TCP Hdr Dump:\n");
    for (unsigned int i = 0; i < sizeof(struct tcphdr); i += 2)
        printf(" %04x", ntohs(*((uint16_t *)((char *)tcphdr + i))));
    printf(
        "\n  Src   Dst Seq      Ack     off Flags    Win  cks  Urg\n"
        "%5hu %5hu %06x %06x   %hhx  %c%c%c%c%c%c        %04hx %04hx %04hx\n",
        ntohs(tcphdr->source), ntohs(tcphdr->dest), ntohl(tcphdr->seq),
        ntohl(tcphdr->ack), tcphdr->th_off, tcphdr->fin ? 'F' : 0,
        tcphdr->syn ? 'S' : 0, tcphdr->rst ? 'R' : 0, tcphdr->psh ? 'P' : 0,
        tcphdr->ack ? 'A' : 0, tcphdr->urg ? 'U' : 0, ntohs(tcphdr->window),
        ntohs(tcphdr->check), ntohs(tcphdr->urg_ptr));
}

void print_verbose_pseudo_iphdr(struct pseudo_iphdr *iphdr) {
    struct in_addr saddr = {.s_addr = iphdr->saddr};
    struct in_addr daddr = {.s_addr = iphdr->daddr};
    printf("Pseudo-IP Hdr Dump:\n");
    for (unsigned int i = 0; i < sizeof(struct pseudo_iphdr); i += 2)
        printf(" %04x", ntohs(*((uint16_t *)((char *)iphdr + i))));
    printf("\nSrc           Dest           Pro  TCP-len\n%-13s ",
           inet_ntoa(saddr));
    printf("%13s %02hhx   %04hx\n", inet_ntoa(daddr), iphdr->protocol,
           ntohs(iphdr->tcp_len));
}

void print_verbose_packet(const char *buffer, size_t len) {
    print_verbose_ip((struct iphdr *)buffer);
    if (len < sizeof(struct iphdr))
        return;
    if (((struct iphdr *)buffer)->protocol == IPPROTO_TCP) {
        print_verbose_tcp((struct tcphdr *)(buffer + sizeof(struct iphdr *)));
    } else if (((struct iphdr *)buffer)->protocol == IPPROTO_ICMP) {
        print_verbose_icmp((struct icmphdr *)(buffer + sizeof(struct iphdr *)),
                           len - sizeof(struct iphdr));
    }
}
