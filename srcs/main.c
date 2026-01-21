#include <ft_tracetaroute.h>
#include <libft.h>
#include <netdb.h>
#include <netinet/ip.h>
#include <time.h>

const char *executable_name = "ft_tracetaroute";

static const char help[] = "\n\
ft_tracetaroute - print the route packets trace to network host\n\
\n\
traceroute  tracks the route taken by ICMP or TCP packets from an IP network on their way to\
 a given host. It utilizes the IP protocol's time to live (TTL) field and\
 attempts to elicit an ICMP TIME_EXCEEDED response from each gateway along\
 the path to the host. By default, ICMP ECHO probe are sent.\n \
\n\
  -?, --help                 print help info and exit.\n\
      --id=NUMBER            choose a custom identifier for ICMP packet\n\
  -F, --dont-fragment        do not fragment probe packets\n\
  -f, --first=first_ttl      specifies with what TTL to start (default is 1)\n\
  -i, --interface=interface  specifies the interface through which packet will be send\n\
  -m, --max-hops=max_ttl     speicifies the maximum number of hops (default is 30)\n\
  -N, --sim-queries=squeries number of simultaneous probe sent (default is 16)\n\
  -n, --numeric              do not resolve host addresses\n\
  -p, --port                 for ICMP tracing, specifies the initial ICMP sequence value.\
 For TCP specifies destination port to connect.\n\
  -q, --queries=nqueries     sets the number of probe packet per hop (default is 3)\n\
  -r, --ignore-routing       send directly to a host on an attached network\n\
  -s, --source=source_addr   sets an alternative source address (default is interface used)\n\
  -z, --sendwait=senwait     minimal time interval (in sec) between probes (default is 0.0).\n\
  -t, --tos=NUM              set type of service (TOS) to NUM\n\
  -T, --tcp                  use TCP probe instead of ICMP echo probe\n\
\n\
Usage: ./ft_tracetaroute [host] [packet-size] [...options]\n";

static const char no_argument[] = "ft_tracetaroute: missing host operand\n\
Try 'ft_tracetaroute -?' for more information.";
static const char extra_arg[] = "ft_tracetaroute: invalid number of arguments\n\
Try 'ft_tracetaroute -?' for more information.";
static const char invalid_packet_size[] =
    "ft_tracetaroute: invalid packet size: %s (min 28).\n\
Try 'ft_tracetaroute -?' for more information.\n";

enum arg_state { DEFAULT, HOST, DATA_SIZE };
static int parse_args(char **args, unsigned int nbr_args, const char **hostname,
                      t_options *opts) {
    unsigned int state = 0;
    for (unsigned int i = 0; i < nbr_args; i++) {
        if (args[i] == NULL)
            continue;
        switch (state) {
        case DEFAULT:
            state = HOST;
            *hostname = args[i];
            break;
        case HOST:
            state = DATA_SIZE;
            if (ft_strtoul_base(args[i], &opts->data_size, NULL,
                                "0123456789") ||
                opts->data_size <
                    (sizeof(struct iphdr) + sizeof(struct icmphdr))) {
                ft_dprintf(2, invalid_packet_size, args[i]);
                return (2);
            }
            opts->data_size -= (sizeof(struct iphdr) + sizeof(struct icmphdr));
            break;
        default:
            ft_dprintf(1, "%s\n", extra_arg);
            return (2);
        }
    }
    if (state == DEFAULT) {
        ft_dprintf(1, "%s\n", no_argument);
        return (1);
    }
    return (0);
}

static struct sockaddr_in dft_saddr = {
    .sin_addr = {.s_addr = INADDR_ANY}, .sin_family = AF_INET, .sin_port = 0};

int main(int argc, char **argv) {
    t_options options = {.first_ttl = 1,
                         .max_ttl = 30,
                         .sim_queries = 16,
                         .start_seq = 1,
                         .nqueries = 3,
                         .send_wait = 0.f,
                         .data_size = 32,
                         .src = dft_saddr,
                         .dest_port = 80};
    unsigned int nbr_args = 0;
    const char *hostname;
    int ret = 0;
    srand(time(NULL));
    if (ft_options_retrieve(argc - 1, argv + 1, &options, &nbr_args))
        return (2);
    if (options.help) {
        ft_dprintf(1, "%s\n", help);
        return (0);
    }
    ret = parse_args(argv + 1, argc - 1, &hostname, &options);
    if (ret == 0) {
        traceroute(hostname, &options);
    }
    return (ret);
}
