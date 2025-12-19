#include <ft_tracetaroute.h>
#include <libft.h>
#include <netinet/ip.h>

const char *executable_name = "ft_tracetaroute";

static const char help[] = "\n\
ft_tracetaroute - print the route packets trace to network host\n\
\n\
traceroute  tracks the route packets taken from an IP network on their way to\
 a given host. It utilizes the IP protocol's time to live (TTL) field and\
 attempts to elicit an ICMP TIME_EXCEEDED response from each gateway along\
 the path to the host.\n\
\n\
  -?, --help                 print help info and exit.\n\
      --id=NUMBER            choose a custom identifier for ICMP packet\n\
  -F, --dont-fragment        do not fragment probe packets\n\
  -f, --first=first_ttl      specifies with what TTL to start (default is 1)\n\
  -i, --interface=interface  specifies the interface through which packet will be send\n\
  -m, --max-hops=max_ttl     speicifies the maximum number of hops (default is 30)\n\
  -N, --sim-queries=squeries number of simultaneous probe sent (default is 16)\n\
  -n, --numeric              do not resolve host addresses\n\
  -p, --port                 specify the initial ICMP sequence value\n\
  -q, --queries=nqueries     sets the number of probe packet per hop (default is 3)\n\
  -r, --ignore-routing       send directly to a host on an attached network\n\
  -s, --source=source_addr   sets an alternative source address (default is interface used)\n\
  -z, --sendwait=senwait     minimal time interval between probes (default is 0.0).\
 If the value is more than 10.0, specify a number in msec, else a number in sec.\n\
  -t, --tos=NUM              set type of service (TOS) to NUM\n\
\n\
  -?, --help                 give this help list\n";

static const char no_argument[] = "ft_tracetaroute: missing host operand\n\
Try 'ft_tracetaroute -?' for more information.";

int main(int argc, char **argv) {
    t_options options = {.size = 56,
                         .pattern = NULL,
                         .ttl = 255,
                         .tos = IPTOS_CLASS_DEFAULT,
                         .linger_timeout = 1,
                         .interval = -1.f};
    unsigned int nbr_args = 0;
    if (ft_options_retrieve(argc - 1, argv + 1, &options, &nbr_args))
        return (2);
    if (options.help) {
        ft_dprintf(1, "%s\n", help);
        return (0);
    }
    if (nbr_args == 0) {
        ft_dprintf(1, "%s\n", no_argument);
        return (1);
    }
    for (int i = 1; i < argc; i++) {
        if (argv[i] && ping(argv[i], &options))
            return (1);
    }

    return (0);
}